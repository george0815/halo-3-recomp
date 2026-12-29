// What a character stands on and how that carries it along, the piece of equipment that makes its user invincible, and setting a body's speed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820E6260, biped_update_pendulum);  // unit_aim_animation_update
H3_GAME_FUNCTION(820E7498, walking_find_ground);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E7A38, walking_find_speed);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F3050, matrix3x3_transform_vector);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8223B560, effect_system_set_scales);
H3_GAME_FUNCTION(822429D8, physics_body_set_speed);
H3_GAME_FUNCTION(8225A478, group_get_movement);
H3_GAME_FUNCTION(8232F3C0, object_is_early_mover);
H3_GAME_FUNCTION(82366998, object_get_still_fraction);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // A physics body's entry {.., +8 the object, .., +32 its parts, 72 bytes each, ..}
    uint32_t BodyData(uint32_t body)
    {
        constexpr uint32_t kBodySize = 144;
        return Element(Load32(kPhysicsBodies), body, kBodySize);
    }
}

// Lets a piece of equipment work on for one tick. Only invincibility needs that: its effects at the begin, meanwhile and at the end, and the shield
// of the user that fills up soon after the begin.
//   In:  r3 the equipment {tag, .., +276 bits, .., +376 when it was used or -1, .., +396 the effect that is seen meanwhile}; r4 the unit that uses it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E55D8, equipment_work_for_user, {
    constexpr uint32_t kInvincibility = 7, kIsGone = 0x4;
    // In the tag's part about it: seconds until the shield is full, and effects
    constexpr uint32_t kFillTime = 8, kEffectAtBegin = 24, kEffectMeanwhile = 40, kEffectAtEnd = 56;
    const uint32_t equipment = ctx.r3.u32, user = ctx.r4.u32, data = Data(ctx, equipment);
    GuestFrame frame(ctx, base, 176);
    ppc::FlushModeOff flushModeOff(ctx);
    // (it is used up)
    if ((Load32(data + 276) & kIsGone) != 0)
        return ctx.r3.u32;
    const auto WithoutScales = [&] { ctx.f1.f64 = ctx.f2.f64 = Real(kZero); };
    const auto StartEffect = [&](uint32_t effect, uint32_t endsWithUser) {
        Store32(frame.Address(4), endsWithUser);
        WithoutScales();
        return Call(ctx, base, effect_start_at_object, effect, 0u, 0u, user);
    };
    const auto UpdateInvincibility = [&] {
        const uint32_t usedAt = Load32(data + 376), tag = Load32(((Load32(data) << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4),
            settings = Load32(tag + 540);
        // Not in use now
        if (usedAt == kNone)
            return;
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double perSecond = double(float(Short(time + 4)));
        const auto Ticks = [&](uint32_t seconds) { return objects::TruncateToInt32(Single(Real(seconds) * perSecond + Real(kHalf))); };
        // How many ticks since the beginning, until the shield is full, and until the end
        const int32_t passed = int32_t(Load32(time + 12) - usedAt), last = int32_t(uint32_t(Ticks(settings + kFillTime)) - 1), end = Ticks(tag + 428);

        // The effects: one in the first tick, one in the last, and one that goes on meanwhile
        if (const uint32_t effect = Load32(settings + kEffectAtBegin); passed == 0 && effect != kNone)
            StartEffect(effect, 1);
        if (const uint32_t effect = Load32(settings + kEffectAtEnd); int32_t(uint32_t(passed) + 1) == end && effect != kNone)
            StartEffect(effect, 1);
        if (const uint32_t effect = Load32(settings + kEffectMeanwhile); effect != kNone)
        {
            const uint32_t running = Load32(data + 396);
            if (running == kNone)
                Store32(data + 396, StartEffect(effect, 0));
            else
            {
                WithoutScales();
                Call(ctx, base, effect_system_set_scales, running, effect, 0u, 0u, 0u);
            }
        }
        if (passed < 0 || passed > last || user == kNone)
            return;

        // The shield gets the same part in each of these ticks
        const uint32_t shield = Data(ctx, user) + 252;
        const double full = Real(kOne);
        double value = full;
        if (last > 0)
        {
            value = Single(Real(shield) + Single(full / double(float(last))));
            if (value > full)
                value = full;
        }
        StoreFloat(shield, value);
    };
    // One piece can have several kinds of use
    for (uint32_t i = 0;; ++i)
    {
        const uint32_t kind = Call(ctx, base, equipment_definition_get_type, Load32(data), i);
        if (kind == kNone)
            return ctx.r3.u32;
        if (kind == kInvincibility)
            UpdateInvincibility();
    }
})

// The part of a biped's update that comes after everything has moved: how its body swings when it hangs on something.
//   In:  r3 the biped
//   Out: r3 = 0: this part never keeps it from being put to rest
H3_REPLACE_INT(820E6238, biped_update_late, {
    const uint32_t biped = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, biped_update_pendulum, biped);
    return 0;
})

// One step of a character that moves on foot. When it stands on something that moves (an elevator, a car), it is carried and turned with that: its
// own speed counts from there, and the speed of the ground is added to the result.
//   In:  r3 the movement's memory {where it stood in the body below, .., +28 that body, +32 which part, +36 its place (52 bytes), +92 that object,
//        .., +98 (byte) for how many steps, 254 at most}; r4 the result {bits, .., +12 speed, +24 and +36 directions, +48 how far it is turned (three
//        directions), .., +100 speed of the ground}; r5 how it is now {.., +20 the object that carries it, or -1, .., +92 and +248 its place, ..,
//        +308 its speed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E7118, walking_step, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIdentity = 0x8203AACC, kUp = 0x8203AAE4, kTurnSize = 36, kIsCarried = 0x8, kMostSteps = 254;
    const uint32_t memory = ctx.r3.u32, result = ctx.r4.u32, body = ctx.r5.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t ground = frame.Address(16), speed = frame.Address(32), itsSpeed = frame.Address(48), difference = frame.Address(64);
    const uint32_t turn = frame.Address(80);  // how the ground has turned {forward, +12 left, +24 up}
    // Begin with: it stands on nothing, and nothing has turned
    Store32(memory + 28, kNone);
    Store32(memory + 92, kNone);
    Store32(memory + 32, kNone);
    Copy(speed, body + 308, 12);
    Copy(turn, kIdentity, kTurnSize);
    Copy(ground, kZeroVector, 12);

    // Is it bound to something that moves, or does it just stand on something?
    uint32_t carried = 0;
    if (const uint32_t carrier = Load32(body + 20); carrier != kNone && True(Call(ctx, base, object_is_early_mover, carrier, 0u)))
    {
        const uint32_t group = Load32(Data(ctx, carrier) + 160);
        Store32(frame.Address(4), turn);
        carried = Call(ctx, base, group_get_movement, group, kNone, body + 248, body + 92, memory + 36, memory, itsSpeed, difference);
    }
    const bool isCarried = True(carried);
    bool stands = false;
    // Bound to something: that says how fast it moves. Otherwise look for the ground below the feet
    if (isCarried)
    {
        Copy(ground, itsSpeed, 12);
        Store32(result, Load32(result) | kIsCarried);
        Copy(result + 48, turn, kTurnSize);
    }
    else
    {
        Copy(memory, kZeroVector, 12);
        stands = True(Call(ctx, base, walking_find_ground, memory, body, ground, turn));
    }
    const Vector groundSpeed = ReadVector(ground);
    const auto AddTo = [&](uint32_t to, const Vector& what, double sign) {
        const Vector old = ReadVector(to);
        WriteVector(to, {Single(old.x + sign * what.x), Single(old.y + sign * what.y), Single(old.z + sign * what.z)});
    };
    // Count the speed from the ground, as if that stood still
    if (stands || isCarried)
    {
        AddTo(speed, groundSpeed, -1);
        Copy(result + 100, ground, 12);
        Copy(result + 48, turn, kTurnSize);
        if (isCarried && Load8(memory + 98) > 1)
            AddTo(speed, ReadVector(difference), 1);
    }
    // How fast does it walk now?
    Call(ctx, base, walking_find_speed, memory, result, body, carried, speed);
    if (stands || isCarried)
    {
        // Only the turn around the upright axis counts
        StoreFloat(turn + 8, Real(kZero));
        Copy(turn + 24, kUp, 12);
        Call(ctx, base, vector3d_normalize_with_fallback, turn, kIdentity);
        const Vector forward = ReadVector(turn), up = ReadVector(turn + 24);
        WriteVector(turn + 12, {Single(up.y * forward.z - Single(up.z * forward.y)), Single(up.z * forward.x - Single(up.x * forward.z)),
                                Single(up.x * forward.y - Single(up.y * forward.x))});
        // Add the ground's speed again, and turn with the ground
        AddTo(result + 12, groundSpeed, 1);
        Call(ctx, base, matrix3x3_transform_vector, turn, result + 24, result + 24);
        Call(ctx, base, matrix3x3_transform_vector, turn, result + 36, result + 36);
    }
    // One step more on this ground
    Store8(memory + 98, std::min(uint32_t(Load8(memory + 98)) + 1, kMostSteps));
    return ctx.r3.u32;
})

// Finds what a character stands on: among all places where something touches it, the one below its feet whose surface looks most upwards. If it stood
// on the same body before, also tells how fast that moves there, and how it has turned.
//   In:  r3 the movement's memory (see walking_step); r4 how the body is now {.., +8 its values {.., +12 radius}, .., +24 its physics body, .., +84
//        and +88 the body and part that it stood on, +92 where that was, .., +144 which way is up, .., +248 its place}; r5 where to put the speed; r6
//        where to put how far it has turned (three directions)
//   Out: r3 = 1 if the speed is known; what it stands on is in the memory
// (name unconfirmed)
H3_REPLACE_INT(820E7498, walking_find_ground, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPartSize = 72, kContactSize = 68, kPlaceSize = 52, kNoContact = 0x82033794;
    constexpr uint32_t kLittle = 0x8203AA78, kFlatEnough = 0x82022160, kSmallest = 0x82022024;  // 0.001, 0.866 (30 degrees), the most negative number
    const uint32_t memory = ctx.r3.u32, state = ctx.r4.u32, speed = ctx.r5.u32, turn = ctx.r6.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t best = frame.Address(0), cursor = frame.Address(8), change = frame.Address(48);
    const uint32_t place = frame.Address(112), inverse = frame.Address(176);
    const uint32_t itsBody = BodyData(Load32(state + 24)), number = cursor + 8;  // {(short) which part, (short) which of its contacts}
    // {.., +16 the other body, +20 its object, .., +32 how high, +36 which way the surface looks, .., +66 (byte) part of the other body}
    const auto Contact = [&](uint32_t body, uint32_t at) {
        return Load32(uint32_t(Short(at)) * kPartSize + Load32(body + 32)) + uint32_t(Short(at + 2)) * kContactSize;
    };

    const double limit = Single(Single(Real(Load32(state + 8) + 12) + Real(state + 256)) - Real(kLittle)), flatEnough = Real(kFlatEnough);
    double most = Real(kSmallest);
    // Go through all places where something touches it
    Store32(best, Load32(kNoContact));
    Store8(cursor, 0);
    Store16(number, 0);
    Store16(number + 2, 0xFFFF);
    Store32(cursor + 4, Load32(itsBody + 8));
    const Vector up = {Real(state + 144), Real(state + 148), Real(state + 152)};
    for (;;)
    {
        Call(ctx, base, object_contact_iterator_next, cursor);
        if (!True(Call(ctx, base, object_contact_iterator_is_valid, cursor)))
            break;
        const uint32_t contact = Contact(BodyData(Load32(Data(ctx, Load32(cursor + 4)) + 160)), number);
        // Only below the feet
        if (!(Real(contact + 32) < limit))
            continue;
        const Vector looks = ReadVector(contact + 36);
        // How much does this surface look up? 1 is flat, 0 a wall; steeper than 30 degrees doesn't count
        const double upwards = Single(up.x * looks.x + Single(up.y * looks.y + Single(up.z * looks.z)));
        if (upwards > flatEnough && upwards > most)
        {
            most = upwards;
            Store32(best, Load32(number));
        }
    }
    // It stands on nothing
    if (Short(best) == -1)
        return 0;
    const uint32_t contact = Contact(itsBody, best), other = Load32(contact + 16), part = uint32_t(int32_t(int8_t(Load8(contact + 66))));
    if (other == kNone)
        return 0;
    // Where is the part that it stands on?
    const uint32_t otherBody = BodyData(other), otherObject = Load32(contact + 20);
    Call(ctx, base, body_part_get_place, otherBody, part, place);

    // Who stands on a wrecked vehicle that lies still, or (as an AI character) on somebody else, isn't carried
    const auto IsKind = [&](uint32_t object, uint32_t kind) { return (1u << (Load8(ObjectEntry(ctx, object) + 3) & 31) & kind) != 0; };
    const auto CarriesNobody = [&] {
        constexpr uint32_t kBiped = 0x1, kVehicle = 0x2;
        if (otherObject == kNone)
            return false;
        if (IsKind(otherObject, kVehicle))
        {
            const uint32_t wheels = Data(ctx, otherObject) + 1112;
            const uint32_t type = Call(ctx, base, vehicle_get_physics_type, otherObject);
            const uint32_t stillTicks = type == 0 ? 36 : type == 1 || type == 8 ? 56 : 0;
            if (stillTicks != 0)
            {
                Call(ctx, base, object_get_still_fraction, wheels + stillTicks, otherObject);
                if (ctx.f1.f64 == Real(kOne))
                    return true;
            }
        }
        const uint32_t itself = Load32(itsBody + 8);
        return IsKind(otherObject, kBiped) && IsKind(itself, kBiped) && Load32(Data(ctx, itself) + 364) != kNone;
    };
    uint32_t isKnown = 0;
    if (other == Load32(state + 84) && part == Load32(state + 88) && !CarriesNobody())
    {
        // The change from then to now is what the ground did
        Call(ctx, base, matrix4x3_inverse, place, inverse);
        Call(ctx, base, matrix4x3_multiply, state + 92, inverse, change);
        Call(ctx, base, body_get_speed_at_point, otherBody, part, speed, state + 248);
        Call(ctx, base, matrix4x3_inverse, change, change);
        Copy(turn, change + 4, 36);
        isKnown = 1;
    }
    // Remember for the next step on what it stands, and where that is
    Call(ctx, base, memory_copy, memory + 36, place, kPlaceSize);
    Store32(memory + 28, other);
    Store32(memory + 92, Load32(contact + 20));
    Store32(memory + 32, part);
    return isKnown;
})

// Gives one part of a physics body a speed, unless that part is fixed.
//   In:  r3 the body's entry; r4 which part; r5 the speed (three numbers)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E8F68, body_part_set_speed, {
    constexpr uint32_t kPartSize = 72, kFixed = 7;
    const uint32_t speed = ctx.r5.u32, part = Load32(ctx.r4.u32 * kPartSize + Load32(ctx.r3.u32 + 32) + 64);
    if (Load8(part + 168) == kFixed)
        return part;
    GuestFrame frame(ctx, base, 32);
    const uint32_t copy = frame.Address(0);  // the physics wants four numbers
    Copy(copy, speed, 12);
    StoreFloat(copy + 12, Real(kZero));
    return Call(ctx, base, physics_body_set_speed, part, copy);
})
