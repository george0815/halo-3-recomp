// Five functions about objects that move: pushing the camera's point out of walls, doors and lifts that follow a plan, things that touch
// the ground, jumping, and of which balls a floating object consists.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820DA3D8, object_follow_early_mover);  // object_push_out_of_others
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820EF648, shape_get_material);
H3_GAME_FUNCTION(820EFAC0, body_part_get_box);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8211A078, value_approach_target);
H3_GAME_FUNCTION(821BA488, object_can_be_reset);
H3_GAME_FUNCTION(822272A8, shape_find_way_out);
H3_GAME_FUNCTION(82227A18, soft_borders_find_near);
H3_GAME_FUNCTION(822342D8, effect_start_at_place);
H3_GAME_FUNCTION(8225A5E8, object_move_following_bodies);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(822FA9F0, animation_channel_advance_to);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82358CF8, object_tree_devices_wake);
H3_GAME_FUNCTION(823592B0, object_begin_effect_or_sound);
H3_GAME_FUNCTION(823595A8, object_move_animation_by_plan);
H3_GAME_FUNCTION(8235C768, item_find_free_place);
H3_GAME_FUNCTION(8236D508, unit_state_change);  // motor_set_state
H3_GAME_FUNCTION(82384E48, biped_jump);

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

    constexpr uint32_t kFrameEvents = 0x820EBB20;  // the function that is called for each event of an animation, such as a footstep
    constexpr uint32_t kIsDead = 4;                // in the bits at +276 of a unit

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
}

// A unit that is stuck in something solid is pushed out of it. Looks how deep the point at its middle is inside, and in which direction it
// is out.
//   In:  r3 unit; r4 where its middle was in the last tick, changed to where it is now
//   Out: r3 = 1 if it was pushed
// (name unconfirmed)
H3_REPLACE_INT(820EFD18, unit_push_out_of_walls, {
    // Different for bipeds and for all others
    constexpr uint32_t kPushBiped = 0x8202AF7C, kPushOther = 0x82032900;  // 30 and 20
    constexpr uint32_t kThree = 0x820242D4, kFour = 0x8202A1A4, kSix = 0x820397E4, kEight = 0x82026480, kTen = 0x82022850, kTwo = 0x820242D8;
    constexpr uint32_t kWasPushed = 0x80000;
    constexpr uint32_t kBiped = 1, kVehicle = 2;  // one bit for each type
    const uint32_t unit = ctx.r3.u32, middle = ctx.r4.u32, data = Data(ctx, unit);
    // The dead are left where they are
    if ((Load32(data + 276) & kIsDead) != 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 8560);
    const uint32_t outermost = Outermost(ctx, unit), entry = ObjectEntry(ctx, outermost), body = Load32(entry + 12), type = Load8(entry + 3);
    const uint32_t definition = TagData(Load32(body)), typeBit = ShiftBit(type);
    const bool isBiped = (typeBit & kBiped) != 0, wasPushed = (Load32(body + 172) & kWasPushed) != 0;
    const double push = Real(isBiped ? kPushBiped : kPushOther), slowsInto = Real(isBiped ? kTwo : kOne), slowsAlong = Real(isBiped ? kEight : kFour);
    const uint32_t isHuge = (typeBit & kVehicle) != 0 ? (Load32(definition + 780) >> 11) & 1 : 0;
    const uint32_t speedAt = frame.Address(64), centre = frame.Address(48), origin = frame.Address(32), walls = frame.Address(144),
                   flagsAt = frame.Address(20);
    Call(ctx, base, object_get_velocities, outermost, speedAt, 0u);
    const uint32_t stands = Load32(data + 16) == kNone && (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kBiped) != 0 &&
                                    Load8(Data(ctx, unit) + 1218) == 1
                                ? 1
                                : 0;
    Call(ctx, base, object_get_center_of_mass, outermost, centre);
    Call(ctx, base, object_get_origin, outermost, origin);

    // How far around it to look: twice the way it goes in a tick, or has gone in the last one
    const Vector speed = ReadVector(speedAt), was = ReadVector(middle), is = ReadVector(centre);
    const double dx = Single(was.x - is.x), dy = Single(was.y - is.y), dz = Single(was.z - is.z), two = Real(kTwo);
    const double gone = Single(Single(std::sqrt(Sum(dy, dy, dz, dz, dx, dx))) * two);
    const double perSecond = Single(std::sqrt(Sum(speed.z, speed.z, speed.y, speed.y, speed.x, speed.x)));
    const double goes = Single(Single(perSecond * Real(TlsSlot(ctx, kGameTime) + 8)) * two);
    Copy(middle, centre, 12);
    const double most = Real(isBiped ? kSix : kTen), least = wasPushed ? most : Real(isBiped ? kOne : kThree);
    ctx.f1.f64 = Real(definition + 4);
    ctx.f2.f64 = Clamp(gone > goes ? gone : goes, least, most);
    Call(ctx, base, soft_borders_find_near, walls, flagsAt, type, isHuge, 0u, origin, centre, stands);

    const auto Push = [&] {
        if (int32_t(Load32(walls + 20)) <= 0)
            return false;
        // The way out, and whether there is a shorter one on the other side
        const uint32_t count = frame.Address(112), otherCount = frame.Address(96), deep = frame.Address(24), distance = frame.Address(76),
                       otherDistance = frame.Address(80);
        Store32(count, 0);
        Store32(otherCount, 0);
        if (!True(Call(ctx, base, shape_find_way_out, walls, centre, count, origin, deep, distance, 0u)))
            return false;
        if (True(Call(ctx, base, shape_find_way_out, walls, centre, otherCount, frame.Address(128), speedAt, otherDistance, 1u)) &&
            int32_t(Load32(count)) <= int32_t(Load32(otherCount)) && !(Real(distance) < Real(otherDistance)))
            return false;
        // The part of its speed along the way out slows down differently than the rest
        const double tick = Real(TlsSlot(ctx, kGameTime) + 8), one = Real(kOne);
        const Vector out = ReadVector(origin);
        const double added = Single(Single(tick * push) * Real(deep));
        const double keepsRest = Single(-(tick * slowsInto - one)), keepsOut = Single(-(tick * slowsAlong - one));
        const double y = Single(Single(out.y * added) + speed.y), z = Single(Single(out.z * added) + speed.z),
                     x = Single(Single(out.x * added) + speed.x);
        const double along = Sum(y, out.y, z, out.z, x, out.x);
        const Vector part = {Single(out.x * along), Single(out.y * along), Single(out.z * along)};
        WriteVector(origin, {Single(Single(Single(x - part.x) * keepsRest) + Single(keepsOut * part.x)),
                             Single(Single(Single(y - part.y) * keepsRest) + Single(part.y * keepsOut)),
                             Single(Single(Single(z - part.z) * keepsRest) + Single(part.z * keepsOut))});
        Call(ctx, base, object_set_velocities_and_wake, outermost, origin, 0u);
        return true;
    };
    const bool isPushed = Push();
    const uint32_t flags = Load32(flagsAt);
    Store32(body + 172, isPushed ? Load32(body + 172) | kWasPushed : Load32(body + 172) & ~kWasPushed);
    if ((flags & 2) != 0)
    {
        // It touched something: wakes it when the last time was 3 to 6 seconds ago
        const uint32_t time = TlsSlot(ctx, kGameTime), now = Data(ctx, unit);
        const double ticksPerSecond = Single(double(Short(time + 4))), half = Real(kHalf);
        const int32_t from = objects::TruncateToInt32(Single(ticksPerSecond * Real(kThree) + half));
        const int32_t to = objects::TruncateToInt32(Single(ticksPerSecond * Real(kSix) + half));
        const uint32_t last = Load32(now + 1008);
        const int32_t since = int32_t(Load32(time + 12) - last);
        if (last == kNone || since == -1 || since > to)
            Store32(now + 1008, Load32(time + 12));
        else if (since >= from && unit != kNone)
        {
            Store32(now + 276, Load32(now + 276) | 64);
            Call(ctx, base, object_wake, unit);
        }
    }
    if ((flags & 4) != 0)
        if (const uint32_t now = Data(ctx, unit); Load8(now + 1218) == 1)
            Store8(now + 1323, Load8(now + 1323) | 2);
    return isPushed ? 1 : 0;
})

// Moves a device (a door, a lift, a switch) one tick on: its position and its power each go toward the number of the group they belong to,
// or follow a plan that says when it has to be where.
//   In:  r3 device
//   Out: r3 (bool) something changed
// (name unconfirmed)
H3_REPLACE_INT(820EC348, device_move, {
    constexpr uint32_t kGroupSize = 12;
    // In a device
    constexpr uint32_t kBits = 352, kPowerGroup = 356, kPower = 360, kPowerSpeed = 364, kGroup = 368, kPosition = 372, kSpeed = 376, kWaited = 380,
                       kPositionPlan = 384, kPowerPlan = 416, kPositionChannel = 448, kPowerChannel = 500;
    enum : uint32_t
    {
        kIsReversed = 1,       // the animation runs from its end to its beginning
        kHasPositionPlan = 8, kHasPowerPlan = 16, kPositionPlanIsDone = 32, kPowerPlanIsDone = 64,
        kMustUpdate = 128, kCanMove = 256,
    };
    const uint32_t device = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t data = Data(ctx, device), animations = Load16(data + 336) != 0xFFFF ? data + uint32_t(Short(data + 336)) : 0;
    const uint32_t definition = TagData(Load32(data)), position = data + kPosition, speed = data + kSpeed, power = data + kPower;
    const uint32_t firstBits = Load32(data + kBits) & ~kCanMove;
    Store32(data + kBits, firstBits);
    const double zero = Real(kZero), one = Real(kOne);
    bool hasChanged = false;
    const auto SetBit = [&](uint32_t bit, bool isSet) {
        Store32(data + kBits, isSet ? Load32(data + kBits) | bit : Load32(data + kBits) & ~bit);
    };
    const auto Animates = [&](uint32_t channel) { return animations != 0 && IsPlaying(channel); };
    const auto Seek = [&](uint32_t channel, double to) {
        ctx.f1.f64 = to;
        Call(ctx, base, animation_channel_set_fraction, channel);
    };
    const auto PlayTo = [&](uint32_t channel, double to) {
        ctx.f1.f64 = to;
        Call(ctx, base, animation_channel_advance_to, channel, 0u, animations, kFrameEvents, device);
    };
    const auto Wake = [&] { Call(ctx, base, object_tree_devices_wake, device); };
    const auto PlaySound = [&](uint32_t sound) { Call(ctx, base, object_begin_effect_or_sound, device, sound); };
    const auto Approach = [&](uint32_t value, uint32_t valueSpeed, double goal, double change, double highest, uint32_t repeats) {
        Store8(frame.Address(7), repeats);  // the last value goes on the stack
        ctx.f1.f64 = goal;
        ctx.f2.f64 = Real(TlsSlot(ctx, kGameTime) + 8);
        ctx.f3.f64 = change;
        ctx.f4.f64 = highest;
        ctx.f5.f64 = zero;
        ctx.f6.f64 = one;
        return True(Call(ctx, base, value_approach_target, value, valueSpeed));
    };

    // The position by its group
    const auto MoveToGroup = [&](uint32_t group) {
        const double old = Real(position);
        if (Real(group + 4) == old && Real(speed) == zero && (firstBits & kMustUpdate) == 0)
        {
            Store16(data + kWaited, 0);
            return false;
        }
        if (Animates(data + kPositionChannel))
            Seek(data + kPositionChannel, (firstBits & kIsReversed) != 0 ? Single(one - old) : old);
        // With little power it is slower
        const double powerNow = Real(power), rest = Single(one - powerNow), oldSpeed = Real(speed);
        const double change = Single(Real(definition + 272) * rest + Single(Real(definition + 264) * powerNow));
        const double highest = Single(Real(definition + 268) * rest + Single(Real(definition + 260) * powerNow));
        const bool isOpening = oldSpeed > zero;
        SetBit(kCanMove, change > zero && highest > zero);
        // A door can wait before it opens
        const int32_t waited = Short(data + kWaited);
        if (Single(Single(double(waited)) * Real(TlsSlot(ctx, kGameTime) + 8)) < Real(definition + 376) && Real(position) == zero &&
            !(Real(group + 4) < zero))
        {
            const int32_t count = int16_t(waited + 1);
            Store16(data + kWaited, uint32_t(count));
            if (count == 1)
                PlaySound(Load32(definition + 392));
            return true;
        }
        const double from = Real(position);
        if (std::fabs(oldSpeed) > highest)
            StoreFloat(speed, isOpening ? highest : -highest);
        if (Approach(position, speed, Real(group + 4), change, highest, Load32(definition + 248) & 1))
            PlaySound(Load32(definition + (isOpening ? 324 : 340)));  // it has arrived
        else if (const double newSpeed = Real(speed); newSpeed != zero && !(Single(newSpeed * oldSpeed) > zero))
            PlaySound(Load32(definition + (newSpeed > oldSpeed ? 292 : 308)));  // it begins to open or to close
        // Nothing to see
        if (from == Real(position) && (Load32(data + kBits) & kMustUpdate) == 0)
            return true;
        Wake();
        if (Animates(data + kPositionChannel))
            PlayTo(data + kPositionChannel, (Load32(data + kBits) & kIsReversed) != 0 ? Single(one - Real(position)) : Real(position));
        return true;
    };
    if ((firstBits & kHasPositionPlan) != 0)
    {
        if ((firstBits & kPositionPlanIsDone) == 0)
        {
            const uint32_t newPosition = frame.Address(16);
            const double old = Real(position);
            ctx.f1.f64 = old;
            const uint32_t isDone =
                Call(ctx, base, object_move_animation_by_plan, device, data + kPositionPlan, animations, data + kPositionChannel, 0u,
                    newPosition);
            const double now = Real(newPosition);
            StoreFloat(position, now);
            StoreFloat(speed, Single(Single(now - old) / Real(TlsSlot(ctx, kGameTime) + 8)));
            SetBit(kPositionPlanIsDone, True(isDone));
            Wake();
            hasChanged = true;
        }
    }
    else if (const uint32_t group = Load32(data + kGroup); group != kNone)
        hasChanged = MoveToGroup(TlsElement(ctx, tls::kDeviceGroups, group, kGroupSize));

    // Its power, in the same way
    const uint32_t bits = Load32(data + kBits);
    if ((bits & kHasPowerPlan) != 0)
    {
        if ((bits & kPowerPlanIsDone) == 0)
        {
            ctx.f1.f64 = zero;
            SetBit(kPowerPlanIsDone, True(Call(ctx, base, object_move_animation_by_plan, device, data + kPowerPlan, animations,
                data + kPowerChannel, 0u, 0u)));
            Wake();
            hasChanged = true;
        }
    }
    else if ((bits & kHasPositionPlan) == 0 && Load32(data + kPowerGroup) != kNone)
    {
        const uint32_t group = TlsElement(ctx, tls::kDeviceGroups, Load32(data + kPowerGroup), kGroupSize);
        const double now = Real(power);
        if (Real(group + 4) != now || Real(data + kPowerSpeed) != zero)
        {
            if (Animates(data + kPowerChannel))
                Seek(data + kPowerChannel, now);
            const double old = Real(power);
            Approach(power, data + kPowerSpeed, Real(group + 4), Real(definition + 256), Real(definition + 252), 0);
            if (old != Real(power))
            {
                Wake();
                if (Animates(data + kPowerChannel))
                    PlayTo(data + kPowerChannel, Real(power));
            }
            hasChanged = true;
        }
    }

    // Now the object itself has to be put in the right place
    const uint32_t lastBits = Load32(data + kBits);
    if (((lastBits & kHasPositionPlan) != 0 || Load32(data + kGroup) != kNone) && (lastBits & kMustUpdate) != 0)
    {
        constexpr uint32_t kMachine = 0x80, kIsMoving = 64;
        if ((ShiftBit(Load8(ObjectEntry(ctx, device) + 3)) & kMachine) != 0)
        {
            Call(ctx, base, object_place_with_children, device);
            const uint32_t now = Data(ctx, device);
            Call(ctx, base, object_move_following_bodies, device, 1u);
            Store32(now + 552, Load32(now + 552) & ~kIsMoving);
        }
        SetBit(kMustUpdate, false);
        hasChanged = true;
    }
    return hasChanged ? 1 : 0;
})

// What a thing that lies around (a weapon, a grenade, a box of ammunition) does in each tick: it is carried along by what it lies on,
// explodes when its time has come, and slows down on flat ground so that it doesn't roll forever.
//   In:  r3 item
//   Out: r3 (bool) its time runs, so that it can't rest
// (name unconfirmed)
H3_REPLACE_INT(820EAA88, item_update, {
    constexpr uint32_t kHasOwnUpdate = 0x100, kRests = 0x200, kIsInWater = 0x400;
    constexpr uint32_t kUp = 0x8203AAE4, kLowest = 0x82022024;
    // For things that shall stop soon
    constexpr uint32_t kTurnsAtLeast = 0x820586A8, kMovesAtLeast = 0x820397E4, kFlatForThese = 0x82029730;  // 11, 6 and 0.72
    constexpr uint32_t kGroupSize = 72, kContactSize = 68;
    const uint32_t item = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);
    const uint32_t data = Data(ctx, item), definition = TagData(Load32(data));
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t isRunning = 0;
    // Goes over all places where something touches it: {+0 all of them, +4 object, +8 group, +10 number}
    const uint32_t contact = frame.Address(0);
    const auto IsContact = [&] { return True(Call(ctx, base, object_contact_iterator_is_valid, contact)); };
    const auto FirstContact = [&] {
        Store16(contact + 8, 0);
        Store16(contact + 10, 0xFFFF);
        Store32(contact + 4, item);
        Store8(contact, 0);
        Call(ctx, base, object_contact_iterator_next, contact);
        return IsContact();
    };

    if ((Load32(data + 4) & kHasOwnUpdate) != 0)
    {
        Call(ctx, base, item_find_free_place, item);
        // As soon as it touches something, nobody holds it any more
        if (FirstContact() || (Load32(data + 172) & (kIsInWater | kRests)) != 0)
            Store32(data + 356, kNone);
        Call(ctx, base, object_follow_early_mover, item);
        if (const int32_t ticks = Short(data + 354); ticks > 0)
        {
            Store16(data + 354, uint32_t(ticks - 1));
            isRunning = 1;
            if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient && ticks == 1)
            {
                const uint32_t direction = frame.Address(16), damage = frame.Address(128), place = frame.Address(80), room = frame.Address(28);
                const uint32_t damageKind = Load32(definition + 336);
                Copy(direction, Data(ctx, item) + 192, 12);
                if (damageKind != kNone)
                {
                    const uint32_t origin = frame.Address(0);
                    Store16(damage + 128, 0xFFFF);
                    Call(ctx, base, object_get_origin, item, origin);
                    Call(ctx, base, object_placement_data_initialize, damage, damageKind);
                    StoreFloat(damage + 84, one);
                    Copy(damage + 8, direction, 12);
                    Store8(damage + 136, 16);
                    Call(ctx, base, object_get_root_location, item, damage + 32);
                    Copy(damage + 48, origin, 12);
                    Copy(damage + 36, origin, 12);
                    Call(ctx, base, damage_area, damage, kNone, kNone);
                }
                // And the picture and the sound of it {place, up, .., one more number}
                Call(ctx, base, object_get_origin, item, place);
                Call(ctx, base, object_get_root_location, item, room);
                const uint32_t effect = Load32(definition + 376);
                Store32(frame.Address(32), effect);
                Copy(place + 12, kUp, 12);
                Store32(place + 24, 187);
                Call(ctx, base, effect_start_at_place, effect, direction, 16u, 1u, place, 0u, room, 1u);
                Call(ctx, base, object_delete, item);
            }
        }
    }
    // It lies still, or it has no body: that is all
    if ((Load32(data + 172) & kRests) != 0)
        return isRunning;
    Store32(data + 168, Load32(TlsSlot(ctx, kGameTime) + 12));
    if (Load32(data + 160) == kNone)
        return isRunning;

    // How fast it slows down on the ground
    double slowsTurning = Real(definition + 420), slowsMoving = Real(definition + 424), flatEnough = Real(kCreatureSlope);
    if ((Load8(data + 352) & 4) != 0)
    {
        if (!(slowsTurning > Real(kTurnsAtLeast)))
            slowsTurning = Real(kTurnsAtLeast);
        if (!(slowsMoving > Real(kMovesAtLeast)))
            slowsMoving = Real(kMovesAtLeast);
        flatEnough = Real(kFlatForThese);
    }
    // Its tag says that the ground doesn't slow it down
    if (slowsTurning == zero && slowsMoving == zero)
        return isRunning;
    // How flat is the flattest place that it touches? 1 is level ground
    double flattest = Real(kLowest);
    for (bool isOne = FirstContact(); isOne; isOne = IsContact())
    {
        const uint32_t group = Load32(PhysicsBody(Load32(Data(ctx, Load32(contact + 4)) + 160)) + 32) + uint32_t(Short(contact + 8)) * kGroupSize;
        const double flat = Real(Load32(group) + uint32_t(Short(contact + 10)) * kContactSize + 44);
        if (flat > flattest)
            flattest = flat;
        Call(ctx, base, object_contact_iterator_next, contact);
    }
    if (!(flattest > flatEnough))
        return isRunning;
    const double share = Single(Single(flattest - flatEnough) / Single(one - flatEnough));

    // It slows down compared to the ground, which can move, too
    const uint32_t moveAt = frame.Address(0), turnAt = frame.Address(16), centre = frame.Address(112), groundMoveAt = frame.Address(56),
                   groundTurnAt = frame.Address(40);
    Call(ctx, base, object_get_velocities, item, moveAt, turnAt);
    Call(ctx, base, object_get_center_of_mass, item, centre);
    const bool groundMoves = True(Call(ctx, base, object_early_mover_transform_point, item, centre, groundMoveAt, groundTurnAt, 1u, 0u));
    const Vector groundMove = ReadVector(groundMoveAt), groundTurn = ReadVector(groundTurnAt);
    const auto Add = [&](uint32_t at, const Vector& more) {
        const Vector v = ReadVector(at);
        WriteVector(at, {Single(v.x + more.x), Single(v.y + more.y), Single(v.z + more.z)});
    };
    const auto Subtract = [&](uint32_t at, const Vector& less) {
        const Vector v = ReadVector(at);
        WriteVector(at, {Single(v.x - less.x), Single(v.y - less.y), Single(v.z - less.z)});
    };
    const auto SlowDown = [&](uint32_t at, double by) {
        if (by == zero)
            return;
        const double keeps = Single(one - Clamp(Single(Single(Real(TlsSlot(ctx, kGameTime) + 8) * share) * by), zero, one));
        const Vector v = ReadVector(at);
        WriteVector(at, {Single(v.x * keeps), Single(v.y * keeps), Single(v.z * keeps)});
    };
    if (groundMoves)
    {
        Subtract(moveAt, groundMove);
        Subtract(turnAt, groundTurn);
    }
    SlowDown(turnAt, slowsTurning);
    SlowDown(moveAt, slowsMoving);
    if (groundMoves)
    {
        Add(moveAt, groundMove);
        Add(turnAt, groundTurn);
    }
    Call(ctx, base, object_set_velocities_and_wake, item, moveAt, turnAt);
    return isRunning;
})

// The task "jump" is over (its first part, before the feet leave the ground): now the character jumps. If it can't, notes that it wanted to.
//   In:  r3 biped
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
// (name unconfirmed)
H3_REPLACE_INT(820E63C0, motor_task_biped_ground_jump_ended, {
    const uint32_t biped = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const bool jumps = True(Call(ctx, base, biped_jump, biped));
    const uint32_t data = Data(ctx, biped);
    if (jumps)
        Call(ctx, base, unit_state_change, data + uint32_t(Short(data + 358)), biped, 1u);  // its state: in the air
    else
        StoreFloat(data + 1704, Real(kOne));
    return 1;
})

// Describes an object as some balls, from which it is easy to work out how it floats. A box that is flat enough gets four balls, near its
// corners; anything else gets one.
//   In:  r3 object; r4 where to put it {+0 how many parts, then for each, 136 bytes: which liquid it is made for, how many balls, 8 of
//        {place, radius}; at the end: +1364 material (s16), +1368 how many balls in all}
//   Out: r3 = 1, or 0 when it has no body
// (name unconfirmed)
H3_REPLACE_INT(820EF198, object_get_floating_balls, {
    constexpr int32_t kMostParts = 10;
    constexpr uint32_t kPartSize = 136, kShapeSize = 72, kBallSize = 16, kModelPartSize = 176;
    constexpr uint32_t kMinusOne = 0x82032938, kFifth = 0x8203385C, kLowest = 0x82022024;
    constexpr uint32_t kStandsOnGround = 0x801;  // types of objects: bipeds and type 11
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object);
    // Without a body it can't float
    if (Load32(data + 160) == kNone)
        return 0;
    const uint32_t definition = TagData(Load32(data));
    if (Load8(definition + 27) == 6)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t body = PhysicsBody(Load32(data + 160)), box = frame.Address(32), materialAt = frame.Address(0);
    const int32_t parts = int32_t(Load32(body + 36));
    Store32(out, uint32_t(parts < kMostParts ? parts : kMostParts));
    Store32(out + 1368, 0);
    if (int32_t(Load32(out)) <= 0)
        return 0;
    const double half = Real(kHalf);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(out)); ++i)
    {
        const uint32_t part = out + 4 + i * kPartSize, balls = part + 8, kind = Load8(definition + 27);
        if (i == 0)
        {
            Store16(materialAt, 0xFFFF);
            const uint32_t shape = Load32(Load32(body + 32) + 64);
            if (!True(Call(ctx, base, shape_get_material, Load32(shape + 16), shape, 0u, kNone, frame.Address(12), frame.Address(8),
                materialAt))) Store16(materialAt, 0);
            Store16(out + 1364, Load16(materialAt));
        }
        // The box around this part {least x, most x, least y, most y, least z, most z}
        if (True(Call(ctx, base, body_part_get_box, body, i, box)))
        {
            const uint32_t shape = Load32(body + 32) + i * kShapeSize;
            const bool isFixed = ((Load32(body + 4) >> 8) & 1) != 0;
            if (isFixed && int32_t(Load32(shape + 16)) > 0)
            {
                // The model says how much larger the box is
                const uint32_t physics = TagData(Load32(TagData(Load32(definition + 64)) + 60));
                const uint32_t which = uint32_t(int32_t(int8_t(Load8(Load32(shape + 12)))));
                const uint32_t more = Load32(physics + 92) + which * kModelPartSize + 56;
                for (uint32_t j = 0; j < 24; j += 4)
                    StoreFloat(box + j, Single(Real(more + j) + Real(box + j)));
            }
            // Which side is the shortest?
            double shortest = Real(kLargest), longest = Real(kLowest);
            uint32_t axis = 0;
            for (uint32_t j = 0; j < 3; ++j)
            {
                const double length = Single(Real(box + j * 8 + 4) - Real(box + j * 8));
                if (length < shortest)
                {
                    axis = j;
                    shortest = length;
                }
                if (length > longest)
                    longest = length;
            }
            const double radius = Single(shortest * half);
            const auto Middle = [&](uint32_t of) { return Single(Single(Real(box + of * 8) + Real(box + of * 8 + 4)) * half); };
            const auto Length = [&](uint32_t of) { return Single(Real(box + of * 8 + 4) - Real(box + of * 8)); };
            if (isFixed && (Load8(shape + 68) & 2) == 0 && longest > Real(kFifth))
            {
                // Four balls, as thick as the box, at the corners of the other two sides
                const uint32_t second = (axis + 1) % 3, third = (axis + 2) % 3;
                const double toSecond = Single(Length(second) * half - radius), toThird = Single(Length(third) * half - radius);
                const auto Sign = [](uint32_t j) { return Real(j == 0 ? kOne : kMinusOne); };
                Store32(part + 4, 4);
                Store32(out + 1368, Load32(out + 1368) + 4);
                for (uint32_t j = 0; j < 4; ++j)
                {
                    const uint32_t ball = balls + j * kBallSize;
                    StoreFloat(ball + axis * 4, Middle(axis));
                    StoreFloat(ball + second * 4, Single(toSecond * Sign(j / 2) + Middle(second)));
                    StoreFloat(ball + third * 4, Single(toThird * Sign(j % 2) + Middle(third)));
                    StoreFloat(ball + 12, radius);
                }
            }
            else
            {
                Store32(part + 4, 1);
                Store32(out + 1368, Load32(out + 1368) + 1);
                StoreFloat(balls + 12, longest);
                WriteVector(balls, {Middle(0), Middle(1), Middle(2)});
                if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kStandsOnGround) != 0)
                {
                    // At its feet
                    const double bottom = Single(-(Length(2) * half - Real(balls + 8)));
                    StoreFloat(balls + 12, radius);
                    StoreFloat(balls + 8, Single(bottom + radius));
                }
            }
        }
        else
            Store32(part + 4, 0);
        // What it is made for, as its tag says, or a usual one
        Store32(part, kind);
        if (kind == 0)
            Store32(part, Call(ctx, base, object_can_be_reset, object) == 1 ? 5 : 2);
    }
    return 1;
})
