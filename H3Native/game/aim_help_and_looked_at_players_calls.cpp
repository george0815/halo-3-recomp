// Helping a player to aim, reading a value from a curve, and finding the player somebody looks at (to show the name).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820993F0, player_get_look_direction);
H3_GAME_FUNCTION(82099D70, unit_get_aiming_object);
H3_GAME_FUNCTION(82099EE0, object_get_lightmap_probe);
H3_GAME_FUNCTION(82099F30, object_get_marker_position);
H3_GAME_FUNCTION(8209A3C8, unit_is_seen_in_third_person);
H3_GAME_FUNCTION(8209A590, unit_get_view);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209BB38, place_get_cluster);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);
H3_GAME_FUNCTION(8209C2F8, sphere_is_in_cone);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8212BA38, unit_get_zoom_magnification);
H3_GAME_FUNCTION(821B6F48, ray_plane_intersection);
H3_GAME_FUNCTION(82278C28, unit_get_aim_help);
H3_GAME_FUNCTION(82279120, aim_find_target);
H3_GAME_FUNCTION(8227A5E0, way_between_places_is_free);
H3_GAME_FUNCTION(8227A740, aim_get_target_motion);
H3_GAME_FUNCTION(8227AD98, unit_find_vehicle_or_turret);
H3_GAME_FUNCTION(82295B08, following_camera_get_place);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // The object that carries another one, or that one's carrier, and so on until the last
    uint32_t OutermostCarrier(PPCContext& ctx, uint32_t object)
    {
        uint32_t last = kNone;
        for (uint32_t now = object; now != kNone; now = Load32(Data(ctx, now) + 16))
            last = now;
        return last;
    }
}

// Reads a value from a list of points that make a curve, for example how fast a stick turns the view. In between the points it is a straight line.
//   In:  r3 (short) how many points; f1 where, -1 to 1; r4 the points, for 0 to 1. Below 0 it is the same curve with the other sign
//   Out: f1 = the value
// (name unconfirmed)
H3_REPLACE_FLOAT(820992B8, curve_get_value_both_sides, {
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = int16_t(ctx.r3.u32), last = count - 1;
    const uint32_t points = ctx.r4.u32;
    const double where = ctx.f1.f64;
    // Between which two points is it? The last one counts for all that lies beyond
    const double scaled = Single(std::fabs(where) * Single(double(last))), end = Single(Single(double(count)) - Real(kOne));
    double position = scaled > Real(kZero) ? scaled : Real(kZero);
    position = position < end ? position : end;
    const int32_t index = int16_t(objects::TruncateToInt32(position));
    const int32_t before = int16_t(std::max(index, 0) >= last ? last : std::max(index, 0));
    const int32_t after = int16_t(std::min(before + 1, last));
    // Straight from one point to the next
    const double value = Real(points + uint32_t(before) * 4), next = Real(points + uint32_t(after) * 4);
    const double result = Single(Single(next - value) * Single(position - Single(double(before))) + value);
    return where < Real(kZero) ? -result : result;
})

// Looks for something near the middle of a player's view, so that the game can help to aim: slow down the stick, turn along with the target, and let
// the bullets fly to it.
//   In:  r3 player; r4 wishes: 1 it is for hitting, not shooting, 2 the place on the target is wanted too; r5 which way the player looks; r6 level of
//        the zoom; r7 where to put {how fast the target moves to the side, and up, +8 how much to help}; r8 where to put the target {its player or
//        -1, +4 the object or -1, +8 which marker, +12 and +16 how near the middle for two kinds of help, +20 the place, seen from the marker, +32
//        bits: 1 as given, 4 there is a place}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82099800, player_find_aim_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kForHitting = 1, kWantsPlace = 2 };
    enum : uint32_t { kHasPlace = 4 };
    constexpr uint32_t kPlayerSize = 880, kUnitTypes = 0x1003, kAlmost = 0x820265BC, kFarthest = 0x82022BBC;  // 0.9; 15
    const uint32_t slot = ctx.r3.u32, wishes = ctx.r4.u32, direction = ctx.r5.u32, zoom = ctx.r6.u32, motion = ctx.r7.u32, target = ctx.r8.u32;
    GuestFrame frame(ctx, base, 416);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(motion + i, 0);
    for (uint32_t i = 0; i < 36; i += 4)
        Store32(target + i, 0);
    Store32(target + 4, kNone);
    Store32(target + 8, kNone);
    Store32(target, kNone);
    if ((wishes & kForHitting) != 0)
        Store32(target + 32, Load32(target + 32) | 1);

    const uint32_t playerHandle = slot != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (slot + 1) * 4) : kNone;
    const uint32_t player = TlsElement(ctx, kPlayers, playerHandle, kPlayerSize), unit = Load32(player + 40);
    const uint32_t aimer = Call(ctx, base, unit_get_aiming_object, unit);  // the unit, or the vehicle or turret it uses
    const uint32_t group = aimer != kNone ? Call(ctx, base, object_get_lightmap_probe, OutermostCarrier(ctx, aimer)) : kNone;

    // What the weapon says about help
    const uint32_t help = frame.Address(96);
    Store8(help, 0);
    if (!True(Call(ctx, base, unit_get_aim_help, aimer, wishes, zoom, help)))
        return ctx.r3.u32;
    const uint32_t sitsOn = Call(ctx, base, unit_find_vehicle_or_turret, Load32(player + 40));
    const uint32_t character = Load32(player + 40), eye = frame.Address(80), scratch = frame.Address(48);
    if (Call(ctx, base, unit_is_seen_in_third_person, character, frame.Address(28)) == 0)
        Call(ctx, base, unit_get_view, character, eye, scratch);
    else
        Call(ctx, base, following_camera_get_place, character, eye, scratch);

    // Start a bit in front of the eye (or camera): nearly as far as the weapon's own place, so that nothing behind it counts
    const uint32_t start = frame.Address(16), weaponPlace = help + 52;
    const double lookX = Real(direction), lookY = Real(direction + 4), lookZ = Real(direction + 8);
    const double eyeX = Real(eye), eyeY = Real(eye + 4), eyeZ = Real(eye + 8);
    const double alongZ = Single(lookZ * Single(Real(weaponPlace + 8) - eyeZ));
    const double alongY = Single(lookY * Single(Real(weaponPlace + 4) - eyeY) + alongZ);
    const double along = Single(Single(lookX * Single(Real(weaponPlace) - eyeX) + alongY) * Real(kAlmost));
    StoreFloat(start, Single(lookX * along + eyeX));
    StoreFloat(start + 4, Single(lookY * along + eyeY));
    StoreFloat(start + 8, Single(lookZ * along + eyeZ));

    // {the object, which marker, .., +52 (bool) .., +56 way to it, .., +88 and +92 how near the middle, +96 how much}
    const uint32_t found = frame.Address(160);
    if (!True(Call(ctx, base, aim_find_target, help, start, direction, group, sitsOn, Load32(player + 312), found)))
        return ctx.r3.u32;
    Store32(target + 12, Load32(found + 88));
    Store32(target + 16, Load32(found + 92));
    StoreFloat(motion + 8, (Load32(help + 32) & 2) != 0 ? Real(kOne) : Real(found + 96));

    // How fast do both move? Seen from a vehicle or lift that carries them, if it is the same one: {velocity, +12 what carries it}, and two more
    // words
    const uint32_t object = Load32(found);
    const uint32_t ownSpeed = frame.Address(0), ownCarrier = ownSpeed + 12, ownSecond = frame.Address(64), ownThird = frame.Address(32);
    const uint32_t itsSpeed = scratch, itsCarrier = frame.Address(28), itsSecond = frame.Address(72), itsThird = frame.Address(68);
    const auto GetOwnSpeed = [&](uint32_t seenFromCarrier) {
        Call(ctx, base, aim_get_target_motion, Load32(player + 40), seenFromCarrier, ownSpeed, ownCarrier, ownSecond, ownThird);
    };
    const auto GetItsSpeed = [&](uint32_t seenFromCarrier) {
        Call(ctx, base, aim_get_target_motion, object, seenFromCarrier, itsSpeed, itsCarrier, itsSecond, itsThird);
    };
    GetOwnSpeed(0);
    GetItsSpeed(0);
    if (Load32(ownCarrier) != kNone || Load32(ownSecond) != kNone)
        if (Load32(ownCarrier) == Load32(itsCarrier) && Load32(ownSecond) == Load32(itsSecond) && Load32(ownThird) == Load32(itsThird))
        {
            GetOwnSpeed(1);
            GetItsSpeed(1);
        }
    bool isOwnCarrier = false;  // the target is what carries the player: then it stands still
    if (Load32(ownCarrier) != kNone && OutermostCarrier(ctx, object) == group)
    {
        GetOwnSpeed(1);
        isOwnCarrier = true;
    }
    const auto Difference = [&](uint32_t i) { return Single((isOwnCarrier ? Real(kZero) : Real(itsSpeed + i)) - Real(ownSpeed + i)); };
    const double speedX = Difference(0), speedY = Difference(4), speedZ = Difference(8);

    // As angles: how fast must the view turn to follow?
    const double wayX = Real(found + 56), wayY = Real(found + 60), wayZ = Real(found + 64);
    const double flatSquared = Single(wayX * wayX + Single(wayY * wayY));
    if (flatSquared > Real(kAlmostNothing))
    {
        const double flat = Single(std::sqrt(flatSquared));
        const double away = Single(Single(wayY * speedY + Single(wayX * speedX)) / flat);
        const double sideways = Single(wayX * speedY - Single(wayY * speedX));
        StoreFloat(motion, Single(sideways / flatSquared));
        StoreFloat(motion + 4, Single(Single(speedZ * flat - Single(away * wayZ)) / Single(wayZ * wayZ + flatSquared)));
    }
    else
    {
        Store32(motion, Load32(kZero));
        Store32(motion + 4, Load32(kZero));
    }

    if (Real(target + 12) > Real(kZero) || Real(target + 16) > Real(kZero) || Load8(found + 52) != 0)
    {
        Store32(target + 4, object);
        Store32(target + 8, Load32(found + 4));
    }
    const uint32_t aimedAt = Load32(target + 4);
    if (aimedAt == kNone)
        return ctx.r3.u32;
    if ((1u << (Load8(ObjectEntry(ctx, aimedAt) + 3) & 31) & kUnitTypes) != 0)
        Store32(target, Load32(Data(ctx, aimedAt) + 380));
    if ((wishes & kWantsPlace) == 0)
        return ctx.r3.u32;

    // Where does the view go through a flat surface that stands at the marker and faces the player?
    const uint32_t marker = scratch, facing = frame.Address(0), plane = scratch;
    Call(ctx, base, object_get_marker_position, aimedAt, Load32(target + 8), marker);
    const double startX = Real(start), startY = Real(start + 4), startZ = Real(start + 8);
    const double markerX = Real(marker), markerY = Real(marker + 4), markerZ = Real(marker + 8);
    StoreFloat(facing, Single(startX - markerX));
    StoreFloat(facing + 4, Single(startY - markerY));
    StoreFloat(facing + 8, Single(startZ - markerZ));
    Call(ctx, base, vector3d_normalize, facing);
    const double offset = Single(Real(facing + 8) * markerZ + Single(Real(facing + 4) * markerY));
    const double planeDistance = Single(Real(facing) * markerX + offset);
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(plane + i, Load32(facing + i));
    StoreFloat(plane + 12, planeDistance);
    Call(ctx, base, ray_plane_intersection, start, direction, plane);
    const double distance = ctx.f1.f64;
    const double x = Single(Single(Real(direction) * distance + startX) - markerX);
    const double y = Single(Single(Real(direction + 4) * distance + startY) - markerY);
    const double z = Single(Single(Real(direction + 8) * distance + startZ) - markerZ);
    if (Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))) > Real(kFarthest))
        return ctx.r3.u32;
    StoreFloat(target + 20, x);
    StoreFloat(target + 24, y);
    StoreFloat(target + 28, z);
    Store32(target + 32, Load32(target + 32) | kHasPlace);
    return ctx.r3.u32;
})

// Gives in which part of the level ("cluster") a place is.
//   In:  r3 the place
//   Out: r3 = number of the structure * 256 + cluster, or -1 when it is outside
// (name unconfirmed)
H3_REPLACE_INT(8209BB38, place_get_cluster, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t structure = frame.Address(0), leaf = Call(ctx, base, level_find_leaf_of_point, ctx.r3.u32, structure);
    return leaf != kNone ? Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(structure), leaf) : kNone;
})

// Finds the player that another one looks at, for example to show the name over the head. Other players must be nearly in the middle of the picture.
//   In:  r3 which player at this console
//   Out: r3 = the other player's handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(8209C570, player_find_looked_at, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlayerSize = 880, kViewSize = 968, kInputSize = 108;
    constexpr uint32_t kFar = 0x8202A318, kNear = 0x82022850;             // 40 and 10
    constexpr uint32_t kSmallAngle = 0x82000D58, kLargeAngle = 0x82000D60;  // 3 and 20 degrees, with 64 bits
    const uint32_t user = ctx.r3.u32;
    // Only when the player looks through the character's eyes or follows it (the two usual cameras)
    const int32_t camera = int16_t(Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412));
    if (camera != 0 && camera != 1)
        return kNone;
    const auto GetPlayer = [&] { return user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) : kNone; };
    const uint32_t looking = GetPlayer(), player = TlsElement(ctx, kPlayers, looking, kPlayerSize), unit = Load32(player + 40);
    if (unit == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 256);
    const uint32_t aimer = Call(ctx, base, unit_get_aiming_object, unit);
    const uint32_t eye = TlsSlot(ctx, tls::kObservers) + user * kViewSize + 272, direction = frame.Address(24);
    Call(ctx, base, player_get_look_direction, GetPlayer(), TlsSlot(ctx, tls::kPlayerControlGlobals) + (user + 9) * kInputSize, direction);
    const uint32_t cluster = Call(ctx, base, place_get_cluster, eye);
    double zoom = Real(kOne);
    if (aimer != kNone)
    {
        const uint32_t level = user != kNone ? Load16(TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kInputSize + 1002) : kNone;
        Call(ctx, base, unit_get_zoom_magnification, aimer, level);
        zoom = ctx.f1.f64;
    }

    // Two cones in which others are looked for: a long narrow one, and a short wide one
    struct Cone
    {
        double length, sine, cosine;
    };
    const auto MakeCone = [&](uint32_t length, uint32_t angle) {
        Cone cone{Single(zoom * Real(length)), 0, 0};
        ctx.f1.f64 = std::bit_cast<double>(Load64(angle));
        Call(ctx, base, math_sine);
        cone.sine = Single(ctx.f1.f64);
        ctx.f1.f64 = std::bit_cast<double>(Load64(angle));
        Call(ctx, base, math_cosine);
        cone.cosine = Single(ctx.f1.f64);
        return cone;
    };
    const Cone narrow = MakeCone(kFar, kSmallAngle), wide = MakeCone(kNear, kLargeAngle);
    if ((cluster >> 8 & 0xFF) == 255)
        return kNone;  // the camera is outside of the level

    double nearest = Real(kLargest), nearestFriend = nearest;
    uint32_t found = kNone, foundFriend = kNone;
    const uint32_t ownCarrier = OutermostCarrier(ctx, aimer), iterator = frame.Address(52), middle = frame.Address(8);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, TlsSlot(ctx, kPlayers));
    for (uint32_t other = Call(ctx, base, data_iterator_next, iterator); other != 0; other = Call(ctx, base, data_iterator_next, iterator))
    {
        const uint32_t body = Load32(other + 40), handle = Load32(iterator + 4);
        if (body == kNone || handle == looking || OutermostCarrier(ctx, body) == ownCarrier)
            continue;
        const bool isFriend = True(Call(ctx, base, teams_are_friendly, Load32(player + 312), Load32(other + 312)));
        const uint32_t data = Data(ctx, body);
        const auto IsInside = [&](const Cone& cone) {
            ctx.f1.f64 = Real(data + 44);  // the size of a ball around the object, at +32
            ctx.f2.f64 = cone.length;
            ctx.f3.f64 = cone.sine;
            ctx.f4.f64 = cone.cosine;
            return True(Call(ctx, base, sphere_is_in_cone, data + 32, 0u, eye, direction));
        };
        const bool isInNarrow = IsInside(narrow), isFriendInWide = isFriend && IsInside(wide);
        if (!isInNarrow && !isFriendInWide)
            continue;
        Call(ctx, base, object_get_center_of_mass, body, middle);
        const double x = Single(Real(eye) - Real(middle)), y = Single(Real(eye + 4) - Real(middle + 4)), z = Single(Real(eye + 8) - Real(middle + 8));
        const double distance = Single(y * y + Single(x * x + Single(z * z)));  // squared
        const auto IsVisible = [&] {
            ctx.f1.f64 = Real(kZero);
            return True(Call(ctx, base, way_between_places_is_free, eye, middle, 0u, aimer, body, 0u));
        };
        if (isInNarrow && distance < nearest && IsVisible())
        {
            found = handle;
            nearest = distance;
        }
        // (A friend in the wide cone only counts when somebody was found in the narrow one, so this never changes the result)
        if (found != kNone && isFriendInWide && distance < nearestFriend && IsVisible())
        {
            foundFriend = handle;
            nearestFriend = distance;
        }
    }
    return found != kNone ? found : foundFriend;
})
