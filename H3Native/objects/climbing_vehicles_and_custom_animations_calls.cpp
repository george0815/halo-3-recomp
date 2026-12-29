// How vehicles move, how the legs of a Scarab give way, and some movements of characters: climbing, leaping far, and animations that a
// script or a level asks for.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/mixing_boards.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DBA18, animation_graph_iterator_next);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC2A8, vehicle_get_flag_2);
H3_GAME_FUNCTION(820DC348, vehicle_update_steering);
H3_GAME_FUNCTION(820DC560, animation_get_wanted_place);
H3_GAME_FUNCTION(820DC5B8, vehicle_kind_is_on_ground);
H3_GAME_FUNCTION(820DC638, vehicle_movement_get_value);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DD3A8, unit_play_script_animation);
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E3620, object_set_always_active);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);  // sets the velocity of a part of a physics body
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820ED108, linked_flag_set);
H3_GAME_FUNCTION(820EDF58, animation_layers_move_on);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F08C0, object_update_phantoms);
H3_GAME_FUNCTION(820F12A0, vehicle_jeep_flag_11);
H3_GAME_FUNCTION(820F1308, vehicle_physics_begin);
H3_GAME_FUNCTION(820F1B10, physics_body_get_mass);
H3_GAME_FUNCTION(820F1B88, vehicle_step);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F31E0, vehicle_make_ground_effects);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820FC388, object_set_frozen);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82102AC0, animation_state_seconds_get);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8211A238, animation_state_needs_start);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(82195998, vehicle_is_controlled);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(8219DFE8, real_to_byte_floor);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821ECCD0, matrix4x3_from_point_and_axes);
H3_GAME_FUNCTION(82250C48, group_set_bounds);
H3_GAME_FUNCTION(8225BFB0, line_hits_nearby);
H3_GAME_FUNCTION(8228E1A8, animations_choose_set);
H3_GAME_FUNCTION(8228F1A8, animations_restart);
H3_GAME_FUNCTION(822B1610, character_movement_set_way);  // begins a feeling that a character's face shows
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FD460, animation_cursor_set_fraction);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231C2A0, object_choose_versions_again);
H3_GAME_FUNCTION(82320230, object_set_display_part);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(823463C0, biped_get_gravity_scale);
H3_GAME_FUNCTION(82347590, biped_put_upright);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(82355460, object_animation_exists);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(82357BB0, unit_begin_action_with_riders);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(823602E8, biped_plan_fitted_leap);
H3_GAME_FUNCTION(823607B0, unit_update_moving_animation);
H3_GAME_FUNCTION(82361850, biped_reset_motor);
H3_GAME_FUNCTION(82361F60, unit_change_seat_animation);
H3_GAME_FUNCTION(8238F7C0, vehicle_pop_wheelie);
H3_GAME_FUNCTION(8238F9E0, vehicle_update_turning_over);
H3_GAME_FUNCTION(8238FEB0, vehicle_update_springs);
H3_GAME_FUNCTION(82390358, vehicle_count_contact_ticks);
H3_GAME_FUNCTION(82393350, biped_request_leap);
H3_GAME_FUNCTION(82393460, unit_choose_walk_animations);
H3_GAME_FUNCTION(82393740, biped_fade_walk_animation);
H3_GAME_FUNCTION(82393968, biped_end_leap);
H3_GAME_FUNCTION(82393A50, giant_buckle_set_animation);
H3_GAME_FUNCTION(82393B70, giant_update_buckling);
H3_GAME_FUNCTION(825172F8, actor_jump_distance_get);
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

    namespace mixing_boards = h3::native::mixing_boards;
    namespace names = h3::native::names;
    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;
    constexpr uint32_t kPatrol = names::kPatrol;                         // the name of the way of standing with a lowered weapon
    constexpr uint32_t kCurrent = names::kCurrent;            // "current": the way of standing, the weapon or the animation that it has now
    constexpr uint32_t kTenth = 0x82022DBC, kBlend = 0x8202AEE0, kTwo = 0x820242D8;  // 0.1; 0.27 seconds; 2
    constexpr uint32_t kByteToUnit = 0x82039294;              // 1/255
    constexpr uint32_t kThird = 0x82022518;                   // 0.3
    constexpr uint32_t kIsAsleep = 9;                         // a bit of an object's data +172

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        return ppc::Fctiwz(Single(TicksPerSecond(ctx) * seconds + Real(kHalf)));
    }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }
    uint32_t BodyData(uint32_t body) { return Load32(Load32(kPhysicsBodies) + 68) + (body & 0xFFFF) * 144; }
    uint32_t TypeBits(const PPCContext& ctx, uint32_t object) { return ShiftBit(Load8(ObjectEntry(ctx, object) + 3)); }

    using namespace h3::native::cseries::vectors;

    // A place that lies some way from another one: from + way * far
    Vector Ahead(const Vector& from, const Vector& way, double far)
    {
        return {Single(way.x * far + from.x), Single(way.y * far + from.y), Single(way.z * far + from.z)};
    }
    // Keeps a number between two others. A number that isn't one (NaN) becomes the lowest, as in the original
    double Clamp(double value, double lowest, double highest)
    {
        const double raised = value > lowest ? value : lowest;
        return raised < highest ? raised : highest;
    }
    // Both are the game's own: a number to the power of another one
    double Power(PPCContext& ctx, uint8_t* base, double value, uint32_t powerAt)
    {
        ctx.f1.f64 = value;
        ctx.f2.f64 = ppc::LoadDouble(powerAt);
        Call(ctx, base, game_pow);
        return Single(ctx.f1.f64);
    }

    // The entries of an animation state's mixing board (see types/mixing_boards.h): weights and overlays
    uint32_t Board(uint32_t animations)
    {
        const uint32_t which = Load32(animations + 116);
        return which > 2 ? 0 : mixing_boards::kBoards + which * mixing_boards::kBoardSize;
    }
    uint32_t Weight(uint32_t animations, uint32_t which)
    {
        return animations + 176 + Load32(Board(animations) + 20) + Load32(mixing_boards::kEntrySizes) * which;
    }
    uint32_t Overlay(uint32_t animations, uint32_t which)
    {
        return animations + 176 + Load32(Board(animations) + 28) + Load32(mixing_boards::kEntrySizes + 4) * which;
    }
    // Sends a weight to one of its goals, beginning where it is now
    enum Goal : uint32_t
    {
        kNothing = 1,
        kAll = 3,
    };
    void BeginWeight(uint32_t weight, Goal goal)
    {
        Store16(weight + 2, Load16(weight));
        Store16(weight + 4, 0);
        Store16(weight + 6, 0);
        Store8(weight + 9, goal);
        Store16(weight, Load16(mixing_boards::kWeightGoals + goal * 2));
    }
    // Is a weight still on its way?
    bool IsOnItsWay(uint32_t weight) { return Load8(weight + 9) != 0 && Short(weight + 6) > 0; }
    // Does an animation channel play something?
    bool Plays(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < 0x8000; }
    // The main animation begins at its first picture
    void Restart(uint32_t animations)
    {
        StoreFloat(animations + 104, Real(kZero));
        Store16(animations + 114, 0);
        StoreFloat(animations + 108, Real(kZero));
    }

    // Parts of how a Scarab's leg gives way {how fast it goes down, +4 the kind of that, +8 how fast up, +12 the kind, +16 how long it
    // stays down (for each number of players), +32 how fast the animation is, +72 its name, +76 and +80 names of overlays, +84 and +88 how
    // strong}
    constexpr uint32_t kBuckles = 808, kBuckleSize = 92;
    constexpr uint32_t kGiantBits = 13756, kGiantLeg = 13808, kGiantPhase = 13810;  // in a giant's data
    // Shows an animation on top of the main one, if it isn't already there
    bool ShowsOverlay(PPCContext& ctx, uint8_t* base, uint32_t overlay)
    {
        return Plays(overlay) && True(Call(ctx, base, animation_state_holds, overlay));
    }
}

// Lets a character begin to fly.
//   In:  r3 the unit's handle
//   Out: r3 = 1
H3_REPLACE_INT(8238A708, motor_flying_enter, {
    constexpr uint32_t kFlies = 2;
    const uint32_t unit = ctx.r3.u32, state = ListIn(Data(ctx, unit), 358);
    GuestFrame frame(ctx, base, 16);
    // Begin with nothing in the state of this task
    StoreFloat(state + 16, Real(kZero));
    Store16(state + 8, 0);
    Store16(state + 4, 0);
    Store8(state + 10, 0);
    Call(ctx, base, character_movement_set_way, Data(ctx, unit) + 1216, kFlies);
    return 1;
})

// Lets a character begin to climb.
//   In:  r3 the unit's handle
//   Out: r3 = 1
H3_REPLACE_INT(8238C148, motor_climb_enter, {
    constexpr uint32_t kWalks = 1;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    GuestFrame frame(ctx, base, 16);
    // Begin with nothing in the state of this task
    Store16(state + 8, 0);
    Store16(state + 4, 0);
    Store8(state + 12, 0);
    Store8(state + 13, 0);
    Store16(state + 10, 0);
    Copy(state + 16, kZeroVector, 12);
    // +1218 is the way of moving. A climbing character uses that of walking (1)
    if (Load8(data + 1218) != kWalks)
        Call(ctx, base, character_movement_set_way, Data(ctx, unit) + 1216, kWalks);
    return 1;
})

// Turns a climbing character: at once while it moves; while it hangs still, it begins a turning step when it looks too far to the side.
//   In:  r3 the unit's handle; r4 what it does {.., +4 is changed to 15 or 16, a step to the left or the right}. In its data: +96 forward,
//        +108 up (away from the wall), +400 where it looks
//   Out: r3 = 1, or 0 if it has another way of moving
// (name unconfirmed)
H3_REPLACE_INT(8238C1F8, biped_update_climbing_turn, {
    constexpr uint32_t kBehind = 0x82000A50, kUsualLimit = 0x82028BEC;  // -0.9; 0.99
    const uint32_t does = ctx.r4.u32, data = Data(ctx, ctx.r3.u32), kind = Load8(data + 1218), forward = data + 96, up = data + 108;
    const uint32_t state = ListIn(data, 358), animations = ListIn(data, 336), tag = TagData(Load32(data));
    // +1218 is the way of moving; 3, 5 and 6 don't climb
    if (kind == 3)
        return 0;
    if (kind == 6 || kind == 5)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t next = frame.Address(0), side = frame.Address(16);
    const double zero = Real(kZero);
    // Where does it look, flat on the wall?
    const Vector u = ReadVector(up);
    WriteVector(next, Cross(Cross(u, ReadVector(data + 400)), u));
    Call(ctx, base, vector3d_normalize, next);
    if (ctx.f1.f64 == zero)
        Copy(next, forward, 12);
    const Vector look = ReadVector(next), f = ReadVector(forward);
    // How far is a direction from there? Positive on the left side
    const auto Off = [&](const Vector& w) {
        const double x = Single(w.z * look.y - Single(w.y * look.z)), y = Single(w.x * look.z - Single(w.z * look.x));
        const double z = Single(w.y * look.x - Single(w.x * look.y));
        return Single(u.x * x + Single(u.z * z + Single(u.y * y)));
    };
    bool turnsRight = Off(f) > zero;
    const double same = Single(look.x * f.x + Single(f.z * look.z + Single(f.y * look.y)));
    if (same < Real(kBehind))
    {
        // Nearly behind it: go on to the same side as before
        const uint32_t playing = Load32(animations + 144);
        turnsRight = playing == names::kTurnRight ? true : playing == names::kTurnLeft ? false : turnsRight;
    }
    // While it hangs still, only a step can turn it: when it looks too far to the side, and if there are such animations
    const int32_t moves = Byte(state + 12);
    if (moves != 1 && (Load32(tag + 784) & 1) == 0)
    {
        if (moves != 0 || Bit(Load32(data + 372), 11))
            return 1;
        const double limit = (Load32(data + 392) & 8) != 0 ? Real(kUsualLimit) : Single(Real(tag + 876) + Real(kAlmostNothing));
        if (!(same > limit) && !Bit(Load32(tag + 248), 20))
            Store32(does + 4, turnsRight ? names::kTurnRight : names::kTurnLeft);
        return 1;
    }
    // Turn it around "up", but not further than to where it looks
    Copy(next, forward, 12);
    const double angle = Single(TickSeconds(ctx) * Real(tag + 780));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = turnsRight ? -sine : sine;
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, next, up);
    const double off = Off(ReadVector(next));
    // Too far? Then exactly to where it looks
    if (turnsRight ? off < zero : off > zero)
    {
        WriteVector(side, Cross(u, look));
        Call(ctx, base, vector3d_normalize, side);
        if (ctx.f1.f64 > zero)
            WriteVector(next, Cross(ReadVector(side), u));
        Call(ctx, base, vector3d_normalize, next);
    }
    Copy(forward, next, 12);
    return 1;
})

// Finds out how a character must fly to leap to a place: slowly if that works, else a bit faster.
//   In:  r3 the unit's handle; r4 where to; r5 how it will look there; r7 where to put the direction, or 0; r8 where to put the speed, or 0
//   Out: r3 = 1 if it can get there
// (name unconfirmed)
H3_REPLACE_INT(8238CDD8, unit_plan_leap, {
    constexpr uint32_t kStraightDown = 0x8279DF94;  // 1.57
    const uint32_t unit = ctx.r3.u32, to = ctx.r4.u32, look = ctx.r5.u32, wayOut = ctx.r7.u32, speedOut = ctx.r8.u32;
    const uint32_t data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t most = frame.Address(48), speed = frame.Address(52), angle = frame.Address(56), spare = frame.Address(60);
    const uint32_t from = frame.Address(64), target = frame.Address(80), way = frame.Address(96);
    const double high = Real(tag + 920);  // how high its middle is
    Call(ctx, base, biped_get_gravity_scale);
    const double falls = ctx.f1.f64;
    double fast;
    // How fast may it be? Players have it in the tag, others in their character's
    if (const uint32_t actor = Load32(data + 364); actor == kNone)
        fast = Real(tag + 792);
    else
    {
        Call(ctx, base, actor_jump_distance_get, actor, 0u);
        fast = ctx.f1.f64;
    }
    ctx.f1.f64 = fast;
    Call(ctx, base, object_get_origin, unit, from);
    const Vector there = ReadVector(look);
    WriteVector(target, Ahead(ReadVector(to), there, high));
    WriteVector(from, Ahead(ReadVector(from), ReadVector(data + 108), high));
    StoreFloat(most, there.z < -Real(kStraightDown) ? Real(kZero) : Real(tag + 1196));
    const auto Try = [&](double speedNow, uint32_t angleOut, uint32_t mostAt) {
        Store32(frame.Address(4), way);  // the ninth to the fourteenth value, which have no registers
        Store32(frame.Address(12), speed);
        Store32(frame.Address(20), spare);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(36), 0);
        Store32(frame.Address(44), 0);
        ctx.f1.f64 = speedNow;
        ctx.f2.f64 = falls;
        return True(Call(ctx, base, aim_with_gravity, ctx.r3.u32, ctx.r4.u32, from, target, angleOut, mostAt, 0u, 0u));
    };
    // First as fast as usual; then once more with a bit more than was found out
    if (!Try(fast, angle, most) && !Try(Single(Real(angle) + Real(kTenth)), 0u, 0u))
        return 0;
    if (wayOut != 0)
        Copy(wayOut, way, 12);
    if (speedOut != 0)
        StoreFloat(speedOut, Real(speed));
    return 1;
})

// While a character jumps over something: chooses the animation, and makes it look along the way that its feet make.
//   In:  r3 the unit's handle; r4 where to put the animation {way of moving, +4 name, .., +12 and +16 an overlay, +20 how much of it to the
//        side, +24 forward}. State {.., +116 and +168 where it begins and ends (matrices), +220 how far it is, from 0 to 1, .., +237 1: all
//        this is known}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8238DAF8, biped_choose_leap_animation, {
    constexpr uint32_t kActivity = 188, kLeaps = 869, kLeans = 870, kKind = 12;
    constexpr uint32_t kPower = 0x82058908, kPowerUp = 0x82000C68, kSquare = 0x82001258, kMost = 0x82022DB8;  // 0.33; 3; 2; 0.4
    const uint32_t unit = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, unit), state = ListIn(data, 358);
    if (Load8(state + 237) == 0)
        return unit;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t way = frame.Address(0), first = frame.Address(16), last = frame.Address(80);
    const double one = Real(kOne), zero = Real(kZero), half = Real(kHalf), two = Real(kTwo);
    Call(ctx, base, object_get_world_matrix, unit, first);
    Store32(out, kActivity);
    Store32(out + 4, kLeaps);
    Store32(out + 16, kKind);
    Store32(out + 12, kLeans);
    // -1 at the beginning, 0 at the highest place, 1 at the end
    const auto Where = [&] { return Single(Single(Real(state + 220) - half) * two); };
    const double tips = ClampToUnit(Single(Power(ctx, base, Single(one - std::fabs(Where())), kPower) * Real(kMost)));
    const double lands = ClampToUnit(Single(Power(ctx, base, ClampToUnit(Where()), kPowerUp) * half));
    StoreFloat(out + 24, lands);
    const Vector up = ReadVector(first + 28);
    StoreFloat(out + 20, Single(Single(one - lands) * tips));
    const double high = Real(TagData(Load32(data)) + 920);
    const Vector top = Ahead(ReadVector(first + 40), up, high);
    Call(ctx, base, memory_copy, first, state + 116, 52u);
    Call(ctx, base, memory_copy, last, state + 168, 52u);
    // Its feet at the beginning or at the end, seen from its middle now
    const double low = -high;
    const uint32_t end = Real(state + 220) < half ? first : last;
    const Vector feet = Ahead(ReadVector(end + 40), ReadVector(end + 28), low);
    WriteVector(way, {Single(feet.x - top.x), Single(feet.y - top.y), Single(feet.z - top.z)});
    Call(ctx, base, vector3d_normalize, way);
    double near = one;
    if (high > Real(kAlmostNothing))
        near = Single(Clamp(ctx.f1.f64, zero, high) / high);
    for (const uint32_t looks : {412u, 424u, 448u, 460u})
        Copy(data + looks, way, 12);
    Copy(data + 400, data + 96, 12);
    // How much its aim goes there
    const double much = ClampToUnit(Single(Power(ctx, base, std::fabs(Where()), kSquare) * near));
    const uint32_t animations = ListIn(data, 336), aim = Weight(animations, mixing_boards::kAimOn);
    BeginWeight(Weight(animations, mixing_boards::kWeaponDown), kNothing);
    ctx.f1.f64 = much;
    return Call(ctx, base, animation_cursor_set_fraction, aim);
})

// Closes a vehicle (or what opens and closes on it), and what hangs on it too.
//   In:  r3 the vehicle's handle; r4 how {.., +1 a byte for the animation, +8 the way of moving, +12 1: at once, +13 1: play it}
//   Out: r3 = 1 if it is closed, 2 if that goes on, 0 if it can't
H3_REPLACE_INT(8238F258, motor_task_vehicle_close_begin, {
    constexpr uint32_t kClosed = 97, kTask = 24;
    const uint32_t vehicle = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, vehicle), state = ListIn(data, 358);
    // +8 of the state is 1 as soon as it is closed
    if (Load16(state + 8) == 1)
        return 1;
    GuestFrame frame(ctx, base, 80);
    if (!True(Call(ctx, base, unit_begin_action_with_riders, vehicle, kTask, Load32(how + 8), kClosed, uint32_t(Load8(how + 1)))))
        return 0;
    // Slowly: the animation plays, and later the task looks whether it is over
    if (Load8(how + 12) != 1)
    {
        const uint32_t plays = Load8(how + 13) == 1 ? 1 : 0;
        Call(ctx, base, linked_flag_set, ListIn(data, 336), plays);
        Store16(state + 8, plays);
        return 2;
    }
    // Go to the end of the animation at once
    const auto Finish = [&](uint32_t object) {
        const uint32_t objectData = Data(ctx, object);
        if (Load16(objectData + 336) == 0xFFFF)
            return;
        if (const uint32_t animations = ListIn(objectData, 336); Load32(animations + 144) == kClosed)
            Call(ctx, base, animations_restart, animations);
    };
    // The same for each thing that hangs on it
    if (vehicle != kNone)
        Finish(vehicle);
    for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
        Finish(child);
    Store16(state + 8, 1);
    return 1;
})

// Turns a vehicle over that lies on its back or its side, because a player pushed it.
//   In:  r3 the vehicle's handle {.., +1096 bits (5: it is being turned over), +1100 to which side (1 to 4), +1101 for how many ticks so
//        far}
//   Out: r3 = 1 while it is turned
// (name unconfirmed)
H3_REPLACE_INT(8238F9E0, vehicle_update_turning_over, {
    constexpr uint32_t kTurnsOver = 0x20, kUpright = 0x820265BC, kFaster = 0x82000ABC;  // the last ones: 0.9; -2
    constexpr uint32_t kOneWay = 0x82058900, kOtherWay = 0x820588F8;                    // -0.3; 0.3
    const uint32_t vehicle = ctx.r3.u32, data = Data(ctx, vehicle), tag = TagData(Load32(data)), side = Load8(data + 1100);
    ppc::FlushModeOff flushModeOff(ctx);
    if ((Load16(data + 1096) & kTurnsOver) == 0 || side == 0 || int32_t(Load8(data + 1101)) >= ToTicks(ctx, Real(kTwo)) ||
        Real(data + 116) > Real(kUpright))
    {
        Store8(data + 1101, 0);
        Store8(data + 1100, 0);
        Store16(data + 1096, Load16(data + 1096) & ~kTurnsOver);
        return 0;
    }
    GuestFrame frame(ctx, base, 224);
    const uint32_t direction = frame.Address(0), torque = frame.Address(16), away = frame.Address(32), place = frame.Address(48);
    const uint32_t push = frame.Address(64);
    const uint32_t physics = BodyData(Load32(data + 160));
    const int32_t part = Byte(physics + 12);
    if (part >= 0 && part < int32_t(Load32(physics + 36)) && int16_t(part) != -1)
    {
        const double zero = Real(kZero), way = Single(ppc::LoadDouble(side == 2 || side == 4 ? kOtherWay : kOneWay));
        const Vector f = ReadVector(data + 96), u = ReadVector(data + 108);
        Vector axis = side == 4 || side == 3 ? Cross(f, u) : f;
        // The faster, the more it lies on its back
        const double tick = TickSeconds(ctx), fast = Clamp(Single(Single(u.z / tick) * Real(kFaster)), Real(tag + 1004), Real(tag + 1008));
        const double strength = Single(fast * way);
        if (side == 2 || side == 1)
        {
            const Vector across = Cross(f, u);
            axis = Ahead(axis, across, -f.z);
        }
        // Where is the middle of all its parts?
        Copy(torque, kZeroVector, 12);
        double mass = zero;
        Vector middle = ReadVector(torque);
        for (int32_t i = 0; i < int32_t(Load32(physics + 36)); ++i)
        {
            Call(ctx, base, physics_body_get_mass, physics, i);
            const int64_t wholeMass = ppc::Fctiwz(ctx.f1.f64);
            const double ofPart = Single(double(wholeMass));
            Store64(torque, uint64_t(wholeMass));  // the original leaves it here; it only counts if nobody writes there later
            Call(ctx, base, body_get_center, physics, i, place);
            mass = Single(ofPart + mass);
            middle = Ahead(middle, ReadVector(place), ofPart);
        }
        const double scale = Single(Real(kOne) / mass);
        middle = {Single(middle.x * scale), Single(middle.y * scale), Single(middle.z * scale)};
        const Vector wanted = {Single(axis.x * strength), Single(axis.y * strength), Single(axis.z * strength)};
        for (int32_t i = 0; i < int32_t(Load32(physics + 36)); ++i)
        {
            Call(ctx, base, physics_body_part_get_angular_velocity, physics, i, place);
            Call(ctx, base, physics_body_part_get_velocity, ctx.r3.u32, ctx.r4.u32, torque);
            WriteVector(place, wanted);
            Call(ctx, base, body_get_center, ctx.r3.u32, ctx.r4.u32, push);
            const Vector p = ReadVector(push);
            WriteVector(away, {Single(p.x - middle.x), Single(p.y - middle.y), Single(p.z - middle.z)});
            Copy(direction, away, 12);
            Call(ctx, base, vector3d_normalize, direction);
            const double far = ctx.f1.f64;
            if (far != zero)
            {
                // Parts far from the middle must also move around it
                const Vector d = ReadVector(direction), c = Cross(axis, d);
                const double much = Single(far * strength);
                WriteVector(torque, {Single(c.x * much), Single(c.y * much), Single(c.z * much)});
            }
            if (Call(ctx, base, vehicle_get_physics_type, vehicle) == 0)
            {
                // One of this kind only goes forward and back
                const Vector now = ReadVector(data + 96), t = ReadVector(torque);
                const double along = Single(now.x * t.x + Single(now.z * t.z + Single(now.y * t.y)));
                WriteVector(torque, {Single(along * now.x), Single(now.y * along), Single(now.z * along)});
            }
            Call(ctx, base, body_part_push, physics, i, place);
            Call(ctx, base, body_part_set_speed, physics, i, torque);
        }
    }
    Store8(data + 1101, Load8(data + 1101) + 1);
    return 1;
})

// Moves the springs of a vehicle: looks how far each wheel is from the ground, and lets the vehicle rattle when they are pressed fast.
//   In:  r3 the vehicle's handle; r4 1: smoothly and with sound, 0: at once. In its data: +1212 how far each spring should be out, +1244
//        how far it is
//   Out: r3 = 1 if it rattled
// (name unconfirmed)
H3_REPLACE_INT(8238FEB0, vehicle_update_springs, {
    constexpr uint32_t kSmooth = 64, kSpringSize = 76, kLoudness = 0x82058BAC;  // a bit; +1096; 1.67
    const uint32_t vehicle = ctx.r3.u32, isSmooth = ctx.r4.u32, data = Data(ctx, vehicle), tag = TagData(Load32(data));
    const uint32_t animations = ListIn(data, 336);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 416);
    uint32_t rattles = 0;
    if ((Load32(tag + 904) & 1) == 0)
    {
        // Goes through the animations of its parts {the name of the place, +4 the name of the part, +8 how far the wheel hangs down, +12
        // and +16 from where to where the spring goes, +20 to +28 the same if the part is broken, +32 which}
        const uint32_t search = frame.Address(0), line = frame.Address(48), marker = frame.Address(112), parts = ListIn(data, 320);
        const double zero = Real(kZero), one = Real(kOne);
        Store32(search, kNone);
        for (uint32_t i = 8; i <= 16; i += 4)
            StoreFloat(search + i, zero);
        Store32(search + 32, kNone);
        for (uint32_t i = 36; i <= 42; i += 2)
            Store16(search + i, 0xFFFF);
        // The animations that show how a spring is pressed say how far each wheel can go
        const auto Next = [&] { return True(Call(ctx, base, animation_graph_iterator_next, animations, search)); };
        const auto ToByte = [&](double value) {
            ctx.f1.f64 = zero;
            ctx.f2.f64 = one;
            ctx.f3.f64 = value;
            return Call(ctx, base, real_to_byte_floor) & 0xFF;
        };
        double most = zero;
        bool changes = false;
        while (Next())
        {
            const uint32_t which = Load32(search + 32), name = Load32(search), now = Load8(data + 1244 + which);
            const double was = now == 255 ? one : Single(Single(double(now)) * Real(kByteToUnit));
            if (int16_t(Call(ctx, base, object_markers_get, vehicle, name, marker, 1u, 0u)) != 1 || name == 0)
                continue;
            // Is the part that holds it broken?
            const auto IsBroken = [&] {
                const int32_t count = int32_t(Load32(tag + 976));
                for (int32_t i = 0; i < count; ++i)
                {
                    const uint32_t spring = Load32(tag + 980) + uint32_t(i) * kSpringSize;
                    if (Load32(spring + 68) == Load32(search + 4) && Load32(spring + 72) != kNone)
                        return Byte(parts + Load32(spring + 72) * 8 + 1) >= Short(spring + 66);
                }
                return false;
            };
            const uint32_t values = search + (IsBroken() ? 20 : 8);
            const double down = Real(values), last = Real(values + 8), first = Real(values + 4);
            // A line from the axle down to where the wheel ends {the place, the way, .., +24 how far it got}
            const Vector up = ReadVector(data + 108), place = ReadVector(marker + 96);
            const double below = -first;
            WriteVector(line, Ahead(place, up, down));
            WriteVector(line + 12, {Single(up.x * below), Single(up.y * below), Single(up.z * below)});
            double out = zero;
            // Is there ground? The body's own search is asked first, and else the level
            if (Load16(marker) == 0)
            {
                bool hits = false;
                if (const uint32_t body = Load32(data + 160); body != kNone)
                    if (const uint32_t physics = BodyData(body); Bit(Load32(physics + 4), 3) && Load32(physics + 136) != 0)
                        hits = True(Call(ctx, base, line_hits_nearby, Load32(physics + 136), line, kNone));
                if (hits)
                {
                    const double range = Single(first - last);
                    if (!(std::fabs(range) < Real(kAlmostNothing)))
                        out = ClampToUnit(Single(one - Single(Single(Real(line + 24) * first - last) / range)));
                }
                else if (True(Call(ctx, base, place_is_blocked, Whole{Load64(kLineTestCamera)}, line, vehicle, kNone, 0u)))
                    out = one;
                Store8(data + which + 1212, ToByte(out));
            }
            // Note the spring that moved most, for the sound
            if (const double change = Single(out - was); change > most)
                most = change;
            // Smoothly means half of the way at once
            const uint32_t next = ToByte(True(isSmooth) ? Single(Single(out + was) * Real(kHalf)) : out);
            if (Load8(data + 1244 + which) != next)
            {
                changes = true;
                Store8(data + 1244 + which, next);
            }
        }
        if (const uint32_t sound = Load32(tag + 1048); sound != kNone && most > Real(kThird) && True(isSmooth))
        {
            ctx.f1.f64 = ClampToUnit(Single(Single(most - Real(kThird)) * Real(kLoudness)));
            Call(ctx, base, sound_play_impulse, vehicle, sound, kNone, kZeroVector, kForward);
            rattles = 1;
        }
        if (changes)
            Call(ctx, base, object_family_wake, vehicle);
    }
    Store16(data + 1096, True(isSmooth) ? Load16(data + 1096) | kSmooth : Load16(data + 1096) & ~kSmooth);
    return rattles;
})

// Moves a vehicle for one tick: its forces, its springs, its lights and doors, and its animation. One that rests only gets the little that
// it needs.
//   In:  r3 the vehicle's handle
//   Out: r3 = 1 if something happened, so that it can't be put to sleep
H3_REPLACE_INT(82390550, motor_vehicle_move, {
    constexpr uint32_t kHeld = 13, kIsHeldFast = 12, kHasBody = 7, kFloats = 17;        // bits of an object's data +172
    constexpr uint32_t kSteered = 0x200, kNoContact = 0x2000, kContact = 0x4000;  // bits of a body
    constexpr uint32_t kHasPlace = 64, kIsMoved = 4;                              // bits of +1096
    constexpr uint32_t kIsMultiplayer = 2;                          // kinds of games
    constexpr uint32_t kInWater = 539, kDrives = 833, kSpotSize = 172, kSpringSize = 76, kKindOfDriving = 5;
    const uint32_t vehicle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 7248);
    const uint32_t scratch = frame.Address(0), vector = frame.Address(16), does = frame.Address(48), damage = frame.Address(96);
    const uint32_t names = frame.Address(256), wanted = frame.Address(272), matrix = frame.Address(368), control = frame.Address(432);
    const uint32_t contacts = frame.Address(3524);
    const double zero = Real(kZero), one = Real(kOne);
    Call(ctx, base, record36_initialize, does);
    const uint32_t data = Data(ctx, vehicle), tag = TagData(Load32(data)), physicsTag = tag + 904;
    const bool isStill = True(Call(ctx, base, vehicle_get_flag_2, vehicle));
    uint32_t result = 0;

    // Somebody holds it (a crane, a pilot who drops it): does it touch something?
    if (const uint32_t body = Load32(data + 160); Bit(Load32(data + 172), kHeld) && body != kNone)
    {
        const uint32_t physics = BodyData(body), isTight = (Load32(data + 392) & 0x2000) != 0 ||
            Bit(Load32(data + 172), kIsHeldFast) ? 1 : 0;
        Call(ctx, base, object_update_phantoms, physics, isTight);
        const uint32_t object = Load32(physics + 8), bits = Load32(physics + 4), objectData = Data(ctx, object);
        ctx.r3.u64 = object;
        if ((bits & (kSteered | kContact)) != 0)
        {
            if (Bit(Load32(objectData + 172), kFloats))
            {
                if ((bits & kContact) != 0)
                    Call(ctx, base, object_restart_body, object, 1u);
            }
            else if ((bits & kNoContact) != 0 && (bits & kContact) == 0)
                Call(ctx, base, object_restart_body, object, 0u);
        }
        if (isTight != 0)
            result = 1;
    }
    if (!Bit(Load32(data + 172), kIsAsleep))
    {
        result = 1;
        Store32(data + 168, Now(ctx));
    }

    const auto Drive = [&] {
        const uint32_t vehiclePart = data + 1112;
        Call(ctx, base, vehicle_update_steering, vehiclePart, vehicle);
        result |= Call(ctx, base, vehicle_update_turning_over, vehicle) & 0xFF;
        result |= Call(ctx, base, vehicle_pop_wheelie, vehicle) & 0xFF;
        const bool isAsleep = Bit(Load32(data + 172), kIsAsleep);
        const auto MustWake = [&] { return True(Call(ctx, base, vehicle_is_controlled, Data(ctx, vehicle) + 1112, vehicle)); };
        if (isAsleep && !MustWake())
        {
            // It rests: put it down for the last time
            if (const uint32_t body = Load32(data + 160); (Load16(data + 1096) & kHasPlace) != 0 && body != kNone)
                if (const uint32_t physics = BodyData(body); True(Call(ctx, base, animation_get_wanted_place, physicsTag, vector)))
                {
                    Call(ctx, base, object_get_world_matrix, vehicle, matrix);
                    Call(ctx, base, group_set_bounds, physics, matrix, vector);
                    Call(ctx, base, vehicle_update_springs, vehicle, 0u);
                    Restart(ListIn(Data(ctx, vehicle), 336));
                    Call(ctx, base, object_wake, vehicle);
                }
            // Which kind of driving does it have? {ten lists, of which only one isn't empty}
            const uint32_t kinds = TagData(Load32(data)) + 784;
            int32_t kind = 0;
            while (kind < 10 && Load32(kinds + uint32_t(kind) * 12) == 0)
                ++kind;
            if (kind != int32_t(kKindOfDriving))
                Call(ctx, base, vehicle_count_contact_ticks, vehicle, 0u);
            return;
        }
        for (uint32_t i = 0; i < 16; ++i)
            Store16(contacts + i * 236, 0xFFFF);
        if (isAsleep && MustWake())
            Call(ctx, base, object_set_fixed_in_physics, vehicle, 0u);
        Call(ctx, base, object_get_velocities, vehicle, vector, 0u);
        result = 1;
        if (Load8(ListIn(data, 358) + 10) != 0)
        {
            // It may not be steered now
            Copy(data + 496, kZeroVector, 12);
            Call(ctx, base, object_get_orientation, vehicle, data + 400, 0u);
        }
        // Work out its forces {.., +312 how strong each of its spots works, 172 bytes each}
        const uint32_t kind = Call(ctx, base, vehicle_jeep_flag_11, vehiclePart, vehicle);
        if (!True(Call(ctx, base, vehicle_physics_begin, control, ctx.r4.u32, kind)))
            return;
        if ((Load16(data + 1096) & kIsMoved) == 0)
            Call(ctx, base, vehicle_step, vehiclePart, vehicle, control);
        Call(ctx, base, vehicle_make_ground_effects, Data(ctx, vehicle) + 1112, vehicle);
        Call(ctx, base, vehicle_update_springs, vehicle, 1u);
        Call(ctx, base, vehicle_count_contact_ticks, vehicle, control);
        const int32_t count = int32_t(Load32(physicsTag + 60));
        double sum = zero;
        for (int32_t i = 0; i < count; ++i)
            sum = Single(Real(control + 312 + uint32_t(i) * kSpotSize) + sum);
        StoreFloat(data + 1108, count == 0 ? zero : Single(sum / Single(double(count))));
    };

    // One that falls into the deep hurts all who sit in it, if none of them can save it
    const auto HurtRiders = [&] {
        const uint32_t game = TlsSlot(ctx, kGame);
        if (Load8(game + 20) == simulation::kClient || Load32(game + 16) == kIsMultiplayer)
            return;
        if (!True(Call(ctx, base, vehicle_kind_is_on_ground, data + 1112, vehicle)))
            return;
        const bool isSafe = Bit(Load32(data + 372), 9);
        const uint32_t numbers = Load32(Load32(kGameGlobalsTag) + 372);
        Call(ctx, base, object_get_velocities, vehicle, vector, 0u);
        if (isSafe || !(Real(vector + 8) < -Real(numbers + 108)))
            return;
        Call(ctx, base, vehicle_passenger_iterator_new, vector, vehicle);
        while (True(Call(ctx, base, object_passenger_iterator_next, vector)))
            if (Bit(Load32(Data(ctx, Load32(vector + 16)) + 372), 9))
                return;
        Call(ctx, base, vehicle_passenger_iterator_new, vector, vehicle);
        while (True(Call(ctx, base, object_passenger_iterator_next, vector)))
        {
            const uint32_t rider = Load32(vector + 16), riderData = Data(ctx, rider);
            if ((ShiftBit(uint32_t(Byte(riderData + 154))) & 1) == 0 || Bit(Load32(riderData + 276), 8))
                continue;
            Store16(damage + 128, 0xFFFF);
            Call(ctx, base, object_placement_data_initialize, damage, Load32(numbers + 104));
            const uint32_t bits = Load32(damage + 4);
            Store8(damage + 136, 4);
            Store32(damage + 4, bits | 4);
            Call(ctx, base, unit_get_damage_owner, rider, damage + 8);
            Call(ctx, base, object_cause_damage, damage, rider, kNone, kNone, kNone, 0u);
        }
    };

    // Its lights and what else goes on and off slowly
    const auto UpdateLights = [&] {
        constexpr uint32_t kIsOn = 0x00400000;
        const uint32_t bits = (Load32(data + 392) & 1) != 0 ? Load32(data + 372) | kIsOn : Load32(data + 372) & ~kIsOn;
        Store32(data + 372, bits);
        const double now = Real(data + 880);
        if ((bits & kIsOn) != 0)
        {
            if (!(now < one))
                return;
            const double more = Single(TickSeconds(ctx) * Real(tag + 1016) + now);
            StoreFloat(data + 880, more > one ? one : more);
        }
        else
        {
            if (!(now > zero))
                return;
            const double less = Single(-(TickSeconds(ctx) * Real(tag + 1016) - now));
            StoreFloat(data + 880, less > zero ? less : zero);
        }
        result = 1;
    };

    // Does it dive into the water or come out? Then other parts of it must be seen
    const auto UpdateWater = [&] {
        const uint32_t vehiclePart = data + 1112;
        if (!True(Call(ctx, base, vehicle_movement_get_value, vehiclePart, vehicle, kInWater, vector, scratch)))
            return;
        const bool changesPart = True(Call(ctx, base, vehicle_jeep_flag_11, vehiclePart, vehicle)),
            isIn = !(Real(vector) < Real(tag + 1028));
        const uint32_t bits = Load16(data + 1096);
        if (((changesPart ? bits >> 1 : bits) & 1) == (isIn ? 1u : 0u))
            return;
        uint32_t shown = isIn ? kNone : 0;
        if (changesPart)
            for (int32_t i = 0; i < int32_t(Load32(tag + 976)); ++i)
            {
                const uint32_t spring = Load32(tag + 980) + uint32_t(i) * kSpringSize;
                if (Bit(Load32(spring + 4), 4) && Load32(spring + 72) != kNone)
                    shown = uint32_t(int32_t(int16_t(shown & ~ShiftBit(Load32(spring + 72)))));
            }
        Call(ctx, base, object_choose_versions_again, vehicle, kNone, 0u, shown, 0u);
        Store16(data + 1096, (Load16(data + 1096) & ~3u) | (isIn ? (changesPart ? 2 : 1) : 0));
    };

    if (!isStill && Bit(Load32(data + 172), kHasBody))
    {
        if (Load32(data + 16) != kNone)
            Call(ctx, base, object_set_fixed_in_physics, vehicle, 1u);
        else if ((Load32(physicsTag) & 1) == 0)
        {
            Drive();
            HurtRiders();
            UpdateLights();
            UpdateWater();
        }
    }

    // Must it stay awake because its animation goes on?
    bool staysAwake = Load32(data + 16) == kNone && (Load32(data + 160) == kNone || !Bit(Load32(data + 172), kIsAsleep));
    const uint32_t now = Data(ctx, vehicle), animations = ListIn(now, 336);
    if (animations != 0 && True(Call(ctx, base, animation_state_keyframes_enabled, animations)) && (Load16(animations + 128) & 1) == 0 &&
        !True(Call(ctx, base, animation_layers_move_on, animations)))
    {
        const uint32_t again = ListIn(now, 336);
        if ((Load16(again + 128) >> 6 & 1) == 0 || Load32(again + 144) != names::kIdle)
            staysAwake = true;
    }
    if (staysAwake)
    {
        result = 1;
        Call(ctx, base, object_family_wake, vehicle);
    }
    Call(ctx, base, record36_initialize, does);
    Store32(does, kCurrent);
    Store32(does + 4, kDrives);
    Call(ctx, base, record44_reset, wanted);
    Call(ctx, base, record44_reset, wanted + 44);
    Store16(wanted + 88, 0);
    for (uint32_t i = 0; i <= 8; i += 4)
        Store32(vector + i, 0);
    Call(ctx, base, object_write_down_animation, vehicle, does, vector, names);
    Call(ctx, base, unit_begin_task, vehicle, 0u, kNone, names, 1u, uint32_t(Load8(does + 8)));
    return result;
})

// Lets a unit play an animation that a script or a level asked for, and holds it in its place meanwhile.
//   In:  r3 the unit's handle; r4 what {.., +8 the way of moving, +12 the tag with the animations, +16 the animation, +20 1: change to it
//        slowly, +24 who asked for it, or -1, +28 and +29 how, +30 1: first go to +32 and +44, +56 a byte to keep}
//   Out: r3 = 2 if it plays, 0 if not
H3_REPLACE_INT(82390F60, motor_task_unit_custom_animation_play_animation_begin, {
    constexpr uint32_t kTask = 39, kPlays = 17;
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32, animations = Load32(what + 12), animation = Load32(what + 16);
    const uint32_t who = Load32(what + 24);
    const uint32_t how = Load8(what + 28), isSlow = Load8(what + 20);
    if (unit == kNone || animations == kNone)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, unit);
    if (who != kNone && Load16(data + 582) != 0xFFFF)
        Call(ctx, base, unit_start_and_keep_movement, unit, 0u, 0u, 0u, 0u, 0u);  // out of its seat
    const uint32_t isExact = Load8(what + 29) != 0 || Load8(TlsSlot(ctx, tls::kObjectGlobals) + 584) != 0 ? 1 : 0;
    if (Call(ctx, base, unit_play_script_animation, unit, kTask, Load32(what + 8), animations, animation, how, isExact) == 0)
        return 0;
    const uint32_t state = ListIn(data, 358), custom = ListIn(data, 1018);
    // Keep what the end of the animation needs
    Store8(state + 9, Load8(what + 56));
    Copy(state + 12, kZeroVector, 12);
    Call(ctx, base, object_set_always_active, unit, 1u);
    // Go over from the old animation, or begin at once
    if (isSlow != 0)
    {
        ctx.f1.f64 = Real(kBlend);
        Call(ctx, base, object_update_node_functions, unit);
    }
    else
    {
        Restart(ListIn(Data(ctx, unit), 336));
        Call(ctx, base, object_wake, unit);
    }
    const uint32_t bits = Load16(custom);
    // From now on the animation has the unit
    Store32(custom + 44, who);
    Store16(custom, bits | kPlays);
    Store8(state + 8, 0);
    if (who != kNone)
    {
        // Put it into the middle of the level: the animation itself moves it to where it must be
        if (Load32(data + 16) != kNone)
            Call(ctx, base, objects_detach, unit);
        // (1 stands for characters)
        if ((TypeBits(ctx, unit) & 1) != 0)
            Call(ctx, base, unit_begin_usual_movement, unit);
        if (Bit(Load32(data + 172), 7))
            Call(ctx, base, object_remove_bodies_from_world, unit);
        Call(ctx, base, object_move_and_tell, unit, kZeroVector, kForward, kUp, 0u, 0u);
        Call(ctx, base, object_set_velocities_and_wake, unit, kZeroVector, kZeroVector);
        Call(ctx, base, object_wake, unit);
        Call(ctx, base, object_set_frozen, unit, 0u);
        Call(ctx, base, object_set_active, unit);
    }
    else if (Load8(what + 30) != 0 && Load8(ObjectEntry(ctx, unit) + 3) == 0)
        Call(ctx, base, biped_put_upright, unit, what + 32, what + 44);
    // Nothing may push it meanwhile
    Call(ctx, base, object_set_fixed_in_physics, unit, 1u);
    Call(ctx, base, object_place_with_children, unit);
    return 2;
})

// Lets a unit begin with animations that a script or a level asks for.
//   In:  r3 the unit's handle
//   Out: r3 = 1
H3_REPLACE_INT(82391540, motor_custom_animation_enter, {
    const uint32_t unit = ctx.r3.u32, state = ListIn(Data(ctx, unit), 358);
    GuestFrame frame(ctx, base, 16);
    const uint32_t bits = Load16(state + 4);
    Store8(state + 9, 0);
    Store8(state + 8, 0);
    Store16(state + 10, 0);
    // (What bit 2 of the state means isn't known; it is taken away again at the end)
    Store16(state + 4, bits | 4);
    Call(ctx, base, object_restart_body, unit, 0u);
    return 1;
})

// Lets a unit end such an animation: it stands (or lies dead) with its own animations again, and is put where the animation had moved it
// to.
//   In:  r3 the unit's handle
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823915B0, motor_custom_animation_leave, {
    constexpr uint32_t kEnds = 15, kIsHeld = 0x100, kFeet = names::kOriginMarker;  // a reason; a bit; the name of a bone
    constexpr uint32_t kSeat = 4, kGiant = 12, kBones = 52;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t up = frame.Address(16), forward = frame.Address(32), matrix = frame.Address(48), own = frame.Address(112);
    const uint32_t way = frame.Address(168), start = frame.Address(184), hit = frame.Address(208), inverse = frame.Address(304);
    const double zero = Real(kZero), tiny = Real(kAlmostNothing);
    const uint32_t animations = ListIn(data, 336), custom = ListIn(data, 1018), state = ListIn(data, 358);
    // Does the animation move the unit's own place along?
    bool movesPlace = false;
    if (Load16(animations + 10) < 0x8000)
        if (const uint32_t entry = Call(ctx, base, animation_graph_get_animation, TagData(Load32(animations)),
            Load32(animations + 8)); entry != 0) movesPlace = (Load16(entry + 22) >> 1 & 1) != 0;
    // Whatever else it does ends as well
    Call(ctx, base, motor_stop_slots, unit, kEnds, 0u);
    Store16(state + 4, Load16(state + 4) & ~4u);
    Call(ctx, base, object_restart_body, unit, 0u);
    const uint32_t bits = Load16(custom);
    // No such animation has it (bit 4 of kPlays)
    if (!Bit(bits, 4))
        return ctx.r3.u32;
    const uint32_t who = Load32(custom + 44);
    // Take away the bits that were set at the beginning
    Store16(custom, bits & 64495);
    Store32(custom + 44, kNone);
    Call(ctx, base, object_set_always_active, unit, 0u);
    // It died during the animation, or the animation was its death
    const bool dies = Load8(data + 154) == 0 && Load8(state + 9) != 0;
    if (dies)
        Call(ctx, base, object_set_display_part, unit, 1u);

    // Its own animations again
    {
        const uint32_t now = Data(ctx, unit), list = ListIn(now, 336), model = Load32(TagData(Load32(now)) + 64);
        const uint32_t usual = Load32(TagData(model) + 44);
        if (Load32(list + 124) != usual)
        {
            Call(ctx, base, animations_choose_set, list, usual, model, 1u);
            Store32(list + 136, kNone);
            Store32(list + 140, kNone);
            Call(ctx, base, biped_reset_motor, unit);
        }
    }
    const uint32_t later = Data(ctx, unit);
    const bool hasTwo = Load8(later + 602) != 255 && Load8(later + 603) != 255;
    const auto WeaponTag = [&](uint32_t hand) -> uint32_t {
        const int32_t slot = Byte(data + 602 + hand);
        const uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
        return weapon == kNone ? 0 : TagData(Load32(Data(ctx, weapon)));
    };
    uint32_t weaponClass = kCurrent, weaponName = kCurrent;
    if (const uint32_t tag = WeaponTag(0); tag != 0)
    {
        weaponClass = hasTwo ? names::kDual : Load32(tag + 1020);
        weaponName = Load32(tag + 1024);
    }
    uint32_t stands = names::kCombat, animation = names::kAirborneDead;
    if (!dies)
    {
        animation = names::kIdle;
        stands = True(Call(ctx, base, object_animation_exists, unit, kPatrol, weaponClass, weaponName, names::kIdle)) ? kPatrol
            : names::kCombat;
    }
    Store16(animations + 128, Load16(animations + 128) & ~1u);

    // Puts the unit where its feet are now, and keeps its bones where they are
    const auto GoToFeet = [&](int32_t bone) {
        const uint32_t bones = ListIn(Data(ctx, unit), 316) + uint32_t(int32_t(int16_t(bone))) * kBones;
        Call(ctx, base, matrix4x3_from_point_and_axes, matrix, bones + 40, bones + 4, kUp);
        // A line from a bit above the feet down, as long as the unit is large
        const double large = Real(data + 44), above = Single(large * Real(kTenth)), aside = Single(above * zero);
        StoreFloat(start + 8, Single(above + Real(matrix + 48)));
        StoreFloat(start, Single(aside + Real(matrix + 40)));
        StoreFloat(start + 4, Single(aside + Real(matrix + 44)));
        Store16(hit + 32, 0xFFFF);
        StoreFloat(way + 8, -large);
        StoreFloat(way, Single(-large * zero));
        StoreFloat(way + 4, Single(-large * zero));
        if (True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestLevelOnly)}, 0u, start, way, unit, kNone, kNone, hit)))
            Copy(matrix + 40, hit + 8, 12);
        Copy(forward, matrix + 4, 12);
        Copy(up, matrix + 28, 12);
        Call(ctx, base, vector3d_normalize, forward);
        Call(ctx, base, vector3d_normalize, up);
        Call(ctx, base, object_get_world_matrix, unit, own);
        const auto IsNear = [&](uint32_t a, uint32_t b) {
            const Vector p = ReadVector(a), q = ReadVector(b);
            return std::fabs(Single(p.x - q.x)) < tiny && std::fabs(Single(p.y - q.y)) < tiny && std::fabs(Single(p.z - q.z)) < tiny;
        };
        if (IsNear(own + 40, matrix + 40) && IsNear(own + 4, forward) && IsNear(own + 28, up))
            return;
        Call(ctx, base, object_move_and_tell, unit, matrix + 40, matrix + 4, matrix + 28, 0u, 0u);
        const uint32_t now = Data(ctx, unit);
        if (Load16(now + 312) == 0xFFFF)
            return;
        const uint32_t last = ListIn(now, 312), before = ListIn(now, 308);
        const auto MoveBones = [&](uint32_t by) {
            Call(ctx, base, matrix4x3_to_orientation, by, matrix);
            Call(ctx, base, placement_multiply, matrix, last, last);
            Call(ctx, base, placement_multiply, matrix, before, before);
        };
        if (!movesPlace)
            MoveBones(own);
        Call(ctx, base, matrix4x3_from_forward_and_up, own, data + 96, data + 108);
        Copy(own + 40, data + 84, 12);
        Call(ctx, base, matrix4x3_inverse, own, inverse);
        MoveBones(inverse);
    };
    // The same if it has no such bone: its first bone then says where it is
    const auto GoToRoot = [&] {
        Restart(ListIn(Data(ctx, unit), 336));
        Call(ctx, base, object_wake, unit);
        const uint32_t render = Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 12);
        const uint32_t renderData = render == kNone ? 0 : TagData(render);
        const uint32_t bones = ListIn(Data(ctx, unit), 316);
        if (renderData != 0)
            Call(ctx, base, matrix4x3_multiply, bones, Load32(renderData + 52) + 40, own);
        else
            Call(ctx, base, memory_copy, own, bones, 52u);
        Store32(data + 172, Load32(data + 172) & ~kIsHeld);
        if (Load32(data + 16) != kNone)
            return;
        Call(ctx, base, object_move_and_tell, unit, own + 40, own + 4, own + 28, 0u, 0u);
        Call(ctx, base, object_set_velocities_and_wake, unit, kZeroVector, kZeroVector);
        Call(ctx, base, object_wake_physics, unit);
    };
    // In a seat it sits on; otherwise it needs an animation, and has to stand on the ground
    if (Load8(data + 154) == 0 && Load8(data + 1218) == kSeat)
        Call(ctx, base, unit_begin_moving_animation, unit, stands, weaponClass, weaponName, animation);
    else
    {
        Store8(frame.Address(7), 1);  // the ninth value, which has no register
        ctx.f1.f64 = zero;
        Call(ctx, base, unit_request_animation, unit, stands, weaponClass, weaponName, animation, 0u, 2u, 31u);
        const uint32_t graph = TagData(Load32(animations + 124));
        int32_t bone = -1;
        for (int32_t i = 0; bone == -1 && i < int32_t(Load32(graph + 20)); ++i)
            if (Load32(Load32(graph + 24) + uint32_t(i) * 32) == kFeet)
                bone = i;
        if (bone != -1)
            GoToFeet(bone);
        else if (who != kNone)
            GoToRoot();
        if (Load8(data + 154) == kGiant)
            Call(ctx, base, unit_update_moving_animation, unit, 0u);
    }
    if (const uint32_t tag = WeaponTag(1); tag != 0)
        Call(ctx, base, unit_change_seat_animation, unit, hasTwo ? names::kDual : Load32(tag + 1020), Load32(tag + 1024), 0u);
    if (dies)
    {
        Call(ctx, base, object_set_display_part, unit, 0u);
        Call(ctx, base, object_set_velocities_and_wake, unit, state + 12, 0u);
        Restart(ListIn(Data(ctx, unit), 336));
        Call(ctx, base, object_wake, unit);
    }
    return ctx.r3.u32;
})

// Lets a Scarab whose leg was hurt go down on its knees, stay there for a while, and stand up again.
//   In:  r3 the giant's handle; r4 what it does {.., +4 a way of moving}. In its data: +13764 to +13772 how far and how fast it goes down,
//        +13780 how long it still stays, +13808 which leg (2: it is destroyed), +13810 the phase: 0 it begins, 1 goes down, 2 is down, 3
//        stands up, 4 it stays there
//   Out: r3 = 1 while that goes on
// (name unconfirmed)
H3_REPLACE_INT(82393B70, giant_update_buckling, {
    constexpr uint32_t kIsDestroyed = 2, kKeepsShowing = 0x401F;
    const uint32_t giant = ctx.r3.u32, does = ctx.r4.u32, data = Data(ctx, giant);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t scratch = frame.Address(0);
    const double zero = Real(kZero), one = Real(kOne), tiny = Real(kAlmostNothing);
    uint32_t result = 0;
    if (Bit(Load32(data + kGiantBits), 3) && Load16(data + kGiantLeg) != kIsDestroyed)
    {
        // Another leg was hurt: begin again
        Store32(data + kGiantBits, Load32(data + kGiantBits) & ~2u);
        Store16(data + kGiantPhase, 0);
        if (!True(Call(ctx, base, biped_request_leap, giant, does)))
            Call(ctx, base, biped_end_leap, giant, does);
        ctx.f1.f64 = Real(kHalf);
        Call(ctx, base, object_update_node_functions, giant);
        result = 1;
    }
    const uint32_t now = Data(ctx, giant), animations = ListIn(data, 336);
    const uint32_t leg = Load32(TagData(Load32(now)) + kBuckles) + uint32_t(Short(now + kGiantLeg)) * kBuckleSize;
    if (leg == 0)
        return result;
    const bool isPlayed = !(std::fabs(Real(leg + 32)) < tiny);  // or else the weight moves it
    // Not in that animation at the moment
    if (Load32(animations + 144) != Load32(leg + 72))
        return result;
    // The more players, the shorter it stays down
    const uint32_t game = TlsSlot(ctx, kGame);
    const int32_t players = Load32(game + 16) == 1 ? Short(game + 332) : 1, number = players <= 0 ? 0 : players >= 3 ? 3 : players;
    // {how long it goes down, .., +8 how long up, .., +16 how long it stays down, for 0 to 3 players}
    const double goesDown = Real(leg), goesUp = Real(leg + 8), stays = Real(leg + uint32_t(number + 4) * 4);
    const uint32_t weight = Weight(animations, mixing_boards::kBuckle);
    Store32(does + 4, kCurrent);
    const auto MoveOn = [&](uint32_t isNew) { Call(ctx, base, giant_buckle_set_animation, giant, data, weight, animations, isNew); };
    const auto SetWeight = [&](uint32_t which, double value) {
        ctx.f1.f64 = value;
        Call(ctx, base, animation_cursor_set_fraction, which);
    };
    const auto SendWeight = [&](uint32_t which, double seconds, uint32_t goal, uint32_t kind) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, smooth_number_set_goal, which, goal, kind);
    };
    const auto GetWeight = [&] {
        Store16(scratch, Load16(weight));
        Call(ctx, base, short_to_real_scaled, scratch);
        return ctx.f1.f64;
    };
    // Shows sparks and smoke, or whatever its second animation is
    const auto Show = [&](uint32_t name, uint32_t strengthAt, double seconds) {
        const uint32_t overlay = Overlay(animations, mixing_boards::kBuckleAnimation);
        if (!ShowsOverlay(ctx, base, overlay) || Load32(overlay + 4) != name)
            Call(ctx, base, animation_manager_start_named, animations, overlay, kCurrent, kCurrent, name, kKeepsShowing);
        const uint32_t shown = Weight(animations, mixing_boards::kBuckleOverlay);
        BeginWeight(shown, kAll);
        SendWeight(shown, seconds, 1, 3);
        SetWeight(Weight(animations, mixing_boards::kBuckleOverlay + 1), Real(strengthAt));
    };
    const auto Hide = [&] { Call(ctx, base, animation_state_initialize, Overlay(animations, mixing_boards::kBuckleAnimation)); };

    const int32_t phase = Short(data + kGiantPhase);
    // 0: begin. The animation has a weight: 0 it stands, 1 it is down
    if (phase == 0)
    {
        Store16(data + kGiantPhase, 1);
        Call(ctx, base, biped_plan_fitted_leap, giant);
        BeginWeight(weight, kNothing);
        if (const double begins = Real(data + 13764); !(std::fabs(begins) < tiny))
            SetWeight(weight, begins);
        if (!isPlayed)
            SendWeight(weight, goesDown, 3, Load32(leg + 4));
        const uint32_t name = Load32(leg + 76);
        if (name == kNone || Real(leg + 84) == zero)
            return 1;
        Show(name, leg + 84, goesDown);
        MoveOn(1);
        return 1;
    }
    // 1: it goes down
    if (phase == 1)
    {
        const bool isDown = isPlayed ? std::fabs(Single(GetWeight() - one)) < tiny : !IsOnItsWay(weight);
        if (!isDown)
        {
            // It falls faster and faster
            if (isPlayed)
            {
                const double tick = TickSeconds(ctx), was = GetWeight(), fast = Real(data + 13768);
                StoreFloat(data + 13768, Single(Real(data + 13772) * tick + fast));
                SetWeight(weight, ClampToUnit(Single(fast * tick + was)));
            }
            MoveOn(0);
            return 1;
        }
        Store16(data + kGiantPhase, 2);
        StoreFloat(data + 13780, stays);
        MoveOn(0);
        const uint32_t name = Load32(leg + 80);
        if (name == kNone || Real(leg + 88) == zero)
            Hide();
        else
            Show(name, leg + 88, stays);
        return 1;
    }
    // 2: it is down
    if (phase == 2)
    {
        if (IsOnItsWay(weight))
        {
            ctx.f1.f64 = Real(kHalf);
            Call(ctx, base, object_update_node_functions, giant);
        }
        // Destroyed: it won't ever stand up again
        if (Load16(data + kGiantLeg) == kIsDestroyed)
        {
            Store16(data + kGiantPhase, 4);
            Hide();
            return 1;
        }
        // (This bit keeps it down; who sets it isn't known)
        if (Bit(Load32(data + 372), 22))
            return 1;
        const double left = Single(Real(data + 13780) - TickSeconds(ctx));
        StoreFloat(data + 13780, left);
        if (!(left < zero))
            return 1;
        StoreFloat(data + 13780, zero);
        SendWeight(weight, goesUp, 1, Load32(leg + 12));
        Store16(data + kGiantPhase, 3);
        Hide();
        return 1;
    }
    // 3: it stands up
    if (phase == 3)
    {
        if (IsOnItsWay(weight))
            MoveOn(0);
        else
            Call(ctx, base, biped_end_leap, giant, does);
        return 1;
    }
    // 4: it stays there for good
    Store16(animations + 128, Load16(animations + 128) | 1);
    Store32(data + kGiantBits, Load32(data + kGiantBits) | 64);
    return 0;
})

// Chooses what a Scarab does: walk, stand, or go down on its knees because a leg was hurt.
//   In:  r3 the giant's handle; r4 where to put that {.., +4 the way of moving, +12, +16 an overlay, +20 and +24 how much of it, +28 and
//        +32}
//   Out: r3 = 1 if something happened
// (name unconfirmed)
H3_REPLACE_INT(823944E8, giant_choose_animation, {
    constexpr uint32_t kGoesOver = 0x310, kHowItPlays = 0x1F, kKeepsShowing = 0x401F;  // bits of a request for an animation, each not known
    const uint32_t giant = ctx.r3.u32, does = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t walk = frame.Address(0);
    const double zero = Real(kZero);
    Call(ctx, base, record36_initialize, does);
    Store32(does + 4, kCurrent);
    Store32(does + 28, kGoesOver);
    Store32(does + 32, kHowItPlays);
    const uint32_t data = Data(ctx, giant), animations = ListIn(data, 336), tag = TagData(Load32(data));
    const uint32_t speed = Weight(animations, mixing_boards::kGiantSpeed);
    uint32_t result;
    // Does an animation go on that must not be stopped?
    const auto IsBusy = [&] {
        if (Load32(animations + 144) == names::kIdle)
            return false;
        const bool hasEnded = !Plays(animations) || (Load8(animations + 50) >> 1 & 1) != 0;
        if (!hasEnded && !True(Call(ctx, base, animation_state_needs_start, animations)))
            return true;
        return Load16(data + kGiantPhase) != 0;
    };
    // Then only the legs and the knees move on
    if (IsBusy())
    {
        const uint32_t walks = Call(ctx, base, biped_fade_walk_animation, giant),
            buckles = Call(ctx, base, giant_update_buckling, giant, does);
        result = (walks | buckles) & 0xFF;
    }
    else
    {
        Call(ctx, base, record36_initialize, does);
        Store32(does + 28, kGoesOver);
        Store32(does + 32, kHowItPlays);
        Store32(does + 4, names::kIdle);
        // Can it walk now? {the way of moving, +4, +8 an overlay, +12 and +16 how much of it, +20, +24}
        const bool walks = !(Real(data + 13784) > zero) && !True(Call(ctx, base, biped_request_leap, giant, does)) &&
            Load16(data + kGiantPhase) == 0 &&
            True(Call(ctx, base, unit_choose_walk_animations, giant, walk));
        // Pass on both animations for walking, and let the speed go up slowly
        if (walks)
        {
            Copy(does + 20, walk + 12, 16);
            Store32(does + 4, Load32(walk));
            Store32(does + 12, Load32(walk + 4));
            Store32(does + 16, Load32(walk + 8));
            const double seconds = Real(tag + 784);
            ctx.f1.f64 = seconds > Real(kAlmostNothing) ? seconds : Real(kAlmostNothing);
            Call(ctx, base, smooth_number_set_goal, speed, 3u, 0u);
        }
        else
            BeginWeight(speed, kAll);
        result = 1;
    }

    // When a leg was hurt: show that on top of what it does
    const uint32_t now = Data(ctx, giant);
    if ((Load32(now + kGiantBits) & 1) == 0 || Bit(Load32(data + kGiantBits), 2))
        return result;
    const uint32_t overlay = Overlay(animations, mixing_boards::kBuckleAnimation);
    if (ShowsOverlay(ctx, base, overlay))
        return result;
    const uint32_t leg = Load32(TagData(Load32(now)) + kBuckles) + uint32_t(Short(now + kGiantLeg)) * kBuckleSize;
    // Only if that leg has such an animation, and if one could see it
    if (leg == 0 || Load32(leg + 76) == kNone || !(Real(leg + 84) > zero))
        return result;
    if (!True(Call(ctx, base, animation_manager_start_named, animations, overlay, kCurrent, kCurrent, Load32(leg + 76), kKeepsShowing)))
        return result;
    // It ends together with the main animation
    double length = zero;
    if (Plays(animations))
    {
        Call(ctx, base, animation_channel_get_length_seconds, animations);
        length = ctx.f1.f64;
    }
    Call(ctx, base, animation_state_seconds_get, animations);
    const double left = Single(length - ctx.f1.f64);
    const uint32_t shown = Weight(animations, mixing_boards::kBuckleOverlay);
    BeginWeight(shown, kNothing);
    ctx.f1.f64 = left;
    Call(ctx, base, smooth_number_set_goal, shown, 3u, 3u);
    ctx.f1.f64 = Real(leg + 84);
    Call(ctx, base, animation_cursor_set_fraction, Weight(animations, mixing_boards::kBuckleOverlay + 1));
    return result;
})
