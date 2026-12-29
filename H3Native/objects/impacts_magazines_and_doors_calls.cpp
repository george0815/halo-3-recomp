// What projectiles do where they hit, how a biped rides, weapons that load, change their state and hide, automatic doors, and how vehicles
// begin.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82113F00, body_get_speed_at_point);
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(821538E0, first_person_animation_get_ticks);
H3_GAME_FUNCTION(821ECF88, matrix3x3_transform_vector_transposed);
H3_GAME_FUNCTION(822342D8, effect_start_at_place);
H3_GAME_FUNCTION(82250D40, vehicle_find_body_of_node);
H3_GAME_FUNCTION(82251458, group_push_body);
H3_GAME_FUNCTION(8225C140, collision_depth_get);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(823259F0, unit_play_weapon_action);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(82337350, object_hit_from_outside);
H3_GAME_FUNCTION(82345060, object_get_stored_vector_in_world);
H3_GAME_FUNCTION(82346538, object_hit_touched_surface);
H3_GAME_FUNCTION(82347D88, biped_get_melee_pill);
H3_GAME_FUNCTION(8234B940, weapon_add_age);
H3_GAME_FUNCTION(8234CBD0, weapon_fill_magazine);
H3_GAME_FUNCTION(8234CD38, weapon_stop_reloading);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234EA98, weapon_reset);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(82350678, weapon_set_magazine_state);
H3_GAME_FUNCTION(823508A0, unit_sound_stop);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(823523F8, unit_speech_can_start);
H3_GAME_FUNCTION(82352658, unit_play_described_animation);
H3_GAME_FUNCTION(823535B8, vehicle_physics_state_begin);
H3_GAME_FUNCTION(82366590, object_scale_rate_by_tick);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(82473BA0, first_person_action_get_animation);
H3_GAME_FUNCTION(8251E658, ai_dialogue_get_involuntary_vocalization);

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

    constexpr uint32_t kIsCampaign = 1;                  // a kind of game, at +16
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;  // the directions (1, 0, 0) and (0, 0, 1)
    constexpr uint32_t kGravityDirection = 0x8203AB18;   // (0, 0, -1)
    constexpr uint32_t kIsUnit = 4099;                   // the types biped, vehicle and one more, one bit each
    constexpr uint32_t kVehicle = 1;
    constexpr uint32_t kNamedPlaceBytes = 28;            // {a point, +12 a direction, +24 the name of the place}

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsOneOf(int32_t type, uint32_t types) { return (ShiftBit(uint32_t(type)) & types) != 0; }
    uint32_t PhysicsBody(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, 144); }
    bool IsClient(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }
    // How many ticks these seconds are, rounded
    uint32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return uint32_t(ppc::Fctiwz(Single(ticksPerSecond * seconds + Real(kHalf))));
    }
    // The object on which all the others hang that an object hangs on
    uint32_t Topmost(const PPCContext& ctx, uint32_t object)
    {
        while (Load32(Data(ctx, object) + 16) != kNone)
            object = Load32(Data(ctx, object) + 16);
        return object;
    }
    // A weapon's magazines: 24 bytes each in the object, 128 in the tag
    uint32_t Magazine(uint32_t data, int32_t which) { return data + uint32_t(which) * 24; }
}

// Copies the description of where something was hit, part by part. Two bytes that don't mean anything are left out.
//   In:  r3 to: where to put it
//        r4 from: the description
//   Out: r3 = the same as r3
// (name unconfirmed)
H3_REPLACE_INT(82342D80, hit_description_copy, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The parts are copied as what they are: words (4 bytes), halves (2) and bytes
    const auto Words = [&](uint32_t first, uint32_t end) {
        for (uint32_t i = first; i < end; i += 4)
            Store32(to + i, Load32(from + i));
    };
    const auto Halves = [&](uint32_t first, uint32_t end) {
        for (uint32_t i = first; i < end; i += 2)
            Store16(to + i, Load16(from + i));
    };
    // In the order in which the parts stand in it
    Words(0, 4);
    StoreFloat(to + 4, Real(from + 4));
    Words(8, 20);
    Halves(20, 28);
    Words(28, 32);
    Halves(32, 34);
    Words(36, 64);
    Halves(64, 68);
    Words(68, 88);
    // Its last parts are single bytes
    Store8(to + 88, Load8(from + 88));
    Store8(to + 89, Load8(from + 89));
    Halves(90, 92);
    Store8(to + 92, Load8(from + 92));
    return to;
})

// Does the damage of a projectile that hit something or blew up.
//   In:  r3 the projectile; r4 where; r5 1: it blew up in the air; r7 the direction; r8 what it hit, or -1; r9 the room, or 0;
//        f1 how strong
// (name unconfirmed)
H3_REPLACE_INT(823430B0, projectile_do_damage, {
    constexpr uint32_t kIsDone = 2, kIsSpecial = 10;  // bits at +214 and at +352
    constexpr uint32_t kABitBack = 0x8200215C;        // 1/4096
    const uint32_t projectile = ctx.r3.u32, point = ctx.r4.u32, inAir = ctx.r5.u32, direction = ctx.r7.u32;
    const uint32_t victim = ctx.r8.u32, roomOfPoint = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 304);
    const uint32_t place = frame.Address(0), damage = frame.Address(16), way = frame.Address(168);
    const uint32_t data = Data(ctx, projectile), tag = TagData(Load32(data));
    if (IsClient(ctx) || (Load8(data + 214) & kIsDone) != 0)
        return ctx.r3.u32;
    // Which damage: in the air, of a special projectile, or the usual one
    const uint32_t kind = Load32(tag + (True(inAir) ? 404 : Bit(Load32(data + 352), kIsSpecial) ? 528 : 356));
    if (kind == kNone)
        return ctx.r3.u32;
    Copy(place, point, 12);
    Store16(damage + 128, 0xFFFF);
    Call(ctx, base, object_placement_data_initialize, damage, kind);
    Store8(damage + 136, uint32_t(Load8(tag + 424)) << 2);  // how loud the creatures hear it
    Copy(damage + 8, Data(ctx, projectile) + 192, 12);      // who fired it
    StoreFloat(damage + 84, strength);
    if (roomOfPoint == 0)
        Call(ctx, base, object_get_root_location, projectile, damage + 32);
    else
        Store32(damage + 32, Load32(roomOfPoint));
    Copy(damage + 60, direction, 12);
    Store16(damage + 130, Load16(data + 500));
    if (victim != kNone)
        Store32(damage + 120, Topmost(ctx, victim));
    if (Load32(data + 16) != kNone)
    {
        // It is stuck on something: a bit away from that, so that the damage doesn't begin inside
        const uint32_t away = Call(ctx, base, object_get_stored_vector_in_world, projectile, way);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(away + i) * Real(kABitBack) + Real(place + i)));
    }
    Copy(damage + 48, place, 12);
    Copy(damage + 36, place, 12);
    Call(ctx, base, damage_area, damage, victim, kNone);
    return ctx.r3.u32;
})

// Begins the effect of a projectile that blows up.
//   In:  r3 the projectile's tag; r4 where; r5 its direction; r6 the direction away from the surface, or 0; r7 and r8 to pass on;
//        r9 1: in the air; r10 1: on the ground; on the stack the room, and a description of its own place, or 0
// (name unconfirmed)
H3_REPLACE_INT(82343C08, projectile_begin_detonation_effect, {
    const uint32_t tag = TagData(ctx.r3.u32), point = ctx.r4.u32, direction = ctx.r5.u32, away = ctx.r6.u32, a = ctx.r7.u32;
    const uint32_t b = ctx.r8.u32, inAir = ctx.r9.u32, onGround = ctx.r10.u32;
    const uint32_t roomAt = ctx.r1.u32 + 84, ownPlace = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t places = frame.Address(16);
    // The effect can use five places. They have the same point, but look in different directions
    const auto SetPlace = [&](uint32_t which, uint32_t name) {
        const uint32_t place = places + which * kNamedPlaceBytes;
        Copy(place, point, 12);
        Store32(place + 24, name);
        return place + 12;
    };
    Copy(SetPlace(0, 487), direction, 12);          // "forward"
    Copy(SetPlace(1, 180), kGravityDirection, 12);  // "gravity"
    Copy(SetPlace(2, 187), kUp, 12);                // "up"
    const uint32_t backward = SetPlace(3, 490);     // "backward"
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(backward + i, -Real(direction + i));
    Copy(SetPlace(4, 173), away != 0 ? away : kUp, 12);  // "normal"
    if (ownPlace != 0)
        Copy(places, ownPlace, kNamedPlaceBytes);
    const uint32_t effect = Load32(tag + (True(inAir) ? 388 : True(onGround) ? 324 : 340));
    Call(ctx, base, effect_start_at_place, effect, a, b, 5u, places, 0u, Load32(roomAt), 1u);
    return ctx.r3.u32;
})

// Shows that a projectile hit a surface: the effects of that material, and the sounds that belong to it.
//   In:  r3 tag: the projectile's tag
//        r4 point: where
//        r5 direction: its direction
//        r6 place: the passed on
//        r7 the material
//        r8 away: the direction away from the surface
//        r9 roomOfPoint: the room, or 0
// (name unconfirmed)
H3_REPLACE_INT(82343E00, projectile_show_impact, {
    constexpr uint32_t kDefaultSize = 0x827832DC, kNoMotion = 0x8203AA90;  // the second: (0, 0, 0)
    constexpr uint32_t kNoRoom = 0xFF, kAsProjectile = 15;
    const uint32_t tag = TagData(ctx.r3.u32), point = ctx.r4.u32, direction = ctx.r5.u32, place = ctx.r6.u32, material = ctx.r7.u32;
    const uint32_t away = ctx.r8.u32, roomOfPoint = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    const uint32_t room = frame.Address(16), way = frame.Address(24), mark = frame.Address(48);
    const uint32_t found = frame.Address(96), places = frame.Address(128);
    const uint32_t loudness = uint32_t(Load8(tag + 424)) << 2 & 0xFF;
    Store32(room, roomOfPoint != 0 ? Load32(roomOfPoint) : kNone);
    // Nobody knows the room: look for it
    if (Load8(room) == kNoRoom)
        Call(ctx, base, cluster_reference_from_point, room, point);

    // What the material has for such a hit: three marks, then three effects, then one more
    for (uint32_t i = 0; i < 7; ++i)
        Store32(found + i * 4, kNone);
    if (const uint32_t effects = Load32(tag + 140); effects != kNone)
    {
        Store32(frame.Address(4), found);
        Call(ctx, base, material_hit_find_effects, 1u, point, effects, uint32_t(Load16(kDefaultSize)), material, 1u, kAsProjectile, 0u);
    }
    // Start the effects: sparks, dust, splinters
    for (uint32_t i = 3; i < 6; ++i)
    {
        const uint32_t effect = Load32(found + i * 4);
        if (effect == kNone)
            continue;
        Call(ctx, base, impact_make_effect_places, point, direction, away, places);
        Call(ctx, base, effect_start_at_place, effect, place, loudness, 7u, places, 0u, room, 1u);
    }
    // Start the sounds
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t kind = Load32(found + i * 4);
        if (kind == kNone)
            continue;
        // {where, +12 how it is turned, +28 its motion, +40 the room}. Turned the way that the projectile came
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        const double length = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
        Copy(mark, point, 12);
        if (std::fabs(length) < Real(kAlmostNothing))
            Copy(way, kForward, 12);
        else
        {
            const double scale = Single(Real(kOne) / length);
            StoreFloat(way, Single(scale * x));
            StoreFloat(way + 4, Single(scale * y));
            StoreFloat(way + 8, Single(scale * z));
        }
        Call(ctx, base, quaternion_from_vectors, mark + 12, kForward, way);
        Store32(mark + 40, Load32(room));
        Copy(mark + 28, kNoMotion, 12);
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, sound_start_at_place, kind, mark);
    }
    return ctx.r3.u32;
})

// When a dead body or a unit lies on something: finds how it touches that, and does what a hit there does.
//   In:  r3 the unit; r4 to pass on
// (name unconfirmed)
H3_REPLACE_INT(82346428, unit_test_resting_contact, {
    constexpr uint32_t kHasMain = 8;  // a bit of the body
    const uint32_t unit = ctx.r3.u32, passedOn = ctx.r4.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t middle = frame.Address(16);
    if (int16_t(Call(ctx, base, unit_state_ask_at_32, unit)) != 1 || Load32(data + 160) == kNone)
        return ctx.r3.u32;
    // The main part of its body
    const uint32_t body = PhysicsBody(Load32(data + 160));
    const int32_t part = Byte(body + 12);
    if (part < 0 || part >= int32_t(Load32(body + 36)) || !Bit(Load32(body + 4), kHasMain))
        return ctx.r3.u32;
    const uint32_t shape = Load32(Load32(body + 32) + uint32_t(part) * 72 + 64);
    Call(ctx, base, collision_depth_get, Load32(shape + 16), frame.Address(12), frame.Address(8), frame.Address(4), frame.Address(0));
    const double depth = ctx.f1.f64;
    Call(ctx, base, body_get_center, body, uint32_t(part), middle);
    ctx.f1.f64 = depth;
    Call(ctx, base, object_hit_touched_surface, unit, passedOn, middle);
    return ctx.r3.u32;
})

// Pushes a vehicle down where a heavy rider stands on it, less the faster that place moves.
//   In:  r3 the biped; r4 0: with the first strength of the vehicle, otherwise with the second
// (name unconfirmed)
H3_REPLACE_INT(82347328, biped_weigh_down_vehicle, {
    constexpr uint32_t kFreeSpeed = 0x820242D8, kDown = 0x82032938;  // 2: up to this speed all of the push; -1
    const uint32_t biped = ctx.r3.u32, second = ctx.r4.u32, data = Data(ctx, biped), vehicle = Load32(data + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t speed = frame.Address(0), topSpeed = frame.Address(16), place = frame.Address(32), other = frame.Address(48);
    if (vehicle == kNone || Load8(ObjectEntry(ctx, vehicle) + 3) != kVehicle)
        return ctx.r3.u32;
    const uint32_t tag = TagData(Load32(data)), vehicleData = Data(ctx, vehicle);
    if (Load32(vehicleData + 16) != kNone)
        return ctx.r3.u32;
    const uint32_t vehicleTag = TagData(Load32(vehicleData));
    Call(ctx, base, object_get_origin, biped, place);
    const double strength = Real(vehicleTag + (second < 1 ? 1024 : 1020));
    if (!(strength > Real(kZero)) || Load32(vehicleData + 160) == kNone)
        return ctx.r3.u32;
    // The part of the vehicle's body on which it stands
    const uint32_t body = PhysicsBody(Load32(vehicleData + 160));
    const uint32_t part = Call(ctx, base, vehicle_find_body_of_node, body, uint32_t(Byte(data + 20)));
    if (part == kNone)
        return ctx.r3.u32;

    // How fast that place moves, without the motion of something that carries the vehicle itself
    Call(ctx, base, body_get_speed_at_point, body, part, speed, place);
    double x = Real(speed), y = Real(speed + 4), z = Real(speed + 8);
    if (True(Call(ctx, base, object_early_mover_transform_point, Topmost(ctx, vehicle), place, topSpeed, other, 1u, 0u)))
    {
        x = Single(x - Real(topSpeed));
        y = Single(y - Real(topSpeed + 4));
        z = Single(z - Real(topSpeed + 8));
    }
    const double fast = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    double slowness = Single(-(Single(fast - Real(kFreeSpeed)) * Real(kHalf) - Real(kOne)));
    if (slowness > Real(kZero))
    {
        if (slowness >= Real(kOne))
            slowness = Real(kOne);
    }
    else
        slowness = Real(kZero);

    // Its weight as a push for this tick
    const double tick = Real(TlsSlot(ctx, kGameTime) + 8), gravity = Real(TlsSlot(ctx, tls::kPhysicsConstants));
    Call(ctx, base, physics_body_get_mass, body, part);
    double push = Single(Real(tag + 924) / ctx.f1.f64);
    push = Single(Single(Single(Single(push * gravity) * tick) * slowness) * strength);
    const double sideways = Single(push * Real(kZero));
    StoreFloat(topSpeed, sideways);
    StoreFloat(topSpeed + 4, sideways);
    StoreFloat(topSpeed + 8, Single(push * Real(kDown)));
    Call(ctx, base, group_push_body, body, part, place, topSpeed);
    return ctx.r3.u32;
})

// Puts a biped somewhere and turns it upright into a direction.
//   In:  r3 the biped; r4 where; r5 the direction, or 0 to leave it
// (name unconfirmed)
H3_REPLACE_INT(82347590, biped_put_upright, {
    constexpr uint32_t kFree = 4;  // a way to move
    const uint32_t biped = ctx.r3.u32, place = ctx.r4.u32, data = Data(ctx, biped);
    uint32_t direction = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (direction != 0)
    {
        // Only as far as it is level
        const uint32_t level = frame.Address(0);
        Copy(level, direction, 8);
        StoreFloat(level + 8, Real(kZero));
        Call(ctx, base, vector3d_normalize, level);
        direction = ctx.f1.f64 > Real(kZero) ? level : 0;
    }
    Call(ctx, base, character_movement_set_way, data + 1216, kFree);
    Call(ctx, base, object_move_and_tell, biped, place, direction, direction != 0 ? kUp : 0u, data + 28, 0u);
    return ctx.r3.u32;
})

// Works out how a biped must turn and bend to hit another one in close combat.
//   In:  r3 the biped; r4 the other one; r5 the direction in which it looks; r6 where to put the answer {1 if it needs no turn, +4 how far
//        apart, +8 the turn, +16 the direction as angles, +24 how to aim, +32 its place, +44 the other's place, +56 the other's speed,
//        +68 the other's size}
// (name unconfirmed)
H3_REPLACE_INT(823479C0, biped_plan_melee, {
    constexpr uint32_t kSmallest = 0x8273A1C4;  // -0.0001, a number that can be changed
    const uint32_t biped = ctx.r3.u32, other = ctx.r4.u32, look = ctx.r5.u32, out = ctx.r6.u32, data = Data(ctx, biped);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t otherSize = frame.Address(0), ownSize = frame.Address(4), height = frame.Address(8), otherPlace = frame.Address(16);
    const uint32_t way = frame.Address(32), ownPlace = frame.Address(48), eyes = frame.Address(64), matrix = frame.Address(80);
    const uint32_t up = data + 1324, matrixUp = matrix + 24;
    const auto X = [](uint32_t vector) { return Real(vector); };
    const auto Y = [](uint32_t vector) { return Real(vector + 4); };
    const auto Z = [](uint32_t vector) { return Real(vector + 8); };
    const auto SetVector = [](uint32_t to, double x, double y, double z) {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
    };

    // Where both are, how large, and how fast the other one is
    Call(ctx, base, biped_get_melee_pill, biped, ownPlace, height, ownSize);
    Call(ctx, base, biped_get_melee_pill, other, otherPlace, height, otherSize);
    Call(ctx, base, object_get_velocities, other, way, 0u);
    Call(ctx, base, unit_get_eye_place, biped, eyes);
    constexpr uint32_t kStands = 1;  // on the ground
    const bool isInTheAir = True(Call(ctx, base, unit_state_ask_at_28, biped)) || Load8(data + 1218) != kStands;
    Store8(out, isInTheAir ? 1 : 0);
    StoreFloat(out + 12, Real(kZero));
    StoreFloat(out + 8, Real(kZero));
    Call(ctx, base, vector3d_to_angles, out + 16, look);
    const double both = Single(Real(otherSize) + Real(ownSize));
    StoreFloat(out + 28, Real(kZero));
    StoreFloat(out + 24, Real(kZero));
    StoreFloat(out + 68, Real(otherSize));
    // The places are those of the feet, not of the middle
    Copy(out + 32, ownPlace, 12);
    Copy(out + 44, otherPlace, 12);
    StoreFloat(out + 40, Single(Z(out + 32) - Real(ownSize)));
    StoreFloat(out + 52, Single(Z(out + 44) - Real(otherSize)));
    Copy(out + 56, way, 12);

    if (Load8(out) == 0)
    {
        // Its own direction along the ground
        const uint32_t forward = data + 96;
        const double along = Single(X(forward) * X(up) + Single(Y(forward) * Y(up) + Single(Z(forward) * Z(up))));
        SetVector(way, Single(X(forward) - Single(X(up) * along)), Single(Y(forward) - Single(Y(up) * along)),
                  Single(Z(forward) - Single(Z(up) * along)));
        Call(ctx, base, vector3d_normalize, way);
        if (ctx.f1.f64 != Real(kZero))
        {
            // And the way to the other one: the angle between them is the turn
            SetVector(ownPlace, Single(X(out + 44) - X(out + 32)), Single(Y(out + 44) - Y(out + 32)), Single(Z(out + 44) - Z(out + 32)));
            Call(ctx, base, vector3d_normalize, ownPlace);
            if (ctx.f1.f64 != Real(kZero))
            {
                Call(ctx, base, matrix4x3_from_forward_and_up, matrix, way, up);
                Call(ctx, base, matrix3x3_transform_vector_transposed, matrix + 4, ownPlace, way);
                Call(ctx, base, vector3d_to_angles, out + 8, way);
            }
        }
    }

    // How it looks as a matrix: forward, left, up. Left is up x forward
    Copy(matrix, look, 12);
    Call(ctx, base, vector3d_up_perpendicular, matrix, matrixUp);
    const uint32_t f = matrix, u = matrixUp;
    SetVector(matrix + 12, Single(Z(f) * Y(u) - Single(Z(u) * Y(f))), Single(Z(u) * X(f) - Single(Z(f) * X(u))),
              Single(Y(f) * X(u) - Single(Y(u) * X(f))));
    // Which height of the other one is nearest to the line on which it looks?
    const double bottom = Z(otherPlace), tall = Real(height), top = Single(bottom + tall);
    const uint32_t across = ownPlace;
    Call(ctx, base, vector3d_up_perpendicular, look, across);
    const double level = Single(X(across) * X(eyes) + Single(Y(across) * Y(eyes) + Single(Z(across) * Z(eyes))));
    const double sideX = Single(X(across) * X(otherPlace)), sideY = Single(Y(across) * Y(otherPlace));
    const double above = Single(Single(Single(Z(across) * top + sideX) + sideY) - level);
    const double below = Single(Single(Single(Z(across) * bottom + sideX) + sideY) - level);
    double part;
    if (above < Real(kAlmostNothing))
        part = Real(kOne);  // the line passes over it: its head
    else if (below > Real(kSmallest))
        part = Real(kZero);  // the line passes under it: its feet
    else
        part = Single(-below / Single(above - below));
    const double aimZ = Single(part * tall + bottom);
    SetVector(way, Single(X(otherPlace) - X(eyes)), Single(Y(otherPlace) - Y(eyes)), Single(aimZ - Z(eyes)));
    Copy(ownPlace, otherPlace, 12);
    Call(ctx, base, vector3d_normalize, way);
    StoreFloat(out + 4, ctx.f1.f64);
    if (ctx.f1.f64 != Real(kZero))
    {
        Call(ctx, base, matrix3x3_transform_vector_transposed, matrix, way, ownPlace);
        Call(ctx, base, vector3d_to_angles, out + 24, ownPlace);
    }
    // Between them is only what neither of them fills
    const double apart = Single(Real(out + 4) - both);
    StoreFloat(out + 4, apart > Real(kZero) ? apart : Real(kZero));
    return ctx.r3.u32;
})

// Would an automatic door open for one of these objects?
//   In:  r3 the door {.., +372 how far it is open, .., +552 bits}; r4 the objects' handles; r5 how many
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82348CA0, door_would_open_for, {
    constexpr uint32_t kNeverByItself = 0x01, kOneWay = 0x04, kOneWayForPlayers = 0x08, kNotForPlayers = 0x80;  // bits of the door
    constexpr uint32_t kOneWayMarker = 674;  // the name "one_way"
    constexpr uint32_t kOpensDoors = 1, kNeverOpens = 14, kIsGhost = 2;  // bits of a vehicle's tag, of any unit's tag, of the unit
    const uint32_t door = ctx.r3.u32, objects = ctx.r4.u32, doorData = Data(ctx, door);
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t marker = frame.Address(0), forward = marker + 60, place = marker + 96;
    uint32_t opens = 0;
    if ((Load32(doorData + 552) & kNeverByItself) != 0)
        return 0;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = ObjectEntry(ctx, Load32(objects + uint32_t(i) * 4)), data = Load32(entry + 12);
        if (!IsOneOf(Byte(data + 154), kIsUnit))
            continue;
        const uint32_t tag = TagData(Load32(data)), bits = Load32(doorData + 552);
        const bool isPlayer = Load32(data + 380) != kNone;
        bool may = Load8(entry + 3) != kVehicle || Bit(Load32(tag + 780), kOpensDoors);
        if ((may && Bit(Load32(data + 276), kIsGhost)) || Bit(Load32(tag + 248), kNeverOpens))
            may = false;
        if (may && ((bits & kOneWay) != 0 || ((bits & kOneWayForPlayers) != 0 && isPlayer)) && Real(doorData + 372) == Real(kZero))
        {
            // A closed door that opens only from one side: on which side is the unit?
            if (int16_t(Call(ctx, base, object_markers_get, door, kOneWayMarker, marker, 1u, 0u)) <= 0)
            {
                Copy(place, doorData + 32, 12);
                Call(ctx, base, object_get_orientation, door, forward, 0u);
            }
            const double x = Single(Real(data + 32) - Real(place)), y = Single(Real(data + 36) - Real(place + 4));
            const double z = Single(Real(data + 40) - Real(place + 8));
            const double ahead =
                Single(Real(forward + 4) * y + Single(Real(forward + 8) * z + Single(Real(forward) * x)));
            if (ahead > Real(kZero))
                may = false;
        }
        if ((Load32(doorData + 552) & kNotForPlayers) != 0 && Load32(data + 380) != kNone)
            may = false;
        if (may)
            opens = 1;
    }
    return opens;
})

// Makes a weapon stop at once what it does, for example when it is put away.
//   In:  r3 the weapon
//        r4 finish: 1 if magazines that were just being changed are full then
// (name unconfirmed)
H3_REPLACE_INT(8234B050, weapon_stop_all, {
    constexpr uint32_t kIsLoading = 1, kLastNumber = 32768, kSoundPart = 12;
    const uint32_t weapon = ctx.r3.u32, finish = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // It does nothing just now
    if (!True(Call(ctx, base, weapon_any_trigger_is_held, weapon, kNone, 0u)))
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, weapon), tag = TagData(Load32(data));
    // Magazines that are being changed: fill them, and end the change
    if (True(finish))
        for (int32_t i = 0; i < int32_t(Load32(tag + 1092)); i = int16_t(i + 1))
        {
            const uint32_t magazine = Magazine(data, i);
            if (Load16(magazine + 564) != kIsLoading || Load16(magazine + 580) >= kLastNumber)
                continue;
            Call(ctx, base, weapon_fill_magazine, weapon, uint32_t(i));
            Call(ctx, base, weapon_stop_reloading, weapon, uint32_t(i), 1u);
        }
    // Then no more sound, no more shooting, and its owner stands still
    Call(ctx, base, unit_sound_stop, weapon, kSoundPart, 1u);
    Call(ctx, base, weapon_reset, weapon);
    Call(ctx, base, weapon_owner_play_animation, weapon, 0u);
    return ctx.r3.u32;
})

// Takes some of the energy of a weapon that is worn off by hitting someone with it, such as the sword.
//   In:  r3 the weapon; r4 who was hit
// (name unconfirmed)
H3_REPLACE_INT(8234B7D8, weapon_wear_by_hit, {
    constexpr uint32_t kWearsByHits = 26;                       // a bit of the tag
    constexpr uint32_t kTenth = 0x82022DBC, kQuarter = 0x82033BC0;
    constexpr uint32_t kSmallA = 4, kSmallB = 5;                // sizes of units, at +252 of the tag
    const uint32_t weapon = ctx.r3.u32, victim = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    ctx.r3.u64 = victim;
    if (!Bit(Load32(TagData(Load32(Data(ctx, weapon))) + 428), kWearsByHits))
        return ctx.r3.u32;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, victim, kIsUnit);
    if (unit == 0)
        return ctx.r3.u32;
    double part = Real(kOne);
    if (Load32(TlsSlot(ctx, kGame) + 16) == kIsCampaign)
        // In the campaign, small enemies cost less
        if (const int32_t size = Short(TagData(Load32(unit)) + 252); size == int32_t(kSmallA) || size == int32_t(kSmallB))
            part = Real(kQuarter);
    ctx.f1.f64 = Single(part * Real(kTenth));
    Call(ctx, base, weapon_add_age, weapon);
    Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
    return ctx.r3.u32;
})

// Begins to load a magazine of a weapon, if it isn't full, the weapon isn't busy, and there is ammunition.
//   In:  r3 the weapon; r4 which magazine
//   Out: r3 = 1 if it begins
// (name unconfirmed)
H3_REPLACE_INT(8234C9F8, weapon_try_reload, {
    constexpr int32_t kOneByOne = 1;                                   // a kind of weapon that takes single shells, at +1030
    constexpr uint32_t kFirstReload = 5;                               // the state of the weapon for the first magazine
    enum { kReady = 0, kPauses = 3, kEnds = 4, kIsHidden = 5 };        // states of a magazine
    enum { kWhole = 1, kFirstShell = 2, kNextShell = 3 };              // what begins
    const uint32_t weapon = ctx.r3.u32, passedOn = ctx.r4.u32, data = Data(ctx, weapon);
    const int32_t which = int16_t(passedOn);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t tag = TagData(Load32(data)), magazine = Magazine(data, which);
    const uint32_t description = Load32(tag + 1096) + uint32_t(which) * 128;
    const bool isOneByOne = Short(tag + 1030) == kOneByOne;
    const int32_t state = Short(magazine + 564);
    const uint32_t begins = !isOneByOne ? kWhole : state == kPauses || state == kEnds ? kNextShell : kFirstShell;
    if (isOneByOne && Short(magazine + 586) > 0)
        return 0;
    if (state != kReady && state != kIsHidden && !(state == kEnds && begins == kNextShell))
        return 0;
    // Not while it fires, or while the weapon does something else
    if (Load8(data + 540) != 0 || Load8(data + 552) != 0 || Short(data + 384) > 2)
        return 0;
    if (int32_t(Call(ctx, base, weapon_ammo_total, weapon, uint32_t(which), 0u)) <= 0
        && !True(Call(ctx, base, weapon_has_infinite_ammo, weapon))) return 0;
    if (Short(magazine + 574) >= Short(description + 10))
        return 0;
    Call(ctx, base, weapon_set_state, weapon, uint32_t(which) + kFirstReload, 0u);
    Call(ctx, base, weapon_set_magazine_state, weapon, passedOn, begins);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, Load32(description + 64));
    return 1;
})

// Lets a weapon blow up, such as one that became too hot: its effect, its damage, and then it is gone.
//   In:  r3 the weapon
// (name unconfirmed)
H3_REPLACE_INT(8234E9D8, weapon_blow_up, {
    const uint32_t weapon = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Only the host decides that. The others get to know it over the network
    if (IsClient(ctx))
        return ctx.r3.u32;
    const uint32_t tag = TagData(Load32(Data(ctx, weapon)));
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    // The effect and the damage are in its tag. After them there is no weapon any more
    Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, Load32(tag + 556));
    Call(ctx, base, object_hit_from_outside, weapon, Load32(tag + 572));
    Call(ctx, base, object_delete, weapon);
    return ctx.r3.u32;
})

// Puts a weapon into a new state (firing, reloading, being drawn...) with the animation for that, if the old state may be left.
//   In:  r3 the weapon; r4 the new state; r5 1: in any case
//   Out: r3 = 1 if that is so
// (name unconfirmed)
H3_REPLACE_INT(823503E8, weapon_set_state, {
    constexpr uint32_t kStates = 11;
    // The names of the animations for the states: idle, fire_1, fire_2, chamber_1, chamber_2, reload_1, reload_1, charged_2, charged_2,
    // ready and put_away
    constexpr uint32_t kAnimations[kStates] = {names::kIdle, 6, 7, 4, 5, 2, 2, 9, 9, 38, 39};
    constexpr uint32_t kCurrentWay = 226, kDefault = 1;  // more names
    constexpr uint32_t kUsual = 130, kWhenIdle = 150, kBlend = 29, kBlendIdle = 31;    // how it goes over into the new one
    const uint32_t weapon = ctx.r3.u32, state = ctx.r4.u32, force = ctx.r5.u32, data = Data(ctx, weapon);
    GuestFrame frame(ctx, base, 96);
    Call(ctx, base, object_wake, weapon);
    if (!True(force))
    {
        // While it fires (1 or 2), only a state with the same or a higher number; the ones above that have to end first
        const int32_t now = Short(data + 384);
        if (now != 0 && !(now > 0 && now < 3 && int32_t(state) >= now))
            return 0;
    }
    // Is it in somebody's hands {+353 how it is held, .., +364 by whom}?
    const auto IsHeld = [](uint32_t its) { return Load8(its + 353) != 0 && Load32(its + 364) != kNone; };
    if (const uint32_t its = Data(ctx, weapon); Load16(its + 336) != 0xFFFF)
    {
        const uint32_t animations = data + uint32_t(Short(data + 336));
        uint32_t animation = state < kStates ? kAnimations[state] : 0, how = kUsual;
        const uint32_t blend = state == 0 ? kBlendIdle : kBlend;
        if (animation == names::kIdle)
        {
            how = kWhenIdle;
            if (!IsHeld(its) || Load8(its + 353) == 3)
                animation = names::kDisabled;
        }
        // One in each hand? Then there can be other animations; without them, the usual ones
        uint32_t way = kDefault;
        if (IsHeld(its))
            if (const uint32_t holder = Data(ctx, Load32(its + 364)); Load8(holder + 602) != 0xFF && Load8(holder + 603) != 0xFF)
                way = names::kDual;
        const auto Begin = [&](uint32_t with) {
            return True(Call(ctx, base, animation_start_by_name, animations, kCurrentWay, with, 1u, animation, how, blend));
        };
        if (Begin(way) || (way == names::kDual && Begin(kDefault)))
            Store16(data + 384, state);
    }
    // The one who holds it moves with it
    if (const uint32_t its = Data(ctx, weapon); IsHeld(its))
        Call(ctx, base, unit_play_weapon_action, Load32(its + 364), weapon, state);
    return 1;
})

// Puts a magazine of a weapon into a new state, and finds how many ticks that takes from the animation of the arms.
//   In:  r3 the weapon; r4 which magazine; r5 the state: 1 to 4 parts of loading, 6 a pause
// (name unconfirmed)
H3_REPLACE_INT(82350678, weapon_set_magazine_state, {
    constexpr uint32_t kReload = 7, kReloadNextShell = 9, kReloadEnd = 10;  // what the arms do
    constexpr uint32_t kWhole = 0, kAmmoComes = 1, kCanFire = 3;                       // which ticks of an animation
    const uint32_t weapon = ctx.r3.u32, newState = ctx.r5.u32, data = Data(ctx, weapon);
    const int32_t which = int16_t(ctx.r4.u32);
    const uint32_t state = uint32_t(int32_t(int16_t(newState)));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t magazine = Magazine(data, which);
    const uint32_t description = Load32(TagData(Load32(data)) + 1096) + uint32_t(which) * 128;
    const bool isEmpty = Short(magazine + 574) == 0;
    uint32_t action = kNone, ticks = kNone, ticksToFire = kNone, ticksToAmmo = kNone;
    switch (state)
    {
    case 1:
    case 2:
    case 3:
    {
        // An empty weapon has other animations for the first and the last part
        action = state == 1 ? kReload + (isEmpty ? 0 : 1) : state == 2 ? kReloadNextShell : kReloadEnd + (isEmpty ? 0 : 1);
        const uint32_t animation = Call(ctx, base, first_person_action_get_animation, action);
        ticks = Call(ctx, base, first_person_animation_get_ticks, weapon, animation, kWhole);
        if (state != 2)
        {
            ticksToFire = Call(ctx, base, first_person_animation_get_ticks, weapon, animation, kCanFire);
            ticksToAmmo = Call(ctx, base, first_person_animation_get_ticks, weapon, animation, kAmmoComes);
            // Counted from there on
            if (const int32_t until = int16_t(ticksToAmmo); until > 0)
                ticksToAmmo = uint32_t(until > int16_t(ticksToFire) ? until - int16_t(ticksToFire) : 0);
        }
        break;
    }
    case 6:
        ticks = uint32_t(int32_t(int16_t(ToTicks(ctx, Real(description + 24)))));
        break;
    }
    Store16(magazine + 564, newState);
    Store16(magazine + 566, ticks);
    Store16(magazine + 580, ticksToFire);
    Store16(magazine + 582, ticksToFire);
    Store16(magazine + 584, int16_t(ticksToAmmo) > 0 ? ticksToAmmo : 0);
    if (action != kNone)
        Call(ctx, base, weapon_owner_play_animation, weapon, action);
    return ctx.r3.u32;
})

// Can a weapon be hung on a unit's body?
//   In:  r3 the weapon
//        r4 the unit
//   Out: r3 = 1 if both have a marker for that and the unit doesn't sit in a seat that hides it
// (name unconfirmed)
H3_REPLACE_INT(823513E8, weapon_can_be_stowed, {
    constexpr uint32_t kStowAnchor = 40;  // the name "weapon_stow_anchor"
    constexpr uint32_t kHidesWeapons = 30, kSeatBytes = 228;
    const uint32_t weapon = ctx.r3.u32, unit = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t marker = frame.Address(0), data = Data(ctx, weapon);
    // The weapon needs a point by which it hangs
    if (int16_t(Call(ctx, base, object_markers_get, weapon, kStowAnchor, marker, 1u, 0u)) != 1)
        return 0;
    // Its tag says the name of the point on the body, such as the back or the hip
    const uint32_t name = Load32(TagData(Load32(data)) + 1276);
    if (name == kNone || name == 0 || int16_t(Call(ctx, base, object_markers_get, unit, name, marker, 1u, 0u)) != 1)
        return 0;
    // In some seats of vehicles there is no room for it
    const uint32_t unitData = Data(ctx, unit), vehicle = Load32(unitData + 16);
    const int32_t seat = Short(unitData + 582);
    if (vehicle == kNone || seat == -1)
        return 1;
    const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
    return Bit(Load32(seats + uint32_t(seat) * kSeatBytes), kHidesWeapons) ? 0 : 1;
})

// Lets a unit cry out or say something, if it may now.
//   In:  r3 the unit
//        r4 event: which cry: one of h3::native::cries
//        r5 kind: which line of the tag "adlg", or -1 to find it by the cry
//        r6 importance: how important: 11 or 13, for example
//        r8 choice: {which sound of the tag, +1 which variant}, or 0
//   Out: r3 = 1 if it speaks
// (name unconfirmed)
H3_REPLACE_INT(82352F98, unit_speak, {
    constexpr uint32_t kPause = 0x82033BC0;       // a quarter of a second
    const uint32_t unit = ctx.r3.u32, event = ctx.r4.u32, importance = ctx.r6.u32, choice = ctx.r8.u32;
    uint32_t kind = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t soundAt = frame.Address(0), request = frame.Address(16);
    // Which line belongs to this cry?
    // Which line belongs to this cry?
    if (int16_t(kind) == -1)
        kind = Call(ctx, base, ai_dialogue_get_involuntary_vocalization, event);
    if (int16_t(kind) == -1)
        return 0;
    Store32(soundAt, kNone);
    if (!True(Call(ctx, base, unit_speech_can_start, unit, importance, kind, 0u, soundAt)))
        return 0;

    // {what kind, +2 how important, +3 1 with a choice, +4 the choice, +8 none, +12 the sound, +18 ticks of pause, +20 for whom, ..}
    const uint32_t sound = Load32(soundAt);
    for (uint32_t i = 0; i < 52; i += 4)
        Store32(request + i, 0);
    Store8(request + 2, importance);
    Store16(request, kind);
    Store32(request + 8, kNone);
    Store32(request + 12, sound);
    Store16(request + 18, ToTicks(ctx, Real(kPause)));
    if (choice != 0 && sound != kNone)
    {
        // Does the sound have this choice?
        const uint32_t tag = TagData(sound);
        const int32_t which = Byte(choice), variant = Byte(choice + 1);
        if (which >= 0 && which < Byte(tag + 3) && variant >= 0)
        {
            const uint32_t entry = Load32(Load32(kSoundTags) + 64) + uint32_t(which + Short(tag + 6)) * 12, numbers = Load32(entry + 8);
            const uint32_t variants = Load8(kSoundTagsAreWide) != 0 ? numbers >> 26 : numbers >> 20 & 0x3F;
            if (variant < int32_t(variants))
            {
                Store16(request + 4, Load16(choice));
                Store8(request + 3, 1);
            }
        }
    }
    for (uint32_t i = 20; i < 52; i += 4)
        Store32(request + i, 0);
    Store16(request + 20, 0xFFFF);
    Store32(request + 24, kNone);
    Store32(request + 32, kNone);
    Call(ctx, base, unit_play_described_animation, unit, request);
    return 1;
})

// Lets the controls of a vehicle go back to rest when nobody drives it. Each kind of vehicle has other controls.
//   In:  r3 the controls, see the update functions of the kinds
//        r4 the vehicle
// (name unconfirmed)
H3_REPLACE_INT(823538E0, vehicle_release_controls, {
    const uint32_t controls = ctx.r3.u32, vehicle = ctx.r4.u32;
    enum : uint32_t { kTank, kJeep, kPlane, kScout, kFighter, kTurret, kMantis, kVtol, kChopper, kGuardian };
    constexpr uint32_t kEngine = 4, kGear = 12, kNoGear = 0xFF, kBrake = 58;
    GuestFrame frame(ctx, base, 16);
    // Makes these numbers smaller, a bit in each tick
    const auto Slow = [&](std::initializer_list<uint32_t> numbers) {
        for (const uint32_t number : numbers)
            Call(ctx, base, object_scale_rate_by_tick, controls + number);
    };
    switch (Call(ctx, base, vehicle_get_physics_type, vehicle))
    {
    // With an engine: out of gear, and its turns go down
    case kTank:
        Store8(controls + kGear, kNoGear);
        Slow({kEngine});
        break;
    // The front wheels go back to the middle, too
    case kJeep:
        Store8(controls + kBrake, 0);
        Store8(controls + kGear, kNoGear);
        Slow({kEngine, 52});
        break;
    // Without gears: how fast it wants to go to the front, to the side and up, and how it turns
    case kPlane:
        Slow({0, 4, 8, 16});
        break;
    case kScout:
        Slow({16, 4, 8, 24});
        break;
    case kFighter:
        Slow({4, 8, 12, 16, 20});
        break;
    // A gun on a stand has no engine
    case kTurret:
        break;
    case kMantis:
        Slow({32, 36});
        break;
    // These are whole numbers: half of them in each tick
    case kVtol:
        for (uint32_t i = 12; i < 16; ++i)
            Store8(controls + i, Load8(controls + i) >> 1);
        break;
    case kChopper:
        Store8(controls + kBrake, 0);
        Store8(controls + kGear, kNoGear);
        Slow({kEngine, 48});
        break;
    case kGuardian:
        Slow({kEngine});
        break;
    // The original has no code for other kinds
    default:
        return std::nullopt;
    }
    return ctx.r3.u32;
})

// Gives a new vehicle its first state: no controls touched, no contacts, nobody has used it.
//   In:  r3 the vehicle
// (name unconfirmed)
H3_REPLACE_INT(82353C28, vehicle_begin_state, {
    constexpr uint32_t kLongAgo = 0x82058620;  // 65536
    constexpr uint32_t kIsNew = 64;            // a bit at +1096
    const uint32_t vehicle = ctx.r3.u32, data = Data(ctx, vehicle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const auto Fill = [&](uint32_t first, uint32_t end, uint32_t with) {
        for (uint32_t i = first; i < end; i += 4)
            Store32(data + i, with);
    };
    // No controls are touched
    StoreFloat(data + 992, Real(kZero));
    Store16(data + 1096, 0);
    StoreFloat(data + 996, Real(kZero));
    for (uint32_t i = 1098; i <= 1102; ++i)
        Store8(data + i, 0);
    Store16(data + 1104, 0);
    Fill(1244, 1276, 0);
    Fill(1212, 1244, 0);
    Store32(data + 1292, 0);
    Store16(data + 1096, Load16(data + 1096) | kIsNew);
    Call(ctx, base, object_get_center_of_mass, vehicle, data + 1844);

    // Nothing touches it
    Store32(data + 1816, kNone);
    Store16(data + 1820, 0xFFFF);
    Store32(data + 1824, kNone);
    Store32(data + 1836, kNone);
    Store16(data + 1828, 0xFFFF);
    Store16(data + 1830, 0xFFFF);
    Store32(data + 1840, kNone);
    Fill(1856, 1888, kNone);
    // Its own data for the way it moves; and it was used the last time very long ago
    Call(ctx, base, vehicle_physics_state_begin, data + 1112, vehicle);

    StoreFloat(data + 1892, Real(kZero));
    StoreFloat(data + 1888, Real(kZero));
    Copy(data + 1896, kForward, 12);
    for (uint32_t i = 1908; i <= 1916; i += 4)
        StoreFloat(data + i, Real(kLongAgo));
    return ctx.r3.u32;
})

// Does a unit play an animation of this name, or does it just go over into it?
//   In:  r3 the unit; r4 the name
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82354EE0, unit_plays_animation_named, {
    constexpr uint32_t kSecondWay = 0x8273DDF8;
    const uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 16);
    const uint32_t otherAt = frame.Address(0), firstAt = frame.Address(4);
    const uint32_t animations = data + uint32_t(Short(data + 336)), kind = Load32(animations + 116);
    const uint32_t ways = animations + Load32((kind <= 2 ? kMixingBoards + kind * 300 : 0) + 28);
    // It plays it now
    if (Load32(ways + 180) == name || Load32(ways + Load32(kSecondWay) + 180) == name)
        return 1;
    // Or it goes over into it
    if (!True(Call(ctx, base, object_get_attachment_pair, unit, firstAt, otherAt)))
        return 0;
    return Load32(otherAt) == name ? 1 : 0;
})
