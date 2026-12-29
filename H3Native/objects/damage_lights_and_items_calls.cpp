// Larger functions for objects and units: damage (explosions, hits, and what breaks when), lights on objects, the weapons that a character
// starts with, items that are thrown away, and how a vehicle feels bumps.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208D430, crt_sort);  // sorts a list
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820DE710, object_function_value_get);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EA4F8, function_evaluate);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F5A58, object_body_vitality_get);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FC768, object_root_has_flag_40);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8210DC58, reference_record_release_list);
H3_GAME_FUNCTION(8210DCC8, light_connect_to_map);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A38, object_delete_at_once);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(82116B10, color_function_evaluate);
H3_GAME_FUNCTION(821171B0, object_get_marker_point);
H3_GAME_FUNCTION(8217A670, game_time_get_seconds);
H3_GAME_FUNCTION(821E0738, vehicle_update_player_riders);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(8222C3C8, breakable_things_break_near);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(82255000, group_get_bounds);
H3_GAME_FUNCTION(8225CB30, group_find_nearest_place);
H3_GAME_FUNCTION(8225CE40, object_find_free_place);
H3_GAME_FUNCTION(8225E1F8, object_get_main_material_type);
H3_GAME_FUNCTION(82318D78, object_add_speed);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(823287F0, unit_empty_hands);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82329B30, object_history_points_set);
H3_GAME_FUNCTION(8232A940, unit_show_melee_hit);
H3_GAME_FUNCTION(8232DDA8, unit_get_camera_origin);
H3_GAME_FUNCTION(82333DA8, light_set_flag_2);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82337798, damage_is_covered);
H3_GAME_FUNCTION(82337C40, object_takes_damage);
H3_GAME_FUNCTION(82337DF0, object_definition_flag_roll);
H3_GAME_FUNCTION(82337F80, damage_object_in_area);
H3_GAME_FUNCTION(823394D0, object_get_damage_factor);
H3_GAME_FUNCTION(8233A4E0, object_begin_effect);
H3_GAME_FUNCTION(8233A760, variant_allows_object);
H3_GAME_FUNCTION(8233A980, damage_part_answer);
H3_GAME_FUNCTION(8233B630, object_damage_part);
H3_GAME_FUNCTION(8233BFA8, vehicle_find_passengers);
H3_GAME_FUNCTION(8233E310, positions_weight_at_point);
H3_GAME_FUNCTION(8233EC10, target_point_get);
H3_GAME_FUNCTION(8234B418, weapon_magazine_set_rounds);
H3_GAME_FUNCTION(823516C0, object_turn_into_other);
H3_GAME_FUNCTION(8235C1E8, object_stand_upright);
H3_GAME_FUNCTION(823AAFC0, object_tell_damage_answer);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Bits of object types: 0 a character on foot, 1 a vehicle, 12 a creature. Those three can be controlled ("units")
    constexpr uint32_t kUnitTypes = 0x1003, kVehicleType = 1, kWeaponType = 2;
    constexpr uint32_t kLightSize = 228, kPlayerSize = 880;
    constexpr uint32_t kUp = 0x8203AAE4;
    constexpr uint32_t kDamageSize = 148;         // everything about one piece of damage

    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }
    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsUnit(uint32_t type) { return (ShiftBit(type) & kUnitTypes) != 0; }
    // How long one tick is in seconds, how many a second has, and which one it is now
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    int32_t Now(const PPCContext& ctx) { return int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)); }
    // The nearest whole number of ticks for a time in seconds
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        return int32_t(uint32_t(h3::native::cseries::ppc::Fctiwz(Single(seconds * TicksPerSecond(ctx) + Real(kHalf)))));
    }
    // 1: the campaign, 2: multiplayer
    uint32_t GameKind(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16); }
    // Only a guest in somebody else's game: the host decides what happens there
    bool IsGuest(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }

    // Keeps a number between two others. A number that isn't one (NaN) becomes the lowest, as in the original
    double Clamp(double value, double lowest, double highest)
    {
        if (!(value > lowest))
            return lowest;
        return value < highest ? value : highest;
    }
    // The object that an object hangs on in the end: itself, or the outermost one
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t outermost = object;
        for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
            outermost = i;
        return outermost;
    }
}

// Gives a unit the weapons and grenades that it starts with, from one of the lists in the level ("starting profile").
//   In:  r3 the unit's handle; r4 which list {.., +32 and +36 how much shield and health is missing, +52 two weapons, +80 how many grenades
//        of each of the four kinds}; r5 1: first take away all that it has; r6 1: the weapons vanish when they are dropped
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82328558, unit_add_equipment, {
    constexpr uint32_t kProfileSize = 84, kWeapons = 52, kWeaponSize = 20, kGrenadeKinds = 4, kVanishes = 16;
    const uint32_t unit = ctx.r3.u32, removesFirst = ctx.r5.u32, vanishes = ctx.r6.u32;
    const int32_t which = int16_t(ctx.r4.u32);
    if (unit == kNone || which == -1)
        return unit;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const uint32_t profile = Load32(Load32(kScenario) + 588) + uint32_t(which) * kProfileSize, data = Data(ctx, unit);
    const uint32_t grenades = data + 652;
    uint32_t result = unit;
    if (True(removesFirst))
    {
        result = Call(ctx, base, unit_empty_hands, unit);
        StoreFloat(data + 252, Real(kOne));
        StoreFloat(data + 248, Real(kOne));
        for (uint32_t i = 0; i < kGrenadeKinds; ++i)
            Store8(grenades + i, 0);
    }
    for (uint32_t i = 0; i < 2; ++i)
    {
        // {which weapon, +4 how many shots are loaded, +6 how many more there are}
        const uint32_t entry = profile + kWeapons + i * kWeaponSize, description = frame.Address(0);
        if (Load32(entry) == kNone)
            continue;
        Call(ctx, base, object_description_begin, description, Load32(entry), unit, 0u);
        const uint32_t weapon = result = Call(ctx, base, object_new, description);
        if (weapon == kNone)
            continue;
        const uint32_t weaponData = Data(ctx, weapon);
        if (int32_t(Load32(TagData(Load32(weaponData)) + 1092)) > 0)  // it has a magazine
            Call(ctx, base, weapon_magazine_set_rounds, weapon, 0u, uint32_t(Load16(entry + 4)), uint32_t(Load16(entry + 6)));
        if (True(vanishes))
            Store8(weaponData + 352, Load8(weaponData + 352) | kVanishes);
        // Put it into the unit's hands. If there is no place, remove it
        result = Call(ctx, base, unit_give_weapon, unit, weapon, 1u);
        if (!True(result))
            result = Call(ctx, base, object_delete, weapon);
    }
    StoreFloat(data + 252, Single(Real(data + 252) - Real(profile + 36)));
    StoreFloat(data + 248, Single(Real(data + 248) - Real(profile + 32)));
    for (uint32_t i = 0; i < kGrenadeKinds; ++i)
    {
        const uint32_t count = Load8(profile + 80 + i) + Load8(grenades + i);
        Store8(grenades + i, count);
        // The first kind that it has is the one that it throws, if none is chosen yet
        if (Load8(data + 650) == 0xFF && int8_t(count) > 0)
        {
            Store8(data + 650, i);
            Store8(data + 651, i);
        }
    }
    return result;
})

// Notices how a unit is shaken: works out how much it was pushed in the last ticks, from where it was then. Its animations and the player's
// controller use that. Strong bumps set bits.
//   In:  r3 the unit's handle. In its data: +372 bits (24 a strong push, 25 so strong that somebody falls off, 26 begin again), +704 the
//        push forward, to the left and up, each from -1 to 1, +716 the last six places, +788 which of them is the oldest, +792 when it was
//        moved to another place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82329BF8, unit_update_shaking, {
    constexpr uint32_t kStrong = 0x01000000, kFallsOff = 0x02000000, kBeginAgain = 26;
    constexpr uint32_t kPlaces = 6, kTicksAfterMove = 30;
    constexpr uint32_t kThree = 0x820242D4, kTwo = 0x820242D8, kMinusOne = 0x82032938, kPart = 0x8203385C;  // the last: 0.2
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), push = data + 704, places = data + 716;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    Store32(data + 372, Load32(data + 372) & ~kFallsOff & ~kStrong);

    // Units that are bound to others aren't shaken by themselves, except characters that walk
    bool isBound = false;
    if (Bit(Load32(data + 276), 2))
        isBound = Load8(Data(ctx, unit) + 154) != 0 || !True(Call(ctx, base, unit_state_ask_at_28, unit));

    // How it is turned {scale, +4 forward, +16 left, +28 up, +40 place}, and how much it feels {forward, +4 to the side, +8 up, +12 from
    // where on it is strong, +16 from where on it falls off}
    const uint32_t matrix = frame.Address(48), feels = frame.Address(16);
    uint32_t result = Call(ctx, base, unit_get_camera_origin, unit, matrix, feels);
    double wanted[3];
    if (!True(result) || isBound)
        for (uint32_t i = 0; i < 3; ++i)
            wanted[i] = Real(kZeroVector + i * 4);
    else
    {
        const uint32_t forward = matrix + 4, up = matrix + 28, place = matrix + 40;
        const uint32_t oldest = uint32_t(Short(data + 788));
        // Forget the old places after it was moved, else that would look like a huge push
        if (Bit(Load32(data + 372), kBeginAgain))
        {
            result = Call(ctx, base, object_history_points_set, unit, place);
            Store32(data + 372, Load32(data + 372) & ~(1u << kBeginAgain));
        }
        if (GameKind(ctx) == 2)
            if (const uint32_t moved = Load32(data + 792); moved != kNone &&
                int32_t(uint32_t(Now(ctx)) - moved) <= int32_t(kTicksAfterMove))
                result = Call(ctx, base, object_history_points_set, unit, place);

        const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8);
        const double ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
        const double leftX = Single(fz * uy - Single(uz * fy)), leftY = Single(uz * fx - Single(fz * ux));
        const double leftZ = Single(fy * ux - Single(uy * fx));

        // The push (how much the speed has changed): the place now, minus twice the one of three ticks ago, plus the one of six ticks ago
        const double perSecond = Single(Real(kOne) / Single(TickSeconds(ctx) * Real(kThree)));
        const double scale = Single(perSecond * perSecond);
        const int32_t next = int32_t(oldest + 1) % int32_t(kPlaces), middle = int32_t(oldest + 3) % int32_t(kPlaces);
        const uint32_t old = places + oldest * 12, half = places + uint32_t(middle) * 12;
        double pushed[3];
        for (uint32_t i = 0; i < 3; ++i)
            pushed[i] = Single(-(Real(half + i * 4) * Real(kTwo) - Real(old + i * 4)));
        Copy(old, place, 12);
        Store16(data + 788, uint32_t(next));
        for (uint32_t i = 0; i < 3; ++i)
            pushed[i] = Single(Single(Real(place + i * 4) + pushed[i]) * scale);

        result = Load32(place + 4);  // (a leftover)

        // As the unit itself sees it
        const auto Along = [&](double x, double y, double z) {
            return Single(x * pushed[0] + Single(z * pushed[2] + Single(y * pushed[1])));
        };
        const double ahead = Single(Along(fx, fy, fz) * Real(feels)), side = Single(Along(leftX, leftY, leftZ) * Real(feels + 4));
        const double upward = Single(Along(ux, uy, uz) * Real(feels + 8));

        const double absAhead = std::fabs(ahead), absSide = std::fabs(side), absUp = std::fabs(upward);
        const double sideOrUp = absSide > absUp ? absSide : absUp, strongest = absAhead > sideOrUp ? absAhead : sideOrUp;
        if (const double least = Real(feels + 12); least > Real(kZero) && strongest > least)
            Store32(data + 372, Load32(data + 372) | kStrong);
        if (const double least = Real(feels + 16); least > Real(kZero) && strongest > least)
            if (Load32(data + 16) != kNone && Load16(data + 582) != 0xFFFF && IsGuest(ctx))
                Store32(data + 372, Load32(data + 372) | kFallsOff);
        wanted[0] = Clamp(ahead, Real(kMinusOne), Real(kOne));
        wanted[1] = Clamp(side, Real(kMinusOne), Real(kOne));
        wanted[2] = Clamp(upward, Real(kMinusOne), Real(kOne));
    }
    // Change softly: one fifth of the way each tick
    for (uint32_t i = 0; i < 3; ++i)
    {
        const double now = Real(push + i * 4);
        StoreFloat(push + i * 4, Single(Single(wanted[i] - now) * Real(kPart) + now));
    }
    return result;
})

// Lets a unit drop something, or throw it away.
//   In:  r3 the unit's handle; r4 the thing's; r5 the name of the place on the unit where it begins (-1 or 0: its hand); r7 1: throw it
//        forward
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232A300, unit_drop_item, {
    constexpr uint32_t kHand = 37, kOtherHand = 820;   // names of places on a model
    constexpr uint32_t kExpression = 0x82042B64, kFile = 0x82042B50, kLine = 9648;  // for looking for errors: who asks for a random number
    constexpr uint32_t kSlowest = 0x82022510, kSpread = 0x82058C4C, kAngle = 0x82000A00,
        kMostSpeed = 0x8202A1A4;  // 0.8; 0.4; 22.5 degrees; 4
    constexpr uint32_t kInHands = 0x400, kDoesNotMove = 4, kCampaign = 1;
    const uint32_t unit = ctx.r3.u32, throws = ctx.r7.u32, unitData = Data(ctx, unit), itemData = Data(ctx, ctx.r4.u32);
    uint32_t item = ctx.r4.u32, place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    if (place == kNone || place == 0)
    {
        const uint32_t count = Call(ctx, base, object_markers_get, unit, kHand, frame.Address(64), 1u, 0u);
        place = int16_t(count) != 0 ? kHand : kOtherHand;
    }
    Call(ctx, base, object_attach_to_marker, unit, place, item, 0u);
    Call(ctx, base, objects_detach, item);
    if (True(throws) && Bit(Load32(unitData + 276), 2) && ShiftBit(uint32_t(Byte(itemData + 154))) == 1u << kWeaponType)
    {
        // While its animation still holds the weapon, it throws another one that looks the same
        item = Call(ctx, base, object_turn_into_other, item);
    }
    Call(ctx, base, object_stand_upright, item);

    // The unit's own speed. If the thing is on something that moves (a lift), only what is faster than that
    const uint32_t speed = frame.Address(0), moverSpeed = frame.Address(16), center = frame.Address(32);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    Call(ctx, base, object_get_center_of_mass, item, center);
    const bool isOnMover = True(Call(ctx, base, object_early_mover_transform_point, item, center, moverSpeed, frame.Address(48), 1u, 0u));
    double mover[3], own[3], thrown[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        mover[i] = Real(moverSpeed + i * 4);
        own[i] = isOnMover ? Single(Real(speed + i * 4) - mover[i]) : Real(speed + i * 4);
    }
    const uint32_t aim = unitData + 424;
    if (True(throws))
    {
        // Roughly to where the unit aims, at 0.8 to 1.2 units per second
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        const double fast = Single(NextRandomUnit(seed) * Real(kSpread) + Real(kSlowest));
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kAngle);
        Call(ctx, base, direction_randomize, seed, kExpression, kFile, kLine, aim, 0u, 0u, speed);
        for (uint32_t i = 0; i < 3; ++i)
            thrown[i] = Single(Real(speed + i * 4) * fast);
    }
    else
        for (uint32_t i = 0; i < 3; ++i)
            thrown[i] = Real(aim + i * 4);
    // Plus the part of the unit's speed that goes in that direction
    const double x = Real(aim), y = Real(aim + 4), z = Real(aim + 8);
    const double along = Single(x * own[0] + Single(z * own[2] + Single(y * own[1])));
    StoreFloat(speed, Single(thrown[0] + Single(x * along)));
    StoreFloat(speed + 4, Single(thrown[1] + Single(y * along)));
    StoreFloat(speed + 8, Single(thrown[2] + Single(z * along)));

    // Not faster than 4 units per second, except for units that fall as a body without control
    const uint32_t bodyData = Data(ctx, unit), bits = Load32(bodyData + 172);
    const bool isFalling = Bit(bits, 3) && (Bit(bits, 1) || Bit(bits, 2)) && Load32(bodyData + 164) != kNone;
    if (!isFalling)
    {
        ctx.f1.f64 = Real(kMostSpeed);
        Call(ctx, base, vector3d_clamp_length, speed);
    }
    Store32(itemData + 356, unit);  // so that it doesn't hit the one who threw it
    Store32(itemData + 172, Load32(itemData + 172) & ~kInHands);
    if (isOnMover)
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(speed + i * 4, Single(Real(speed + i * 4) + mover[i]));
    Call(ctx, base, object_set_velocities_and_wake, item, kZeroVector, kZeroVector);
    if ((Load8(Data(ctx, item) + 352) & kDoesNotMove) == 0)
        Call(ctx, base, object_add_speed, item, kNone, 0u, speed, 0u);

    // Is there room for it? If not, the campaign removes it, unless it belongs to the level
    ctx.f1.f64 = Real(kZero);
    uint32_t result = Call(ctx, base, object_find_free_place, item, unit, 0u, 6u);
    if (!True(result))
    {
        result = Call(ctx, base, object_is_map_variant_placed, item);
        if (!True(result) && GameKind(ctx) == kCampaign)
            result = Call(ctx, base, object_delete, item);
    }
    return result;
})

// Works out what an attack with the fist or the weapon's butt does: how much damage it has, what it hits, and the effect that is seen and
// heard there.
//   In:  r3 the unit's handle; r4 which attack: 0 the usual one, 1 when it lands on somebody, 2 the other one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232ABD8, unit_melee_damage, {
    constexpr uint32_t kMarker = 10;                           // the name of the place that hits
    constexpr uint32_t kWhatToHit = 0x82F03B34, kTenth = 0x82022DBC, kFrameSeconds = 0x8202AED4;  // 0.1; 1/30
    constexpr uint32_t kMelee = 12, kIsMelee = 0x10000, kHasOwnMelee = 15, kSeatHasMelee = 11;
    const uint32_t unit = ctx.r3.u32;
    const int32_t attack = int16_t(ctx.r4.u32);
    if (IsGuest(ctx))
        return unit;
    const uint32_t data = Data(ctx, unit), tag = TagData(Load32(data));
    uint32_t result = unit;

    // Which damage: from the unit itself, from what kind of character it is, from the seat that it sits in, or from its weapon
    uint32_t damageTag;
    if (attack == 1)
        damageTag = Load32(tag + 564);
    else if (attack == 2)
        damageTag = Load32(tag + 580);
    else
    {
        damageTag = Load32(tag + 484);
        const uint32_t actor = result = Load32(data + 364);
        if (actor != kNone)
        {
            const uint32_t properties = result = Call(ctx, base, actor_get_current_weapon_properties, actor);
            if (properties != 0 && Load32(properties + 220) != kNone)
                damageTag = Load32(properties + 220);
        }
        else
            result = kNone;
        const uint32_t vehicle = Load32(data + 16);
        const int32_t seatIndex = Short(data + 582), slot = Byte(data + 602);
        if (vehicle != kNone && seatIndex != -1)
        {
            const uint32_t seat = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + uint32_t(seatIndex) * 228;
            if (Bit(Load32(seat), kSeatHasMelee))
                damageTag = Load32(tag + 500);
        }
        else if (slot != -1)
            if (const uint32_t weapon = Load32(data + (uint32_t(slot) + 152) * 4); weapon != kNone)
                if (const uint32_t weaponTag = TagData(Load32(Data(ctx, weapon))); Bit(Load32(weaponTag + 428), kHasOwnMelee))
                    damageTag = Load32(weaponTag + 588);
    }
    if (damageTag == kNone)
        return result;

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t place = frame.Address(0), direction = frame.Address(24), away = frame.Address(40), damage = frame.Address(64);
    const uint32_t eyes = data + 32;
    Copy(direction, data + 96, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(away + i, -Real(direction + i));
    // Where it hits
    Copy(place, eyes, 12);
    if (attack == 1)
    {
        // From above: a bit over the feet
        Call(ctx, base, object_get_origin, unit, place);
        StoreFloat(place + 8, Single(Real(place + 8) + Real(kTenth)));
    }
    else if (attack == 0)
    {
        const uint32_t marker = frame.Address(224), hit = frame.Address(336);
        if (int16_t(Call(ctx, base, object_markers_get, unit, kMarker, marker, 1u, 0u)) == 1)
        {
            // The hand or the weapon itself, unless a wall is in between
            Copy(direction, marker + 60, 12);
            Store16(hit + 32, kNone);
            Copy(place, marker + 96, 12);
            if (True(Call(ctx, base, collision_test_between, Whole{Load64(kWhatToHit)}, eyes, place, unit, kNone, hit)))
                Copy(place, eyes, 12);
        }
    }

    // When the attack began: its animation knows after how many frames it hits
    const uint32_t animation = Call(ctx, base, object_get_animation_channel, unit, 0u);
    Store16(damage + 128, kNone);
    const uint32_t began = uint32_t(Now(ctx) - ToTicks(ctx, Single(Real(animation + 24) * Real(kFrameSeconds))));
    Call(ctx, base, object_placement_data_initialize, damage, damageTag);
    Call(ctx, base, object_get_root_location, unit, damage + 32);
    Store8(damage + 136, kMelee);
    Call(ctx, base, unit_get_damage_owner, unit, damage + 8);
    Copy(damage + 36, place, 12);
    Store32(damage + 24, unit);
    Copy(damage + 108, direction, 12);
    Store32(damage + 28, (unit & 0xFFFF0000) | (began & 0xFFFF));  // a number that is the same only for the same attack
    Store32(damage + 4, Load32(damage + 4) | kIsMelee);
    Copy(damage + 48, eyes, 12);

    // Do it. What was hit is made of some material, which decides about the effect
    const uint32_t hitObject = result = Call(ctx, base, damage_area, damage, kNone, unit);
    if (hitObject != kNone)
    {
        result = Call(ctx, base, object_get_main_material_type, frame.Address(16), hitObject);
        Store16(damage + 128, Load16(result));
    }
    const uint32_t material = Load16(damage + 128), graphics = Load32(kGameGlobalsTag);
    if (int16_t(material) < 0 || int16_t(material) >= int32_t(Load32(graphics + 380)))
        return result;
    if (Load32(graphics + 384) + material * 368 == 0)
        return result;
    return Call(ctx, base, unit_show_melee_hit, unit, damageTag, kNone, 0u, material, direction, place, away);
})

// Before other parts of the level are loaded: removes all objects whose data will not be there any more.
//   In:  r5 one bit for each kind of object (tag): 1 it stays
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82330FA0, object_placement_zones_will_change, {
    constexpr uint32_t kSearches = kPhysicsWorld + 76;  // how many searches through all objects are active
    const uint32_t stays = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, kNone);
    Store32(kSearches, Load32(kSearches) + 1);
    uint32_t result;
    while (True(result = Call(ctx, base, object_iterator_next, search)))
    {
        // Which kind of object, and will its data stay?
        const uint32_t tag = Load32(Load32(search)) & 0xFFFF, object = Load32(search + 20);
        if ((Load32(stays + (tag >> 5) * 4) & 1u << (tag & 31)) != 0)
            continue;
        Call(ctx, base, vehicle_update_player_riders, object);
        Call(ctx, base, object_delete_at_once, object);
    }
    Store32(kSearches, Load32(kSearches) - 1);
    return result;
})

// Updates a light on an object: its color and brightness, which can change with time or with what the object does (how fast it is, for
// example). A light that gives no light is taken out of the level, and put back when it shines again.
//   In:  r3 the light's handle {.., +2 bits, +4 its tag, .., +16 since when, .., +68 or +80 the object, +72 what makes it brighter, +76
//        which of the object's colors it gets, .., +188 1, +192 0, +196, +200 how bright the object makes it, +204 its color}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82333E30, light_update, {
    constexpr uint32_t kIsOn = 1, kIsInLevel = 2, kIsListed = 8, kRunsOnce = 16;  // bits in +2
    constexpr uint32_t kWhite = 0x8203AC94;
    const uint32_t handle = ctx.r3.u32, light = TlsElement(ctx, tls::kLights, handle, kLightSize), tag = TagData(Load32(light + 4));
    uint32_t object = Load32(light + 68);
    if (object == kNone)
        object = Load32(light + 80);
    // Lights on weapons that lie around stay off
    bool isOff = false;
    if (object != kNone)
        if (const uint32_t entry = ObjectEntry(ctx, object); Load8(entry + 3) == kWeaponType)
            isOff = Load32(Load32(entry + 12) + 16) == kNone;
    uint32_t result = handle;
    bool shines = false;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (!isOff)
    {
        const double zero = Real(kZero);
        // How long it is on: in seconds, or as a part of its whole life
        double age = zero;
        if (const uint32_t time = TlsSlot(ctx, kGameTime); time != 0 && Load8(time) != 0)
        {
            age = Single(ToReal(Load32(time + 12) - Load32(light + 16)) * Real(time + 8));
            if ((Load16(light + 2) & kRunsOnce) != 0)
            {
                const double life = Real(tag + 124);
                age = Single(age / (life > Real(kAlmostNothing) ? life : Real(kAlmostNothing)));
            }
        }
        // Four numbers that choose the color and the brightness. Each can come from the object instead, by the name of one of its functions
        const auto FromObject = [&](uint32_t nameAt, double usual) {
            const uint32_t name = Load32(nameAt);
            if (name == 0 || object == kNone)
                return usual;
            result = Call(ctx, base, object_function_value_get, object, name, Load32(light + 4));
            return ctx.f1.f64;
        };
        const double half = Real(kHalf);
        const double colorInput = FromObject(tag + 24, age), brightInput = FromObject(tag + 60, age);
        const double colorRange = FromObject(tag + 28, half), brightRange = FromObject(tag + 64, half);

        const uint32_t color = frame.Address(16), objectColor = frame.Address(0);
        ctx.f1.f64 = colorInput;
        ctx.f2.f64 = colorRange;
        Call(ctx, base, tag_function_evaluate, tag + 40);
        Call(ctx, base, color_function_evaluate, tag + 40, 0u, color);
        ctx.f1.f64 = brightInput;
        ctx.f2.f64 = brightRange;
        result = Call(ctx, base, function_evaluate, tag + 76);
        double bright = ctx.f1.f64;
        StoreFloat(light + 200, Real(light + 196));

        double mixed[3];
        if (Load16(light + 76) != 0xFFFF)
        {
            // It has one of the object's own colors, and gets brighter with one of its functions
            Copy(objectColor, kWhite, 12);
            Call(ctx, base, object_get_marker_point, object, uint32_t(Short(light + 78)), objectColor);
            for (uint32_t i = 0; i < 3; ++i)
                mixed[i] = Single(Real(objectColor + i * 4) * Real(color + i * 4));
            result = Call(ctx, base, object_function_value_get, object, Load32(light + 72), Load32(light + 4));
            StoreFloat(light + 200, ctx.f1.f64);
            bright = Single(ctx.f1.f64 * bright);
        }
        else
            for (uint32_t i = 0; i < 3; ++i)
                mixed[i] = Real(color + i * 4);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(light + 204 + i * 4, Single(mixed[i] * bright));
        // (What these two are for isn't known)
        StoreFloat(light + 192, zero);
        StoreFloat(light + 188, Real(kOne));
        if ((Load16(light + 2) & kIsOn) != 0)
            shines = Real(light + 204) != zero || Real(light + 208) != zero || Real(light + 212) != zero;
    }

    const uint32_t bits = Load16(light + 2);
    // Into the level with it, if it isn't there yet
    if (shines)
    {
        if ((bits & kIsInLevel) != 0)
            return result;
        result = Call(ctx, base, light_set_flag_2, handle, 1u);
        // Not for objects that are hidden or in an unloaded part of the level
        bool isThere = true;
        if (object != kNone)
        {
            result = Call(ctx, base, object_or_parent_is_hidden, object);
            if (True(result))
                isThere = false;
            else
            {
                result = Call(ctx, base, object_root_has_flag_40, object);
                isThere = True(result);
            }
        }
        if (isThere)
            if (const uint32_t lightsAreOn = TlsSlot(ctx, tls::kObjectGlobals); lightsAreOn != 0 && Load8(lightsAreOn) != 0)
                result = Call(ctx, base, light_connect_to_map, handle);
        return result;
    }
    // It doesn't shine: out of the level
    if ((bits & kIsInLevel) == 0)
        return result;
    if ((bits & kIsListed) != 0)
        Call(ctx, base, reference_record_release_list, handle);
    return Call(ctx, base, light_set_flag_2, handle, 0u);
})

// Damages everything around a place, as an explosion or a fist does: the nearest first. Only a certain number of simple things (crates...)
// are damaged at once, so that a big heap doesn't slow the game down.
//   In:  r3 the damage {its tag, +4 bits, .., +32 the place for sounds, +36 the place, .., +48 where it comes from, .., +140 a shape or 0};
//        r4 the object that was hit directly; r5 an object that isn't damaged
//   Out: r3 = the handle of what was damaged the most: a player's unit, else any unit, else any object (-1: nothing)
// (name unconfirmed)
H3_REPLACE_INT(82336BC0, damage_area, {
    constexpr uint32_t kMostObjects = 64, kEntrySize = 12, kNearer = 0x82336BA0;  // the last: a function that says which of two is nearer
    constexpr uint32_t kOnlyPlayers = 2, kIsArea = 0x10001;
    constexpr uint32_t kHasBody = 4, kHurtsRiders = 19;
    constexpr int32_t kMostSimple = 20, kLeastSimple = 5;
    const uint32_t damage = ctx.r3.u32, direct = ctx.r4.u32, spared = ctx.r5.u32, tag = TagData(Load32(damage));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1584);
    const uint32_t walk = frame.Address(20), worst = frame.Address(32), found = frame.Address(64), copyForObject = frame.Address(320);
    const uint32_t copyForChild = frame.Address(480), sorted = frame.Address(640);
    const double zero = Real(kZero);

    // How far it reaches: the largest of three distances, or that of its shape
    const double second = Real(tag + 92), third = Real(tag + 108), first = Real(tag + 4);
    double radius = second > third ? second : third;
    if (first > radius)
        radius = first;
    if (const uint32_t shape = Load32(damage + 140); shape != 0)
        radius = Real(shape + 2988);
    const uint32_t types = (Load32(tag + 12) & kOnlyPlayers) != 0 ? kUnitTypes : 0;
    const uint32_t place = damage + 36;
    ctx.f1.f64 = radius;
    int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, types, damage + 32, place, 0u, found, kMostObjects));
    Store32(damage + 4, Load32(damage + 4) | kIsArea);
    for (uint32_t i = 0; i < 3; ++i)
    {
        Store32(worst + i * 8, kNone);
        Store32(worst + i * 8 + 4, 0);
    }

    // Is an object's sphere {+32 its middle, +44 its radius} within some distance of the place? (Yes if it isn't a number)
    const auto IsWithin = [&](uint32_t data, double distance) {
        const double x = Single(Real(data + 32) - Real(place)), z = Single(Real(data + 40) - Real(place + 8));
        const double y = Single(Real(data + 36) - Real(place + 4)), reach = Single(Real(data + 44) + distance);
        return !(Single(y * y + Single(x * x + Single(z * z))) > Single(reach * reach));
    };
    // Players can feel it from further away. So look for all of them that weren't found
    if (Real(tag + 104) > radius)
    {
        const int32_t before = count;
        BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
        while (const uint32_t player = Call(ctx, base, data_iterator_next, walk))
        {
            const uint32_t unit = Load32(player + 40);
            if (unit == kNone)
                continue;
            const uint32_t outermost = Outermost(ctx, unit), data = Data(ctx, outermost);
            if (count >= int32_t(kMostObjects) || IsWithin(data, radius) || !IsWithin(data, Real(tag + 104)))
                continue;
            bool isListed = false;
            for (int32_t i = before; i < count && !isListed; ++i)
                isListed = Load32(found + uint32_t(i) * 4) == outermost;
            if (!isListed)
                Store32(found + uint32_t(count++) * 4, outermost);
        }
    }

    // Sort them by distance {distance, +4 handle, +8 1: a simple thing}
    int32_t others = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(found + uint32_t(i) * 4), entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
        const uint32_t to = sorted + uint32_t(i) * kEntrySize;
        const double x = Single(Real(place) - Real(data + 32)), z = Single(Real(place + 8) - Real(data + 40));
        const double y = Single(Real(place + 4) - Real(data + 36));
        Store32(to + 4, object);
        StoreFloat(to, Single(y * y + Single(x * x + Single(z * z))));
        const uint32_t type = ShiftBit(Load8(entry + 3));
        uint32_t isSimple = (Load32(data + 276) >> 2 | type >> 2 | uint32_t(Load8(data + 282)) >> 1) & 1;
        if ((type & 8) != 0)  // equipment that has done its work
        {
            Call(ctx, base, object_get_timer_fraction_remaining, object);
            isSimple |= ctx.f1.f64 == zero ? 1 : 0;
        }
        Store8(to + 8, isSimple);
        if (isSimple == 0)
            ++others;
    }
    const int32_t room = kMostSimple - others, most = room <= kLeastSimple ? kLeastSimple : room >= kMostSimple ? kMostSimple : room;
    Call(ctx, base, crt_sort, sorted, uint32_t(count), kEntrySize, kNearer);

    // Each object gets its own copy, as the numbers in it are changed
    const auto Damage = [&](uint32_t copy, uint32_t object) {
        Call(ctx, base, memory_copy, copy, damage, kDamageSize);
        Call(ctx, base, damage_object_in_area, copy, object, direct, 0u, worst);
    };
    // Is this somebody's unit?
    const auto IsPlayer = [&](uint32_t object) {
        const uint32_t objects = TlsSlot(ctx, h3::native::game::tls::kObjects), index = object & 0xFFFF;
        if (object == kNone || int32_t(index) >= int32_t(Load32(objects + 56)))
            return false;
        const uint32_t entry = Load32(objects + 68) + Load32(objects + 36) * index;
        const int32_t salt = Short(entry);
        if (salt == 0 || salt != int32_t(object) >> 16 || !IsUnit(Load8(entry + 3)))
            return false;
        const uint32_t data = Load32(entry + 12);
        return data != 0 && Load32(data + 380) != kNone;
    };
    int32_t simple = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(sorted + uint32_t(i) * kEntrySize + 4);
        const bool isSimple = Load8(sorted + uint32_t(i) * kEntrySize + 8) != 0;
        if ((Load32(tag + 12) & kOnlyPlayers) != 0 && !IsPlayer(object))
            continue;
        if (object == spared || (isSimple && simple >= most))
            continue;
        Damage(copyForObject, object);
        if (isSimple)
            ++simple;
        // And what hangs on it, if it is near enough itself: things with a body of their own, and who sits in it
        for (uint32_t child = Load32(Data(ctx, object) + 12); child != kNone;)
        {
            const uint32_t data = Data(ctx, child), next = Load32(data + 8);
            if (Bit(Load32(data + 172), kHasBody) && IsWithin(data, radius))
                Damage(copyForChild, child);
            if (IsUnit(uint32_t(Byte(data + 154))) && Bit(Load32(TagData(Load32(data)) + 248), kHurtsRiders))
            {
                const uint32_t now = Data(ctx, child);
                const double y = Single(Real(now + 36) - Real(place + 4)), z = Single(Real(now + 40) - Real(place + 8));
                const double x = Single(Real(now + 32) - Real(place)), reach = Single(Real(now + 44) + radius);
                if (!(Single(x * x + Single(z * z + Single(y * y))) > Single(reach * reach)))
                    Damage(found, child);  // (the list of handles isn't needed any more, and the original uses its place again)
            }
            child = next;
        }
    }
    // Move small things that have no damage, such as grass and leaves
    if (!IsGuest(ctx) && Load8(TlsSlot(ctx, tls::kBreakableSurfaces)) != 0)
        if (const uint32_t now = TagData(Load32(damage)); Real(now + 32) != zero || Real(now + 36) != zero)
        {
            ctx.f1.f64 = Real(now + 4);
            Call(ctx, base, breakable_things_break_near, damage + 32, damage + 48);
        }
    for (const uint32_t which : {16u, 8u})
        if (Load32(worst + which) != kNone)
            return Load32(worst + which);
    return Load32(worst);
})

// Works out how strong a piece of damage is for one object, depending on how far away it is and how it is turned, and applies it. Then the
// same for what hangs on it.
//   In:  r3 the damage {its tag, +4 bits, .., +24 who did it, +28 a number for it, .., +48 where it comes from, +60 the direction to the
//        object, twice, +84, +88 and +92 how strong, +96 the distance, +100 how strong, +104 1: very near, +105 1: near enough to push,
//        +108 a direction in which it works only, .., +120 the object that it is about, .., +140 a shape or 0}; r4 the object; r5 the
//        object that was hit directly; r6 1: it hangs on another one, go on with its neighbors; r7 what was damaged most {any object, +4
//        how much, +8 the same for units, +16 for players' units}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82337F80, damage_object_in_area, {
    constexpr uint32_t kFlat = 0x82022B14, kLying = 0x82022838, kNoFade = 1, kIsOut = 0x2000, kIsShielded = 0x40;  // 0.75; 0.05
    constexpr uint32_t kOnlyFeels = 0x10000, kHitsChildren = 8, kResponses = 0x82029720;
    const uint32_t damage = ctx.r3.u32, direct = ctx.r5.u32, worst = ctx.r7.u32;
    uint32_t object = ctx.r4.u32, goesOn = ctx.r6.u32, result = damage;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const double zero = Real(kZero), one = Real(kOne), eps = Real(kAlmostNothing);
    const uint32_t direction = damage + 60, from = damage + 48;

    // Somebody who is controlled by a player?
    const auto HasPlayer = [&] {
        const uint32_t unit = result = Call(ctx, base, object_try_and_get_and_verify_type, object, kUnitTypes);
        return unit != 0 && Load32(unit + 380) != kNone;
    };
    const auto DamageOne = [&] {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
        const uint32_t isHurtAt = frame.Address(16), shapePart = frame.Address(20), nearest = frame.Address(32), walk = frame.Address(48);
        const uint32_t center = frame.Address(80), origin = frame.Address(112), box = frame.Address(128);
        Store8(isHurtAt, Call(ctx, base, object_takes_damage, object, damage));
        const uint32_t isShielded = result = Call(ctx, base, object_definition_flag_roll, object, damage, isHurtAt);
        // This kind of damage does nothing to it
        if (Load8(isHurtAt) == 0)
            return;
        const uint32_t damageInfo = result = Call(ctx, base, object_get_damage_info, object);
        const uint32_t tag = TagData(Load32(damage)), bits = Load32(data + 172);
        double strength = one;
        bool isOut = false, countsDistance = false;
        StoreFloat(shapePart, one);
        const double radius = Real(data + 44), middle[3] = {Real(data + 32), Real(data + 36), Real(data + 40)};
        result = Call(ctx, base, object_get_center_of_mass, object, center);

        // How high it is, for things that stand on the ground: then the explosion comes a bit from below and throws them up
        double height = radius;
        uint32_t isOnGround = bits >> 9 & 1;
        if (const uint32_t body = Load32(data + 160); body != kNone)
        {
            result = Call(ctx, base, group_get_bounds, Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144, box);
            if (True(result))
                height = Single(Single(Real(box + 20) - Real(box + 16)) * Real(kHalf));
            Store16(walk + 8, 0);
            Store32(walk + 4, object);
            Store8(walk, 0);
            Store16(walk + 10, kNone);
            Call(ctx, base, object_contact_iterator_next, walk);
            result = Call(ctx, base, object_contact_iterator_is_valid, walk);
            isOnGround |= result & 0xFF;
        }
        if (Load8(entry + 3) == kVehicleType)
            isOnGround |= Load8(data + 1102) != 0 ? 1 : 0;
        const bool isLying = ((bits >> 4 & 1) | (isOnGround & 0xFF)) != 0;
        const double target = Single(Real(center + 8) + Single(height * Real(isLying ? kFlat : kLying)));
        if (direct != object)
        {
            StoreFloat(direction, Single(Real(center) - Real(from)));
            StoreFloat(direction + 4, Single(Real(center + 4) - Real(from + 4)));
            StoreFloat(direction + 8, Single(target - Real(from + 8)));
            result = Call(ctx, base, vector3d_normalize_with_fallback, direction, kUp);
        }
        const uint32_t shape = Load32(damage + 140);
        Copy(damage + 72, direction, 12);
        if (shape != 0)
        {
            result = Call(ctx, base, object_get_origin, object, origin);
            result = Call(ctx, base, positions_weight_at_point, shape, origin, from, shapePart);
            isOut = !True(result);
            strength = isOut ? zero : Real(shapePart);
        }

        // How far away it is: from the nearest point of its body if it has one, else from the sphere around it
        const auto GetNearest = [&](uint32_t body) {
            if (body == kNone)
                return false;
            result = Call(ctx, base, group_find_nearest_place, body, from, nearest, box);
            return True(result);
        };
        const auto Length = [](double x, double y, double z) {
            return Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        };
        double distance;
        if (GetNearest(Load32(data + 160)))
        {
            distance = Length(Single(Real(nearest) - Real(from)), Single(Real(nearest + 4) - Real(from + 4)),
                              Single(Real(nearest + 8) - Real(from + 8)));
            Copy(from, nearest, 12);
        }
        else
            distance = Single(Length(Single(middle[0] - Real(from)), Single(middle[1] - Real(from + 4)),
                                     Single(middle[2] - Real(from + 8))) -
                              radius);
        StoreFloat(damage + 96, distance > zero ? distance : zero);

        if (Load32(damage + 140) == 0)
        {
            // Some damage only works in one direction, as a cone {tag: +40 up to here with all of it, +44 up to here at all}
            const auto IsCone = [&] {
                if (Real(tag + 44) == zero)
                    return false;
                const double x = Real(damage + 108), y = Real(damage + 112), z = Real(damage + 116);
                return !(std::fabs(Single(one - Single(z * z + Single(x * x + Single(y * y))))) > eps);
            };
            countsDistance = true;
            if (IsCone())
            {
                const double x = Real(damage + 108), y = Real(damage + 112), z = Real(damage + 116);
                ctx.f1.f64 = Single(x * Real(direction) + Single(z * Real(direction + 8) + Single(y * Real(direction + 4))));
                result = Call(ctx, base, arc_cosine_clamped);
                const double angle = ctx.f1.f64, inner = Real(tag + 40), outer = Real(tag + 44);
                if (angle < Single(inner + eps))
                    ;  // right in the middle
                else if (!(angle < outer))
                {
                    countsDistance = false;
                    isOut = true;
                    strength = zero;
                }
                else
                {
                    const double part = Single(one - Single(Single(angle - inner) / Single(outer - inner)));
                    StoreFloat(damage + 92, Clamp(part, zero, one));
                }
            }
        }
        if (countsDistance)
        {
            // {tag: +0 up to here with all of its strength, +4 from here on with none}
            const double nearest = Real(tag), range = Single(Real(tag + 4) - nearest);
            double part = one;
            if (object == Load32(damage + 120))
                StoreFloat(damage + 96, zero);
            if (range > zero)
            {
                part = Single(one - Single(Single(Real(damage + 96) - Real(tag)) / range));
                if (part < zero)
                    isOut = true;
                part = Clamp(part, zero, one);
            }
            strength = Single(part * strength);
            if (Real(damage + 96) < Real(tag + 112))
                Store8(damage + 104, 1);
        }
        // What came out: how strong it is, and how much of it is felt
        StoreFloat(damage + 100, strength);
        StoreFloat(damage + 88, strength);
        // Too far away or outside of the cone
        if (isOut)
        {
            const uint32_t now = Load32(damage + 4);
            StoreFloat(damage + 92, zero);
            Store32(damage + 4, now | kIsOut);
        }
        if ((Load32(tag + 12) & kNoFade) == 0)
            StoreFloat(damage + 84, strength);

        // Players feel it from further away (their picture shakes): this counts for them and for what they sit in
        if (Real(tag + 104) > zero)
        {
            bool feels = HasPlayer();
            if (!feels)
            {
                result = Call(ctx, base, vehicle_find_passengers, object, 1u, 1u, kNone, 0u, 0u);
                feels = True(result);
            }
            if (feels)
                StoreFloat(damage + 88, Single(one - Clamp(Single(Real(damage + 96) / Real(tag + 104)), zero, one)));
            else
                StoreFloat(damage + 88, zero);
        }
        const bool isNear = Real(damage + 96) < Real(tag + 108);
        const double now = Real(damage + 100);
        Store8(damage + 105, isNear ? 1 : 0);
        if (!(now > zero) && !isNear && !(Real(damage + 88) > zero))
            return;
        // Is there a wall in between?
        result = 0;
        if (!True(goesOn))
            result = Call(ctx, base, damage_is_covered, object, center, damage);
        if (True(result))
            return;

        uint32_t onlyResponds = 0;
        const uint32_t owner = result = Load32(damage + 24);
        if (owner != kNone)
        {
            result = Call(ctx, base, object_try_and_get_and_verify_type, owner, kNone);
            if (result != 0)
                onlyResponds = Load8(Data(ctx, owner) + 214) >> 1 & 1;
        }
        // Note what was damaged most
        const double hurt = Real(damage + 100);
        const auto Note = [&](uint32_t place) {
            if (!(hurt > Real(place + 4)))
                return;
            StoreFloat(place + 4, hurt);
            Store32(place, object);
        };
        if (hurt > zero)
        {
            Note(worst);
            if (IsUnit(Load8(ObjectEntry(ctx, object) + 3)))
            {
                Note(worst + 8);
                if (HasPlayer())
                    Note(worst + 16);
            }
        }
        if (IsGuest(ctx) || onlyResponds != 0)
        {
            // The host does the real damage. Here only the picture shakes
            if (!IsUnit(uint32_t(Byte(data + 154))) || Load32(damage) == kNone)
                return;
            Store8(frame.Address(7), 0);  // the ninth value, which has no register
            ctx.f1.f64 = one;
            ctx.f2.f64 = one;
            result = Call(ctx, base, damage_response_start_for_users, object, kNone, Load32(damage), kResponses, direction, 0u, 0u, 0u);
            return;
        }
        // The real damage
        if ((Load32(tag + 12) & kOnlyFeels) == 0)
        {
            result = Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);
            if (const uint32_t number = Load32(damage + 28); number != 0)
                Store32(data + 188, number);
        }
        if (True(isShielded))
            Store32(damage + 4, Load32(damage + 4) | kIsShielded);
        // Some objects pass it on to what hangs on them
        if (damageInfo != 0 && (Load32(damageInfo) & kHitsChildren) != 0)
            if (const uint32_t child = Load32(data + 12); child != kNone)
                result = Call(ctx, base, damage_object_in_area, damage, child, direct, 1u, worst);
    };
    // The object, and if wished all its neighbors that hang on the same one
    for (;;)
    {
        const uint32_t data = Data(ctx, object);
        DamageOne();
        if (!True(goesOn) || Load32(data + 8) == kNone)
            return result;
        object = Load32(data + 8);
        goesOn = 1;
    }
})

// Takes damage off an object's health. Parts of it can be protected or break first; when nothing is left, it dies or is destroyed.
//   In:  r3 the object's handle; r4 the material that was hit {.., +2 which kind of health, +4 bits, .., +72 a name}; r5 the damage; r6 how
//        it goes {+0 the part that was hit, +4 the object's health data, .., +28 how much damage is left, .., +36 and +40 how much was
//        done, +48 bits, +52 1: a friend was hit, .., +56 1: no blood}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82339050, object_damage_health, {
    constexpr uint32_t kParts = 196, kPartSize = 68;            // in the health data: how many parts, +4 where they are
    constexpr uint32_t kIsHead = 0x80, kKillsAtOnce = 2, kTakesAll = 1, kCannotDie = 0x80;
    constexpr uint32_t kNeverKills = 0x8000, kOnlyKnocksOut = 0x100, kBleeds = 1;
    constexpr uint32_t kHeadshot = 0xC0, kWasKilled = 1, kIsBloody = 0x40, kIsOut = 0x4000, kTen = 0x82022850;
    const uint32_t object = ctx.r3.u32, material = ctx.r4.u32, damage = ctx.r5.u32, state = ctx.r6.u32, health = Load32(state + 4);
    const uint32_t data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const double zero = Real(kZero);
    uint32_t result = Call(ctx, base, object_get_damage_factor, object, material, damage, state);
    double left = ctx.f1.f64, done = zero;
    const auto Part = [&](int32_t index) -> uint32_t {
        return index >= 0 && index < int32_t(Load32(health + kParts)) ? Load32(health + kParts + 4) + uint32_t(index) * kPartSize : 0;
    };
    if (left > zero)
    {
        // Health goes from 0 to 1. How much is one point of damage?
        result = Call(ctx, base, object_body_vitality_get, object, Short(material + 2) == 1 ? 1u : 0u);
        const double most = ctx.f1.f64, perPoint = most > zero ? Single(Real(kOne) / most) : zero;

        // A shot in the head
        const uint32_t hit = Load32(state);
        bool isHead = false;
        if (health != 0 && hit != 0)
            if (const int32_t index = Short(hit + 6); index >= 0 && index < int32_t(Load32(health + kParts)))
                isHead = (Load32(Part(index) + 4) & kIsHead) != 0;
        if (isHead && (Load32(material + 4) & kKillsAtOnce) != 0)
        {
            // Players survive it in the campaign, and also in multiplayer if the rules say so
            bool survives = false;
            if (const uint32_t player = Load32(data + 380); Load8(data + 154) == 0 && player != kNone)
            {
                if (GameKind(ctx) == 1)
                    survives = true;
                else if (GameKind(ctx) == 2)
                    survives = Load8(TlsElement(ctx, kPlayers, player, kPlayerSize) + 723) == 1;
            }
            if (!survives)
            {
                Store8(damage + 136, (Load8(damage + 136) & 0xFC) | 1);
                StoreFloat(data + 248, zero);
                Store32(state + 52, 1);
                Store32(state + 48, Load32(state + 48) | kHeadshot);
            }
        }

        // The part that was hit (or if there is none, the usual one) has its own health
        const uint32_t now = Load32(state);
        done = Single(perPoint * left);
        const int32_t usual = Short(health + 8);
        const int32_t index = now != 0 ? Short(now + 6) : usual;
        const uint32_t name = Load32(material + 72), kind = Load8(damage + 136);
        double taken = perPoint;
        if (const uint32_t part = Part(index); part != 0)
        {
            if (const double partHealth = Real(part + 8); partHealth > zero)
            {
                ctx.f1.f64 = Single(done / partHealth);
                result = Call(ctx, base, object_damage_part, health, object, damage + 8, kind, uint32_t(index), 0u, name, state);
            }
            if ((Load32(part + 4) & kTakesAll) != 0)
                left = zero;  // the rest of the object doesn't feel it
        }
        taken = Single(left * perPoint);
        StoreFloat(state + 36, done);
        const double rest = Single(Real(data + 248) - taken);
        StoreFloat(data + 248, rest);
        // Some objects always keep a little
        if ((Load32(health) & kCannotDie) != 0 || (Load16(data + 276) & 1) != 0)
            if (rest < Real(kAlmostNothing))
                StoreFloat(data + 248, Real(kAlmostNothing));
        result = Call(ctx, base, object_changed, object, 64u);
        StoreFloat(state + 40, taken);
    }

    if ((Load32(damage + 4) & kNeverKills) == 0)
    {
        const double rest = Real(Data(ctx, object) + 248);
        result = Call(ctx, base, object_body_vitality_get, object, 0u);
        if (!(Single(ctx.f1.f64 * rest) > zero))
        {
            // Nothing is left. If somebody sits in it, some damage only makes it useless
            bool isOnlyOut = false;
            if ((Load32(damage + 4) & kOnlyKnocksOut) == 0)
                isOnlyOut = True(Call(ctx, base, vehicle_find_passengers, object, 0u, 0u, kNone, 0u, 0u));
            if (isOnlyOut)
            {
                result = ctx.r3.u32;
                Store32(data + 276, Load32(data + 276) | kIsOut);
            }
            else
                result = Call(ctx, base, object_destroy_or_kill, object, damage, damage + 8, state, 1u, uint32_t(Load8(damage + 136)));
        }
    }

    // Strong damage: how long it takes until its health comes back
    const uint32_t info = Load32(state + 4);
    if (Real(info + 44) < left)
    {
        double seconds = Real(info + 48);
        if (const uint32_t actor = Load32(data + 364); IsUnit(uint32_t(Byte(data + 154))) && actor != kNone)
        {
            result = Call(ctx, base, character_get_vitality_properties, Load32(Actor(ctx, actor) + 92));
            if (result != 0)
                seconds = Real(result + 64);
        }
        Store16(data + 274, uint32_t(ToTicks(ctx, seconds)));
    }

    // Blood
    if ((Load32(damage + 4) & kBleeds) != 0 && Load8(data + 154) == 0 && Load8(state + 56) == 0)
        if (const uint32_t blood = Load32(TagData(Load32(data)) + 904); blood != kNone)
        {
            const uint32_t bits = Load32(state + 48);
            const bool isStrong = !Bit(Load32(data + 276), 2) && left > Real(kTen);
            if (isStrong || (bits & kWasKilled) != 0 || (bits & kIsBloody) != 0)
            {
                const uint32_t effect = frame.Address(16);
                Store32(effect, blood);
                Store32(frame.Address(4), 1);  // the tenth value, which has no register
                ctx.f1.f64 = zero;
                ctx.f2.f64 = zero;
                result = Call(ctx, base, effect_start_at_object, blood, damage + 8, 0u, object);
            }
        }
    StoreFloat(state + 28, Single(Real(state + 28) - left));
    return result;
})

// Damages one part of an object. When enough damage has come together, the part goes to its next state: it gets dents, falls off, burns...
//   In:  r3 the object's health data {.., +200 its parts, 68 bytes each {.., +4 bits, +12 how many states, +16 the states, .., +48 how long
//        until the damage is forgotten}}; r4 the object's handle; r5 who did it; r6 (byte) which kind of damage; r7 which part; r9 the name of
//        what was hit; r10 how it goes {.., +48 bits}; f1 how much of its health the part loses, from 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233B630, object_damage_part, {
    constexpr uint32_t kPartSize = 68, kStateSize = 136;
    constexpr uint32_t kStaysIfUsed = 4;                                       // a bit of a part: not while somebody sits in the object
    constexpr uint32_t kOnlyWeak = 0x200000, kNotByFriend = 0x01000000, kNotByEnemy = 0x00800000, kIsFriend = 0x200;
    constexpr uint32_t kMayRepeat = 1, kGoesOnAnyway = 0x10000, kIsLoud = 20;  // bits of a state
    constexpr uint32_t kFull = 255, kLeastStep = 0x82039294, kMostInByte = 0x82000A2C;
    const uint32_t health = ctx.r3.u32, object = ctx.r4.u32, who = ctx.r5.u32, kind = ctx.r6.u32 & 0xFF, name = ctx.r9.u32, state = ctx.r10.u32;
    const int32_t index = int32_t(ctx.r7.u32);
    const double loss = ctx.f1.f64;
    const uint32_t part = Load32(health + 200) + uint32_t(index) * kPartSize, data = Data(ctx, object);
    if (index < 0 || index >= int32_t(uint32_t(Short(data + 326)) >> 3))
        return health;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t result = health;
    // How the part is now {+0 which states it has had (bits), +2 the damage since the last one, from 0 to 255, +3 the kind of damage, +4
    // which state comes next (4 bits) and in how many ticks (12 bits), +6 when the damage is forgotten}
    const uint32_t now = ListIn(data, 328) + uint32_t(index) * 8;
    const auto State = [&](uint32_t k) { return Load32(part + 16) + k * kStateSize; };
    const auto IsUsed = [&] {
        result = Call(ctx, base, vehicle_find_passengers, object, 0u, 0u, kNone, 0u, 0u);
        return True(result);
    };

    // Each state begins at a certain health (+12). How much has to be lost until the next one?
    double last = one, next = zero;
    bool isLast = true;
    for (int32_t k = 0; k < int32_t(Load32(part + 12)); ++k)
    {
        if ((ShiftBit(uint32_t(k)) & Load16(now)) != 0)
        {
            last = Real(State(uint32_t(k)) + 12);
            continue;
        }
        next = Real(State(uint32_t(k)) + 12);
        isLast = next == zero;
        break;
    }
    double step = Single(last - next);
    if (!(step > Real(kLeastStep)))
        step = Real(kLeastStep);
    if (const double lost = Single(loss / step); lost > zero)
    {
        const double sum = Single(lost * Real(kMostInByte) + Single(double(Load8(now + 2))));
        const int32_t amount = int32_t(ToWhole(sum));
        Store8(now + 2, amount <= 0 ? 0 : amount < int32_t(kFull) ? uint32_t(amount) : kFull);
        Store16(now + 6, uint32_t(ToTicks(ctx, Real(part + 48))));
    }
    if (Load8(now + 2) == kFull && (Load32(part + 4) & kStaysIfUsed) != 0 && IsUsed())
        Store8(now + 2, kFull - 1);
    if (Load8(now + 2) != kFull)
        return result;

    // Go to the next state. Several can begin at the same health: then try each of them
    Store8(now + 2, 0);
    uint32_t begins = 0;  // those that begin at once
    double level = zero;
    bool hasLevel = false;
    for (int32_t k = 0; k < int32_t(Load32(part + 12)); ++k)
    {
        const uint32_t mask = ShiftBit(uint32_t(k));
        if ((Load16(now) & mask) != 0)
            continue;
        const uint32_t to = State(uint32_t(k));
        if (!hasLevel)
        {
            level = Real(to + 12);
            hasLevel = true;
        }
        else if (Real(to + 12) != level)
            break;

        // May it begin? If not, it is either only not now (it can be tried again later) or skipped for good
        bool begin = true, skip = false;
        if (isLast && (Load32(part + 4) & kStaysIfUsed) != 0 && IsUsed())
            begin = false;
        const auto Skip = [&] {
            begin = false;
            skip = true;
        };
        result = Call(ctx, base, variant_allows_object, health, object, who, uint32_t(index), uint32_t(k));
        if (!True(result))
            Skip();
        const uint32_t bits = Load32(to + 8);
        if ((loss > Real(to + 132)) == ((bits & kOnlyWeak) != 0))
            Skip();
        if ((bits & ((Load32(state + 48) & kIsFriend) != 0 ? kNotByFriend : kNotByEnemy)) != 0)
            Skip();
        // Only if a certain thing was hit (1), or not that one (2), or that one or nothing (3)
        const int32_t rule = Short(to + 82);
        const bool isSame = rule >= 1 && rule <= 3 && name == Load32(to + 84);
        if ((rule == 1 && !isSame) || (rule == 2 && isSame) || (rule == 3 && !isSame && name != 0))
            Skip();
        // By chance
        if (Real(to + 124) != zero && NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < Real(to + 124))
            Skip();

        if (begin)
        {
            const double delay = Real(to + 96);
            if (delay > zero)
            {
                // Later. If another one is waiting already, that one begins now
                const uint32_t waits = Load16(now + 4), other = waits >> 12;
                if ((waits & 0xFFF) != 0 && other != uint32_t(k) && (ShiftBit(other) & Load16(now)) == 0)
                    Call(ctx, base, damage_part_answer, health, object, who, uint32_t(Load8(now + 3)), uint32_t(index), other, state);
                const uint32_t left = Load16(now + 4) & 0xFFF;
                Store8(now + 3, kind);
                Store16(now + 4, uint32_t(k) << 12 | left);
                result = Call(ctx, base, object_wake, object);
                const uint32_t entry = Load16(now + 4);
                if ((entry & 0xFFF) != 0)
                    continue;
                Store16(now + 4, (uint32_t(ToTicks(ctx, Real(to + 96))) & 0xFFF) | (entry & 0xF000));
                if (const uint32_t warning = Load32(to + 112); warning != kNone)
                {
                    // What is seen and heard until then
                    Call(ctx, base, object_begin_effect, warning, object, who, Load32(to + 116), Load32(to + 8) >> kIsLoud & 1, 0u);
                    result = Call(ctx, base, object_tell_damage_answer, object, uint32_t(index), uint32_t(k), 1u);
                }
                else
                    result = kNone;
            }
            else
            {
                Store16(now, Load16(now) | mask);
                begins |= mask;
            }
        }
        else if (skip)
        {
            Store16(now, Load16(now) | mask);
            const uint32_t waits = Load16(now + 4);
            if ((waits & 0xFFF) != 0 && waits >> 12 == uint32_t(k) && (Load32(to + 8) & (kMayRepeat | kGoesOnAnyway)) == 0)
                Store16(now + 4, 0);
        }
    }
    for (int32_t k = 0; k < int32_t(Load32(part + 12)); ++k)
        if ((ShiftBit(uint32_t(k)) & begins) != 0)
            result = Call(ctx, base, damage_part_answer, health, object, who, kind, uint32_t(index), uint32_t(k), state);
    return result;
})

// Where an object that flies after a target (a drone, a ship) should aim: at the target, a bit in front of it if that moves, and never
// exactly at it, so that it looks alive.
//   In:  r3 the object's handle {.., +120 its speed, .., +380 its target}; r4 where to put the place. Tag: +248 bits (7 aim exactly, 9 fly
//        in a spiral), +612 how much it aims in front, +616 how far away from the target it may aim
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233ED38, object_get_wavering_target, {
    constexpr uint32_t kAimsExactly = 7, kSpirals = 9;
    constexpr uint32_t kTwo = 0x820242D8, kTen = 0x82022850, kEighth = 0x82029C6C, kSpiralWidth = 0x82022838;  // the last: 0.05
    constexpr uint32_t kSpiralSpeed = 0x820009F0, kWaverSpeed = 0x820008D8;                                    // 6.5; 1/3
    constexpr uint32_t kPi = 0x82024F00, kHalfPi = 0x82000A90, kTwoPi = 0x820249C8, kWaver = 10;
    const uint32_t object = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, object), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t way = frame.Address(0), place = frame.Address(16), other = frame.Address(32);
    const double zero = Real(kZero), two = Real(kTwo);
    Call(ctx, base, target_point_get, data + 380, place);
    double target[3];
    // Where the target is, and which way that is from here
    for (uint32_t i = 0; i < 3; ++i)
    {
        target[i] = Real(place + i * 4);
        StoreFloat(way + i * 4, Single(target[i] - Real(data + 32 + i * 4)));
    }
    uint32_t result = Call(ctx, base, vector3d_normalize, way);
    const double distance = ctx.f1.f64;

    // Aim where the target will be when we get there, but at most two seconds ahead
    if (Real(tag + 612) > zero)
    {
        const double x = Real(data + 120), y = Real(data + 124), z = Real(data + 128);
        const double speed = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
        if (speed > Real(kAlmostNothing))
        {
            Call(ctx, base, object_get_velocities, Load32(data + 380), other, 0u);
            result = Call(ctx, base, vector3d_normalize, other);
            const double seconds = Clamp(Single(distance / speed), zero, two);
            const double ahead = Clamp(Single(Single(Real(tag + 612) * ctx.f1.f64) * seconds), zero, two);
            for (uint32_t i = 0; i < 3; ++i)
            {
                target[i] = Single(Real(other + i * 4) * ahead + target[i]);
                StoreFloat(place + i * 4, target[i]);
            }
        }
    }
    const uint32_t bits = Load32(tag + 248);
    if (Bit(bits, kSpirals) && distance > Real(kAlmostNothing))
    {
        // Around the line to the target, closer and closer. First a direction to the side of that line
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        StoreFloat(place + 8, Single(y * zero - Single(x * zero)));
        StoreFloat(place, Single(Single(z * zero) - y));
        StoreFloat(place + 4, Single(x - Single(z * zero)));
        Call(ctx, base, vector3d_normalize, place);
        Call(ctx, base, game_time_get_seconds);
        const double angle = Single(ctx.f1.f64 * Real(kSpiralSpeed)), radius = Clamp(Single(distance * Real(kSpiralWidth)), zero, two);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
        result = Call(ctx, base, vector3d_rotate_about_axis, place, way);
        double side[3];
        for (uint32_t i = 0; i < 3; ++i)
            side[i] = Single(Real(place + i * 4) * radius);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(out + i * 4, Single(side[i] + target[i]));
        return result;
    }
    // Some never miss
    if (Bit(bits, kAimsExactly))
    {
        Copy(out, place, 12);
        return result;
    }

    // Somewhere around the target. The nearer it gets, the better it aims: from 2 units on exactly
    const double x = Single(Real(data + 32) - target[0]), y = Single(Real(data + 36) - target[1]), z = Single(Real(data + 40) - target[2]);
    const double away = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y))))), most = Real(tag + 616);
    double radius = most;
    if (!(away > Real(kTen)))
    {
        radius = zero;
        if (away > two)
        {
            const double part = Single(Single(Single(away - two) * most) * Real(kEighth));
            radius = (part > zero ? part : zero) < most ? Clamp(part, zero, part) : most;
        }
    }
    // Two angles that change slowly with time, for each object differently
    const uint32_t time = TlsSlot(ctx, kGameTime), salt = uint32_t(int32_t(object) >> 16), angles = way;
    const uint32_t ticks = Load32(time + 12);
    const double tick = Real(time + 8);
    const auto Waver = [&](uint32_t mix) {
        ctx.f1.f64 = Single(Single(Single(double((salt * mix + ticks) & 0xFFFF)) * tick) * Real(kWaverSpeed));
        Call(ctx, base, periodic_function_evaluate, kWaver);
        return ctx.f1.f64;
    };
    StoreFloat(angles + 4, Single(-(Waver(3) * Real(kHalfPi) - Real(kPi))));
    StoreFloat(angles, Single(Waver(7) * Real(kTwoPi)));
    result = Call(ctx, base, vector3d_from_angles, other, angles);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(out + i * 4, Single(Real(other + i * 4) * radius + target[i]));
    return result;
})
