// How two vehicles fly (the scout ship and the one with turning engines), how leaves move in the wind, small effects on characters such as
// dripping water, and the beginning of some movements: vaulting, being lifted, leaping, reloading.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/speech_names.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F2778, vehicle_apply_forces);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(82102B18, motor_wish_leap_anticipation);
H3_GAME_FUNCTION(82129C18, object_get_relative_velocities);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(8219CCA8, vector3d_slerp);
H3_GAME_FUNCTION(821B9B38, game_has_room_for_more);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821EC898, matrix4x3_from_vector_to_vector);
H3_GAME_FUNCTION(821ECBA0, matrix3x3_orthonormalize);
H3_GAME_FUNCTION(821ECF88, matrix3x3_transform_vector_transposed);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82234020, effect_start_at_marker);
H3_GAME_FUNCTION(82251458, group_push_body);
H3_GAME_FUNCTION(822FA840, animation_channel_check_last_frame);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82335928, object_attachment_add);
H3_GAME_FUNCTION(82335DC0, packed_normal_unpack_normalize);
H3_GAME_FUNCTION(82335E48, bounds_dequantize_point);
H3_GAME_FUNCTION(82335F20, point_quantize_in_box);
H3_GAME_FUNCTION(82336098, quaternion_normalize_pack_shorts);
H3_GAME_FUNCTION(82336128, quaternion_shorts_to_matrix);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82347328, biped_weigh_down_vehicle);
H3_GAME_FUNCTION(8234AE98, weapon_begin_reload);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82366C70, fade_toward_occupancy);
H3_GAME_FUNCTION(82366DA0, hover_push_add);
H3_GAME_FUNCTION(823697D8, vector_turn_away);
H3_GAME_FUNCTION(82369938, wind_sample_for_cloth_and_leaves);
H3_GAME_FUNCTION(8236C708, drips_fill);
H3_GAME_FUNCTION(8236CFE8, drip_falls);
H3_GAME_FUNCTION(8236D118, camera_spring_update);
H3_GAME_FUNCTION(8236E968, biped_crouch_step_get);
H3_GAME_FUNCTION(82372208, thrust_update);
H3_GAME_FUNCTION(82372970, scout_get_steering);
H3_GAME_FUNCTION(82375980, vtol_get_steering);
H3_GAME_FUNCTION(823761E0, vtol_update_engine);
H3_GAME_FUNCTION(823768D8, vtol_turn_engines);
H3_GAME_FUNCTION(82376A28, flyer_get_turn_speed);
H3_GAME_FUNCTION(82376C58, vtol_apply_sideways_drag);
H3_GAME_FUNCTION(82377118, arrival_acceleration_get);
H3_GAME_FUNCTION(8238CDD8, unit_plan_leap);
H3_GAME_FUNCTION(8245A6E8, vector3d_pack);
H3_GAME_FUNCTION(82500580, actor_set_team);
H3_GAME_FUNCTION(82503138, actor_change_squad);
H3_GAME_FUNCTION(82528F90, actor_object_get_hoist_type);
H3_GAME_FUNCTION(8254AFF0, squad_place_members);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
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

    // Bits of object types: 0 a character on foot, 1 a vehicle, 12 a creature. Those three can be controlled ("units")
    constexpr uint32_t kUnitTypes = 0x1003;
    constexpr uint32_t kForward = 0x8203AACC, kLeft = 0x8203AAD8, kUp = 0x8203AAE4, kDown = 0x8203AB18, kMinusOne = 0x82032938;
    constexpr uint32_t kUsual = 226;               // the name of an animation "for any" weapon or way of moving
    constexpr uint32_t kTenth = 0x82022DBC, kFifth = 0x8203385C, kThirtieth = 0x82022510;  // 0.1; 0.2; 0.8
    constexpr uint32_t kLeafSystemSize = 2380, kLeafSize = 36, kLeafCount = 64;  // slot; leaves that fall from trees
    constexpr uint32_t kDripSize = 6288, kDripStep = 196;                          // slot; effects on characters
    constexpr uint32_t kMostTicks = 0x82000A80;                                                  // 65535
    constexpr uint32_t kOneAsDouble = 0x82000C88;  // 1.0
    constexpr uint32_t kSpeedOfAnimation = 1188, kStrengthOfAnimation = 1189;                    // names of an object's functions

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsUnit(uint32_t type) { return (ShiftBit(type) & kUnitTypes) != 0; }
    // How long one tick is in seconds, how many a second has, and which one it is now
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    double TicksPerSecond(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
    uint32_t Now(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGameTime) + 12); }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }

    using namespace h3::native::cseries::vectors;
    // The length of (first, second, third); the first two are added first
    double Length(double first, double second, double third)
    {
        return Single(std::sqrt(Single(third * third + Single(second * second + Single(first * first)))));
    }
    // Keeps a number between two others. A number that isn't one (NaN) becomes the lowest, as in the original
    double Clamp(double value, double lowest, double highest)
    {
        const double raised = value > lowest ? value : lowest;
        return raised < highest ? raised : highest;
    }
    double Sign(double value) { return value == Real(kZero) ? 0.0 : value < Real(kZero) ? -1.0 : 1.0; }

    // Turns a direction around an axis by an angle
    void Rotate(PPCContext& ctx, uint8_t* base, uint32_t what, uint32_t axis, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, vector3d_rotate_about_axis, what, axis);
    }
    double Atan2(PPCContext& ctx, uint8_t* base, double y, double x)
    {
        ctx.f1.f64 = y;
        ctx.f2.f64 = x;
        Call(ctx, base, game_atan2);
        return Single(ctx.f1.f64);
    }

    // A vehicle's animation of its engines: how fast it runs, from two of the object's functions {tag: the slowest, the fastest}, and where
    // it is then
    void MoveEngineAnimation(PPCContext& ctx, uint8_t* base, uint32_t vehicle, uint32_t data, uint32_t speeds, uint32_t whereAt,
                             uint32_t speedAt, uint32_t strengthAt, uint32_t isActiveAt)
    {
        const double zero = Real(kZero), one = Real(kOne);
        if (!True(Call(ctx, base, object_get_function_value, vehicle, kSpeedOfAnimation, Load32(data), speedAt, isActiveAt)))
            StoreFloat(speedAt, zero);
        const double least = Real(speeds);
        double fast = Single(std::fabs(Real(speedAt)) * Single(Real(speeds + 4) - least) + least);
        StoreFloat(strengthAt, one);
        if (True(Call(ctx, base, object_get_function_value, vehicle, kStrengthOfAnimation, Load32(data), strengthAt, isActiveAt)))
        {
            const double strength = ClampToUnit(Real(strengthAt));
            if (!(std::fabs(Single(strength - one)) < Real(kAlmostNothing)))
            {
                const double usual = Single(Real(speeds) * strength);
                fast = Single(Single(fast - usual) * strength + usual);
            }
        }
        const double where = Single(TickSeconds(ctx) * fast + Real(whereAt));
        StoreFloat(whereAt, where);
        ctx.f1.f64 = where;
        ctx.f2.f64 = h3::native::cseries::ppc::LoadDouble(kOneAsDouble);
        Call(ctx, base, game_fmod);
        StoreFloat(whereAt, Single(ctx.f1.f64));
    }
}

// Moves all leaves of one tree: the wind carries them, they turn, swing and fall.
//   In:  r3 which tree (leaf system {.., +8 its tag, +12 64 leaves of 36 bytes, .., +2316 the box around them, .., +2340 the middle}); f1
//        how much time has passed. Tag: +36 and +40 the weakest and strongest wind, +44 how strong the wind is here, +48 how fast time
//        passes, +76 kinds of 60 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236B208, leaf_system_update, {
    constexpr uint32_t kClock = 0x8319A480, kFaster = 0x8202AF7C;                              // for all trees; 30
    constexpr uint32_t kMostTurn = 0x82058A74, kFullWind = 0x82058A70, kTurnSteps = 0x82058A6C;  // 1.66; 0.0087; -196.6
    constexpr uint32_t kFive = 0x82024264, kTen = 0x82022850, kQuarter = 0x82033BC0, kTwoPi = 0x820249C8;
    constexpr uint32_t kCalm = 0x820334A8, kNearlyOne = 0x82028BEC, kSpread = 0x82058A68, kLeast = 0x82035544;  // 0.01; 0.99; 1.01; 0.02
    const uint32_t which = ctx.r3.u32, system = Load32(TlsSlot(ctx, tls::kLeafSystems) + 68) + (which & 0xFFFF) * kLeafSystemSize;
    const uint32_t tag = TagData(Load32(system + 8));
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne);
    const double step = Single(Single(Single(TicksPerSecond(ctx) * Real(tag + 48)) * ctx.f1.f64) * ctx.f1.f64);
    StoreFloat(kClock, Single(Real(kClock) + step));
    if (!(step > zero))
        return which;
    GuestFrame frame(ctx, base, 656);
    const uint32_t normal = frame.Address(0), fly = frame.Address(16), arm = frame.Address(32), windAt = frame.Address(48);
    const uint32_t side = frame.Address(80);
    const uint32_t way = frame.Address(96), hinge = frame.Address(120), matrix = frame.Address(160), place = frame.Address(200);
    const uint32_t next = frame.Address(216), windWay = frame.Address(232), old = frame.Address(288), turned = frame.Address(304);
    const uint32_t turn = frame.Address(320);
    const auto Pack = [&](uint32_t direction) { return Call(ctx, base, vector3d_pack, direction); };

    // The wind at the tree: never up
    const double open = Real(tag + 44);
    Call(ctx, base, wind_sample_for_cloth_and_leaves, system + 2340, windAt);
    Call(ctx, base, vector3d_normalize, windAt);
    double strength = Single(ctx.f1.f64 * open);
    if (Real(windAt + 8) > zero)
        StoreFloat(windAt + 8, Single(Real(windAt + 8) * minusOne));
    Copy(windWay, windAt, 12);
    if (Real(tag + 36) != zero || Real(tag + 40) != zero)
        strength = Clamp(strength, Real(tag + 36), Real(tag + 40));
    const double far = Single(Single(strength * step) * Real(kFaster));
    StoreFloat(windAt, Single(far * Real(windAt)));
    StoreFloat(windAt + 4, Single(far * Real(windAt + 4)));
    StoreFloat(windAt + 8, Single(far * Real(windAt + 8)));
    ctx.f1.f64 = Real(kMostTurn);
    Call(ctx, base, vector_turn_away, kUp, 0u, windAt);
    double full = Single(open * Real(kFullWind));
    if (!(full > Real(kAlmostNothing)))
        full = Real(kAlmostNothing);
    const double windy = ClampToUnit(Single(strength / full)), calm = Single(one - windy);
    const Vector wind = {0.0, Real(windAt + 4), Real(windAt + 8)};

    for (uint32_t i = 0; i < kLeafCount; ++i)
    {
        // {the place (three short numbers), +6 bits, +7 its kind, +8 its direction, +12 the axis on which it swings, +16 how it is turned,
        // +24 how fast it flies, +28 where to, +32 how old it is, +34 how far it has spun}
        const uint32_t leaf = system + 12 + i * kLeafSize;
        if ((Load8(leaf + 6) & 1) == 0)
            continue;
        Vector moved = ReadVector(kZeroVector);
        Call(ctx, base, packed_normal_unpack_normalize, leaf + 8, normal);
        Call(ctx, base, quaternion_shorts_to_matrix, leaf + 16, matrix);
        Call(ctx, base, bounds_dequantize_point, leaf, system + 2316, place);
        Call(ctx, base, packed_normal_unpack_normalize, leaf + 28, fly);
        const double fast = Real(leaf + 24);
        Vector v = {Single(fast * Real(fly)), Single(fast * Real(fly + 4)), Single(fast * Real(fly + 8))};
        WriteVector(fly, v);
        Copy(way, fly, 12);
        Call(ctx, base, vector3d_normalize, way);
        // It turns to the wind
        ctx.f1.f64 = step;
        Call(ctx, base, vector3d_slerp, normal, windWay, 0u, normal);
        Call(ctx, base, vector3d_normalize, normal);
        Store32(leaf + 8, Pack(normal));

        if (const int32_t kindIndex = Load8(leaf + 7); kindIndex < int32_t(Load32(tag + 76)))
        {
            // {.., +8 how heavy, .., +20 how much it swings, +24 how long its stem is, +28 how fast it swings, +32 and +36 waves, +40 how
            // it rolls, +44 how fast it spins, .., +52 and +56 how much the wind takes it along, sideways and up}
            const uint32_t kind = Load32(tag + 80) + uint32_t(kindIndex) * 60;
            const double perStep = Single(one / step), swingSpeed = Single(Real(kind + 28) * Real(kTen));
            const double along = Real(kind + 52), upward = Real(kind + 56);
            const double wave = Single(Single(Real(kind + 36) * Single(double(i)) + Real(kClock)) * Real(kind + 32));
            const double pushX = Single(Single(perStep * along) * Real(windAt)), pushY = Single(Single(perStep * along) * wind.y);
            const double pushZ = Single(Single(Single(upward * perStep) * wind.z) * Real(kFive));
            v.z = Single(Single(one - upward) * v.z + pushZ);
            StoreFloat(fly + 8, v.z);
            v.x = Single(pushX * Real(kFive) + Single(Single(one - along) * v.x));
            v.y = Single(pushY * Real(kFive) + Single(Single(one - along) * v.y));

            // How far does it swing and roll in this step? More when the air is calm, and not much when it is new
            ctx.f1.f64 = wave;
            Call(ctx, base, math_sine);
            const double swing = Single(Real(kind + 20) * Single(Single(ctx.f1.f64) * swingSpeed));
            const double age = Single(Single(Single(double(Load16(leaf + 32))) * Real(kQuarter)) / TicksPerSecond(ctx));
            double angle = Single(ClampToUnit(Single(age * Real(kHalf))) * Single(Single(swing * calm) * step));
            double part = Single(windy - Real(kCalm));
            part = part > zero ? (part < Real(kNearlyOne) ? part : Real(kNearlyOne)) : zero;
            double rolls = Single(part * Real(kSpread));
            if (!(rolls > Real(kLeast)))
                rolls = Real(kLeast);
            const double roll = Single(Single(Single(Single(Real(kind + 40) * ClampToUnit(Real(leaf + 24))) * rolls) * step) * Real(kFive));

            if (angle != zero)
            {
                // It hangs on an invisible stem and swings around an axis. That axis must not be the way that it looks to
                Call(ctx, base, packed_normal_unpack_normalize, leaf + 12, hinge);
                const Vector h = ReadVector(hinge), n = ReadVector(normal);
                const auto IsOne = [&](double value) { return std::fabs(Single(value - one)) < Real(kAlmostNothing); };
                if (IsOne(Single(h.z * n.z + Single(h.y * n.y + Single(n.x * h.x)))))
                {
                    const double other = Single(Single(h.z + h.x) * zero + h.y);
                    Store32(leaf + 12, Pack(kLeft));
                    if (IsOne(other))
                        Store32(leaf + 12, Pack(kForward));
                }
                const double stem = Real(kind + 24);
                const bool hangsDown = !(n.z < zero);
                Copy(arm, normal, 12);
                const double down = hangsDown ? Real(arm + 8) : Single(n.z * minusOne);
                const Vector from = {Single(Real(arm) * stem), Single(Real(arm + 4) * stem), Single(down * stem)};
                WriteVector(arm, from);
                if (from.z < Real(kFifth))
                {
                    const double less = Single(from.z * Real(kFive));
                    angle = Single(Single(less * less) * angle);
                }
                const Vector p = ReadVector(place), center = {Single(p.x + from.x), Single(p.y + from.y), Single(p.z + from.z)};
                Rotate(ctx, base, arm, hinge, angle);
                if (IsOne(Single(Single(Real(arm + 4) + Real(arm)) * zero + Real(arm + 8))))
                    Rotate(ctx, base, arm, hinge, angle);
                const Vector now = {Single(center.x - Real(arm)), Single(center.y - Real(arm + 4)), Single(center.z - Real(arm + 8))};
                moved = {Single(now.x - p.x), Single(now.y - p.y), Single(now.z - p.z)};
                WriteVector(normal, {Single(center.x - now.x), Single(center.y - now.y), Single(center.z - now.z)});
                Call(ctx, base, vector3d_normalize, normal);
                StoreFloat(normal + 8, Single((hangsDown ? one : minusOne) * Real(normal + 8)));
                Store32(leaf + 8, Pack(normal));
                ctx.f1.f64 = Single(calm * step);
                Call(ctx, base, vector3d_slerp, matrix + 4, normal, 0u, old);
                Call(ctx, base, matrix4x3_from_vector_to_vector, turn, matrix + 4, old);
                Call(ctx, base, matrix4x3_multiply, matrix, turn, matrix);
            }
            if (roll > zero)
            {
                // Roll over to where it flies
                const Vector w = ReadVector(way);
                WriteVector(side, {Single(Single(w.z * zero) - w.y), Single(w.x - Single(w.z * zero)), Single(w.y * zero - Single(w.x * zero))});
                Call(ctx, base, vector3d_normalize, side);
                if (ctx.f1.f64 == zero)
                    Copy(side, kLeft, 12);
                ctx.f1.f64 = roll;
                Call(ctx, base, math_cosine);
                const double cosine = Single(ctx.f1.f64);
                ctx.f1.f64 = roll;
                Call(ctx, base, math_sine);
                ctx.f1.f64 = Single(ctx.f1.f64);
                ctx.f2.f64 = cosine;
                Call(ctx, base, matrix4x3_from_axis_angle, turn, side);
                Call(ctx, base, matrix4x3_multiply, matrix, turn, matrix);
            }
            if (const double spins = Real(kind + 44); spins > zero)
            {
                const double steps = Single(Single(Single(spins * windy) * step) * Real(kTurnSteps));
                const uint32_t spun = (Load16(leaf + 34) - uint32_t(ppc::Fctidz(steps))) & 0xFFFF;
                Store16(leaf + 34, spun);
                const double spin = Single(Single(Single(double(spun)) * Real(kRandomToUnit)) * Real(kTwoPi));
                Rotate(ctx, base, matrix + 16, matrix + 4, spin);
                Rotate(ctx, base, matrix + 28, matrix + 4, spin);
            }
            Call(ctx, base, matrix3x3_to_quaternion, matrix + 4, turned);
            Call(ctx, base, quaternion_normalize_pack_shorts, leaf + 16, turned);
            v.z = Single(-(Real(kind + 8) * step - Real(fly + 8)));
        }

        // Move it
        v = {Single(Real(windAt) + v.x), Single(wind.y + v.y), Single(v.z + wind.z)};
        WriteVector(fly, v);
        Copy(next, fly, 12);
        Call(ctx, base, vector3d_normalize, next);
        StoreFloat(leaf + 24, ctx.f1.f64);
        Store32(leaf + 28, Pack(next));
        StoreFloat(place, Single(moved.x + Single(v.x * step + Real(place))));
        StoreFloat(place + 4, Single(moved.y + Single(v.y * step + Real(place + 4))));
        StoreFloat(place + 8, Single(moved.z + Single(v.z * step + Real(place + 8))));
        Call(ctx, base, point_quantize_in_box, leaf, system + 2316, place);
    }
    return ctx.r3.u32;
})

// Creates an effect that shows small things on a character's body, such as water that drips from it.
//   In:  r3 the effect's tag; r4 the character's handle
//   Out: r3 = its handle, or -1
// (name unconfirmed)
H3_REPLACE_INT(8236C028, drips_new, {
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32;
    // It needs both
    if (tag == kNone || object == kNone)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kMuffins));
    if (handle == kNone)
        return kNone;
    // {.., +6276 the tag, +6280 the character, +6284 for how long it has run}
    const uint32_t entry = Load32(TlsSlot(ctx, tls::kMuffins) + 68) + (handle & 0xFFFF) * kDripSize;
    StoreFloat(entry + 6284, Real(kZero));
    Store32(entry + 6276, tag);
    Store32(entry + 6280, object);
    // Without places for the drops it isn't needed
    if (True(Call(ctx, base, drips_fill, handle, object)))
        return handle;
    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kMuffins), handle);
    return kNone;
})

// Fills such an effect with up to 32 drops: each on one of the places of the body that the tag names, of a random kind, with a random time.
//   In:  r3 the effect's handle; r4 the character's handle. Tag: +32 places of 8 bytes {the name, +4 how likely in percent, +6 one bit for
//        each kind}, +44 kinds of 112 bytes
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8236C708, drips_fill, {
    constexpr uint32_t kMostDrops = 32, kComesOnce = 8, kIsNew = 1, kSizeSteps = 0x820332B0, kLargestByte = 0x82000A2C;  // 256; 255
    const uint32_t object = ctx.r4.u32, entry = Load32(TlsSlot(ctx, tls::kMuffins) + 68) + (ctx.r3.u32 & 0xFFFF) * kDripSize;
    const uint32_t tag = TagData(Load32(entry + 6276)), materials = Load32(TagData(Load32(tag + 12)) + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t marker = frame.Address(64);
    const uint32_t seed = h3::hooks::LocalRandomSeedAddress();  // the shared one, a thread's own off the main thread
    const auto Between = [&](uint32_t least, uint32_t most) {
        const double low = Real(least), range = Single(Real(most) - low);
        return Single(range * NextRandomUnit(seed) + low);
    };
    for (int32_t i = 0; i < int32_t(Load32(tag + 32)); ++i)
    {
        const uint32_t place = Load32(tag + 36) + uint32_t(i) * 8;
        if (Load8(entry + 3) >= kMostDrops)
            continue;
        if (int32_t(int16_t(NextRandomBelow(seed, 100))) >= int32_t(Load16(place + 4)))
            continue;
        // One of the kinds that this place may have: the bit with a random number among those that are set
        uint32_t bits = Load16(place + 6);
        int32_t number = int16_t(NextRandomBelow(seed, std::popcount(bits)));
        int32_t index = 0;
        for (const int32_t last = bits != 0 ? int32_t(Load32(tag + 44) - 1) : 0; bits != 0 && index < last; ++index, bits >>= 1)
            if ((bits & 1) != 0 && number-- == 0)
                break;
        const uint32_t kind = Load32(tag + 48) + uint32_t(index) * 112;
        const int32_t material = Short(kind);
        if ((Load16(kind + 2) & 1) != 0 || material < 0 || material >= int32_t(Load32(materials + 4)))
            continue;
        const uint32_t name = Load32(place), materialAt = Load32(materials + 8) + uint32_t(material) * 16;
        if (int16_t(Call(ctx, base, object_markers_get, object, name, marker, 1u, 0u)) <= 0)
            continue;

        // A new drop {bits, +1 its kind, +2 on which bone, +3 its material, +4 for how many ticks, +6 its size, +8 the place's name, ..,
        // +40 where}
        const uint32_t drop = entry + 4 + Load8(entry + 3) * kDripStep;
        Store8(drop, 0);
        if (NextRandomUnit(seed) < Real(kind + 92))
            Store8(drop, Load8(drop) | kComesOnce);
        const uint32_t bone = Load16(marker);
        Store8(drop + 1, uint32_t(index));
        Store8(drop + 2, bone);
        Store8(drop + 3, Load16(materialAt + 4));
        double ticks = Single(Between(kind + 4, kind + 8) * TicksPerSecond(ctx));
        if (ticks > Real(kMostTicks))
            ticks = Real(kMostTicks);
        else
            ticks = Single(Between(kind + 4, kind + 8) * TicksPerSecond(ctx));  // (the original asks for another random number here)
        const uint32_t whole = uint32_t(ppc::Fctidz(ticks)) & 0xFFFF;
        Store16(drop + 4, whole);
        if (whole == 0)
            Store8(drop, kIsNew);
        const double size = Single(Between(kind + 12, kind + 16) * Real(kSizeSteps));
        const uint32_t sizeByte = uint32_t(ppc::Fctidz(Clamp(size, Real(kOne), Real(kLargestByte))));
        Store32(drop + 8, name);
        Store32(drop + 12, 0);
        Store8(drop + 6, sizeByte);
        Call(ctx, base, memory_copy, drop + 40, marker + 4, 52u);
        Store8(entry + 3, Load8(entry + 3) + 1);
    }
    return 1;
})

// Moves all drops of such an effect: they stay on their bones, wobble, grow, and in the end fall off.
//   In:  r3 the effect's handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236CB40, drips_update, {
    constexpr uint32_t kBegins = 1, kIsSeen = 2, kIsOver = 4, kComesOnce = 8, kHasPlace = 16, kPart = 0x82000A7C;  // bits; 1/256
    const uint32_t effect = ctx.r3.u32, entry = Load32(TlsSlot(ctx, tls::kMuffins) + 68) + (effect & 0xFFFF) * kDripSize;
    const uint32_t tag = TagData(Load32(entry + 6276));
    // {(2 bytes) half of its handle, .., +3 (byte) how many drops, +4 the drops}
    if (Load8(entry + 3) == 0)
        return effect;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t marker = frame.Address(64);
    const double zero = Real(kZero), one = Real(kOne);
    for (int32_t i = 0; i < int32_t(Load8(entry + 3)); ++i)
    {
        const uint32_t drop = entry + 4 + uint32_t(i) * kDripStep;
        bool falls = false;
        // Its time: first until it is seen, then until it falls
        if (Load16(drop + 4) != 0)
        {
            const uint32_t left = (Load16(drop + 4) - 1u) & 0xFFFF;
            Store16(drop + 4, left);
            const uint32_t bits = Load8(drop);
            if (left != 0)
            {
                if ((bits & kIsSeen) == 0)
                    continue;
            }
            else if ((bits & kIsSeen) != 0)
                falls = true;
            else if ((bits & kBegins) == 0)
                Store8(drop, bits | kBegins);
        }
        if ((Load8(drop) & kIsOver) != 0)
            continue;
        // Where its bone is now, and the drop on it
        const uint32_t kind = Load32(tag + 48) + Load8(drop + 1) * 112, where = drop + 92;
        const uint32_t bone = ListIn(Data(ctx, Load32(entry + 6280)), 316) + Load8(drop + 2) * 52;
        Call(ctx, base, matrix4x3_multiply, bone, drop + 40, where);
        Store8(drop, Load8(drop) | kHasPlace);
        if ((Load8(drop) & kBegins) != 0)
        {
            // Put it a bit over the skin
            const double away = Real(kind + 68);
            for (uint32_t k = 0; k < 12; k += 4)
                StoreFloat(drop + 16 + k, Single(Real(drop + 120 + k) * away + Real(drop + 132 + k)));
            for (uint32_t k = 28; k <= 36; k += 4)
                StoreFloat(drop + k, zero);
            Store8(drop, (Load8(drop) & ~3u) | kIsSeen);
            if ((Load8(drop) & kComesOnce) != 0)
                Store16(drop + 4, 0);
            else
            {
                const auto Ticks = [&] {
                    const int32_t least = int16_t(ppc::Fctiwz(Real(kind + 84))), most = int16_t(ppc::Fctiwz(Single(Real(kind + 88) + one)));
                    const int32_t seconds = int16_t(NextRandomBelow(kSeedForEffects, most - least) + uint32_t(least));
                    return Single(Single(double(seconds)) * TicksPerSecond(ctx));
                };
                double ticks = Ticks();
                ticks = ticks > Real(kMostTicks) ? Real(kMostTicks) : Ticks();
                Store16(drop + 4, uint32_t(ppc::Fctidz(ticks)));
            }
            // How old it is counts from now
            Store32(drop + 12, Now(ctx));
        }
        if ((Load8(drop) & kIsSeen) != 0)
        {
            // Its place on the body is gone: it falls
            if (int16_t(Call(ctx, base, object_markers_get, Load32(entry + 6280), Load32(drop + 8), marker, 1u, 0u)) <= 0)
                falls = true;
            Call(ctx, base, camera_spring_update, drop, kind);
            // Its size changes with its age
            const double age = Single(ToReal(Now(ctx) - Load32(drop + 12)) * TickSeconds(ctx));
            const auto Function = [&](uint32_t function, double input) {
                if (Load32(function + 12) == 0 || int32_t(Load32(function)) <= 0)
                    return zero;
                ctx.f1.f64 = input;
                ctx.f2.f64 = Real(kHalf);
                Call(ctx, base, tag_function_evaluate, function);
                Call(ctx, base, function_interpolate_linear, function);
                return ctx.f1.f64;
            };
            const double grows = Function(kind + 20, ClampToUnit(Single(age / Real(kind + 40)))), changes = Function(kind + 44, age);
            const double size = Single(Single(Single(Single(double(Load8(drop + 6))) * changes) * grows) * Real(kPart));
            StoreFloat(where, size);
            StoreFloat(drop + 144, size);
        }
        // Directions get a bit wrong with each multiplication
        Call(ctx, base, matrix3x3_orthonormalize, where + 4);
        Call(ctx, base, matrix3x3_orthonormalize, drop + 148);
        if (falls)
            Call(ctx, base, drip_falls, drop, entry, kind);
    }
    return ctx.r3.u32;
})

// A drop falls off: shows the effect for that, on the body or in the air.
//   In:  r3 the drop {bits, .., +2 on which bone, .., +8 the place's name, .., +96 forward, .., +132 the place}; r4 its effect; r5 its kind
//        {.., +108 a tag}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236CFE8, drip_falls, {
    constexpr uint32_t kIsSeen = 2, kIsOver = 4, kHasPlace = 16;
    const uint32_t drop = ctx.r3.u32, effect = ctx.r4.u32, kind = ctx.r5.u32, bits = Load8(drop) | kIsOver;
    Store8(drop, bits);
    // Nobody has seen it yet, so nothing has to be shown
    if ((bits & kIsSeen) == 0)
        return drop;
    Store8(drop, bits & ~kIsSeen);
    const uint32_t shown = Load32(kind + 108);
    if (shown == kNone)
        return drop;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    // Is the character still there, and the place on it?
    const uint32_t object = Load32(effect + 6280);
    bool isThere = false;
    if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0)
        isThere = int16_t(Call(ctx, base, object_markers_get, object, Load32(drop + 8), frame.Address(48), 1u, 0u)) != 0;
    const uint32_t tagAt = frame.Address(32), tag = Load32(kind + 108);
    if (isThere)
    {
        // On the body
        Store32(tagAt, tag);
        for (uint32_t i = 4; i <= 28; i += 8)
            Store32(frame.Address(i), 0);  // values that have no registers
        ctx.f1.f64 = ctx.f2.f64 = Real(kOne);
        return Call(ctx, base, effect_start_at_marker, tag, 0u, 0u, Load32(effect + 6280), uint32_t(Load8(drop + 2)), Load32(drop + 8));
    }
    // In the air, where the drop was
    if ((Load8(drop) & kHasPlace) == 0)
        return ctx.r3.u32;
    Store32(tagAt, tag);
    return Call(ctx, base, effect_start_at_hit, tag, drop + 132, drop + 96, drop + 96, 1u, 0u, 0u, 0u);
})

// Lets a character crouch and stand up: moves its view, begins again to simulate its body with another size, and pushes away what it jumped
// on.
//   In:  r3 the unit's handle; r4 what it wants {bits, .., +20 how fast its middle moves up}; r5 where to put if it has crouched before
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8236EAB0, biped_update_crouching, {
    constexpr uint32_t kOnFoot = 4, kOther = 6, kCrouches = 0x00400000, kHasShrunk = 32, kHead = 177;  // two ways of moving; bits; a place
    constexpr uint32_t kTime = 0x8202B10C, kNear = 0x82022DB8, kNearest = 0x820008D0, kLongest = 0x82035544, kPush = 0x820009EC;
    const uint32_t unit = ctx.r3.u32, wants = ctx.r4.u32, wasCrouchingAt = ctx.r5.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const double zero = Real(kZero);
    const bool mayStand = Bit(Load32(wants), 1), wantsToCrouch = (Load32(data + 392) & 1) != 0;
    const uint32_t state = ListIn(data, 358);
    // Something holds it in the air
    const auto IsHeld = [&] { return Load8(data + 1218) == kOther && Bit(Load32(data + 1224), 4); };
    if (Load8(data + 1218) == kOther)
        // A number of ticks that runs to 0 from above or below: how long its body still gets smaller or larger
        if (const int32_t ticks = int32_t(Load32(data + 1332)); ticks != 0 && !IsHeld())
            Store32(data + 1332, uint32_t(ticks > 0 ? ticks - 1 : ticks + 1));
    const bool wasCrouching = (Load32(data + 372) & kCrouches) != 0, isHeld = IsHeld();
    Store8(wasCrouchingAt, wasCrouching ? 1 : 0);

    if (Load8(data + 1218) != kOnFoot && !isHeld && !True(Call(ctx, base, game_time_paused)))
    {
        const bool begins = !wasCrouching && wantsToCrouch, ends = wasCrouching && !wantsToCrouch && mayStand;
        if (begins || ends)
        {
            Store32(data + 372, begins ? Load32(data + 372) | kCrouches : Load32(data + 372) & ~kCrouches);
            Call(ctx, base, object_restart_body, unit, 0u);
        }
    }
    // {tag: +912 how high when it stands, +916 when it crouches}
    if (Load8(data + 1218) == kOther && !Bit(Load32(data + 1224), 5) && isHeld && Load8(wasCrouchingAt) == 0)
    {
        const double lower = -Single(Real(tag + 912) - Real(tag + 916));
        const int32_t ticks = ppc::Fctiwz(Single(Single(lower / Single(TickSeconds(ctx) * Real(kTime))) + Real(kHalf)));
        Call(ctx, base, object_restart_body, unit, 0u);
        const uint32_t bits = Load32(data + 1224);
        Store32(data + 1332, uint32_t(ticks));
        Store32(data + 1224, bits | kHasShrunk);
    }

    Call(ctx, base, biped_crouch_step_get, unit);
    const double step = ctx.f1.f64;
    if (!Bit(Load32(tag + 908), 1) && (True(Call(ctx, base, unit_state_ask_at_28, unit)) || isHeld))
    {
        // Its middle goes up or down with its head
        const double high = Single(Single(Real(tag + 912) - Real(tag + 916)) * TicksPerSecond(ctx));
        StoreFloat(wants + 20, Single(high * step + Real(wants + 20)));
    }

    // If a player's character stands up below another one, that one is pushed away
    const auto PushAway = [&] {
        // Only somebody on foot whom a player controls
        if (Load32(data + 16) != kNone || Load32(data + 380) == kNone || Bit(Load32(data + 276), 2))
            return;
        if (True(Call(ctx, base, unit_state_ask_at_28, unit)))
            return;
        const double rises = Single(Single(Single(Real(tag + 912) - Real(tag + 916)) * TicksPerSecond(ctx)) * step);
        if (std::fabs(rises) < Real(kAlmostNothing))
            return;
        const uint32_t placeAt = frame.Address(0), task = frame.Address(32), marker = frame.Address(96), found = frame.Address(208);
        const uint32_t center = frame.Address(16);
        double nearest = Real(kNearest);
        Call(ctx, base, object_get_origin, unit, placeAt);
        ctx.f1.f64 = Real(kNear);
        const int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, 1u, data + 28, placeAt, 0u, found, 8u));
        // Who is near enough above it? One whose head is nearest
        if (count <= 0)
            return;
        const Vector place = ReadVector(placeAt);
        const auto HasHead = [&](uint32_t other) { return int16_t(Call(ctx, base, object_markers_get, other, kHead, marker, 1u,
            0u)) == 1; };
        uint32_t body = kNone;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t other = Load32(found + uint32_t(i) * 4), otherData = Data(ctx, other);
            if (Load32(otherData + 16) != kNone || !Bit(Load32(otherData + 276), 2) || !HasHead(other))
                continue;
            const double x = Single(Real(marker + 96) - place.x), y = Single(Real(marker + 100) - place.y);
            const double z = Single(Real(marker + 104) - place.z), away = Single(x * x + Single(z * z + Single(y * y)));
            if (away < nearest)
            {
                body = other;
                nearest = away;
            }
        }
        if (body == kNone || !HasHead(body))
            return;
        const uint32_t bodyData = Data(ctx, body);
        const auto IsLoose = [&] { return int16_t(Call(ctx, base, unit_state_ask_at_32, body)) == 1; };
        if (!IsLoose() && True(Call(ctx, base, game_has_room_for_more, 1u)))
        {
            // Let it fall as a body without control
            Store8(task + 1, 0);
            Store8(task + 16, 0);
            Store32(task + 8, kNone);
            Store32(task + 4, motor_tasks::kBipedDeadForceRelaxationState);
            Store32(task + 12, 2);
            Store8(task, 1);
            Call(ctx, base, motor_submit_task, body, task);
        }
        if (!IsLoose() || Load32(bodyData + 160) == kNone)
            return;
        const uint32_t physics = Load32(Load32(kPhysicsBodies) + 68) + (Load32(bodyData + 160) & 0xFFFF) * 144;
        const int32_t part = Byte(physics + 12);
        // The part in the middle of the limp body
        if (part < 0 || part >= int32_t(Load32(physics + 36)) || !Bit(Load32(physics + 4), 8) || int16_t(part) == -1)
            return;
        Call(ctx, base, body_get_center, physics, int16_t(part), center);
        // Push its head down, not in its middle
        const Vector c = ReadVector(center), up = ReadVector(marker + 84);
        const double y = Single(place.y - c.y), z = Single(place.z - c.z), x = Single(place.x - c.x);
        const double along = Single(x * up.x + Single(up.z * z + Single(up.y * y)));
        WriteVector(placeAt, {Single(along * up.x), Single(up.y * along), Single(up.z * along)});
        ctx.f1.f64 = Real(kLongest);
        Call(ctx, base, vector3d_clamp_length, placeAt);
        const Vector off = ReadVector(placeAt);
        WriteVector(center, {Single(off.x + c.x), Single(off.y + c.y), Single(off.z + c.z)});
        const double push = Single(rises * Real(kPush)), none = Single(push * zero);
        WriteVector(placeAt, {none, none, push});
        Call(ctx, base, group_push_body, physics, int16_t(part), center, placeAt);
    };
    PushAway();
    Store16(state + 4, Load16(state + 4) | 1);
    return ctx.r3.u32;
})

// Moves a scout ship for one tick: works out the forces on it from how it is steered, the ground and the air, and moves its fins.
//   In:  r3 its state {.., +4 and +8 its lean, +12 how near the ground is, +16 how much of it is over the ground, +20 the animation}; r4
//        the vehicle's handle; r5 what steers it {.., +8 a matrix, .., +60 and +76 how heavy it is to turn, .., +108 its mass, .., then 172
//        bytes for each spot that hovers}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823714E8, scout_step, {
    constexpr uint32_t kUpsideDown = 0x8202AAF0, kSmallest = 0x82022518, kLargest = 0x82022C0C;              // -0.2; 0.3; 2.5
    constexpr uint32_t kHalfPi = 0x82000A90, kTwoByPi = 0x82000AD0, kAngleSteps = 0x82000EF0, kLess = 0x820340AC;  // the last: 0.33
    constexpr uint32_t kFar = 0x82029244, kPerTick = 0x82022838, kMostLess = 0x82028FCC,
        kAlmostZero = 0x8203AA78;  // 0.785; 0.05; 0.98; 0.001
    constexpr uint32_t kTurns = 0x8205868C, kStrong = 0x82058BF8;                                            // 1.4; 3.5
    constexpr uint32_t kLift = 0x82058BF4, kDips = 0x82058BF0, kJumps = 0x82058BEC, kGoes = 0x82058BE8;        // 3.6; -5.2; 0.9; 1.8
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, control = ctx.r5.u32, data = Data(ctx, vehicle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448);
    const double tick = TickSeconds(ctx), zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne);
    const uint32_t isActive = frame.Address(16), nodes = frame.Address(20), least = frame.Address(24), firstFunction = frame.Address(28);
    const uint32_t secondFunction = frame.Address(32), front = frame.Address(40), side = frame.Address(48), inside = frame.Address(64);
    const uint32_t push = frame.Address(80), torqueAt = frame.Address(96), forceAt = frame.Address(112), speedAt = frame.Address(128);
    const uint32_t steer = frame.Address(144), spinAt = frame.Address(160);
    Call(ctx, base, unit_get_boost, vehicle);
    const bool isBoosting = ctx.f1.f64 != zero;
    const double strength = Real(data + 684);
    const uint32_t tag = TagData(Load32(data)), spots = tag + 904, kind = Load32(tag + 824);
    StoreFloat(nodes, strength);
    Copy(forceAt, kZeroVector, 12);
    Copy(torqueAt, kZeroVector, 12);
    Call(ctx, base, object_get_relative_velocities, vehicle, speedAt, spinAt, push, steer);
    Call(ctx, base, scout_get_steering, vehicle, steer);
    StoreFloat(least, Real(kSmallest));

    if (Real(data + 116) > Real(kUpsideDown))
    {
        const uint32_t matrix = control + 8;
        Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, speedAt, inside);  // the speed as the vehicle sees it
        double over = Real(state + 16);
        const double steerX = Real(steer), steerY = Real(steer + 4);
        const Vector v = ReadVector(speedAt);
        Vector force = ReadVector(forceAt);
        // From an angle (0 is forward): how much forward or back (-1 to 1), and how much to the sides
        const auto Forward = [&](double angle) { return Single(Single(Real(kHalfPi) - std::fabs(angle)) * Real(kTwoByPi)); };
        if (over > zero)
        {
            double boost = one;
            if ((Load16(data + 1096) >> 4 & 1) != 0)
            {
                Call(ctx, base, unit_get_boost, vehicle);
                boost = Single(ctx.f1.f64 * Single(Real(tag + 720) - one) + one);
            }
            // {the most: .., +8 forward, +12 back, +16 and +20 how fast it gets there, +24 and +28 to the sides, +32 and +36, +40 its kind,
            // +44 how the air slows it down, +48 the most of that}
            if (Load8(kind + 40) == 4)
            {
                const double most = steerX < zero ? Real(kind + 20) : Real(kind + 16);
                StoreFloat(push + 4, zero);
                StoreFloat(push + 8, zero);
                StoreFloat(push, Single(Single(steerX * most) * boost));
            }
            else
            {
                const double angle = Atan2(ctx, base, steerY, steerX), ahead = Forward(angle), aheadPart = std::fabs(ahead);
                const double sideways = Single(Single(one - aheadPart) * (angle > zero ? one : minusOne)), sidePart = std::fabs(sideways);
                const bool isAhead = ahead > zero, isLeft = sideways > zero;
                double fastAhead = Real(kind + (isAhead ? 8 : 12)), fastSide = Real(kind + (isLeft ? 24 : 28));
                if (Load8(kind + 40) == 1)
                {
                    // Slower up a hill and faster down
                    const auto Slope = [&](uint32_t axis) {
                        const double x = Real(axis), y = Real(axis + 4), z = Real(axis + 8);
                        return Atan2(ctx, base, z, Single(std::sqrt(Single(x * x + Single(y * y)))));
                    };
                    const double pitch = Slope(control + 12), roll = Slope(control + 24);
                    const auto Slower = [&](double fast, double slope, bool isSame) {
                        const double part = Single(slope * Real(kAngleSteps)), square = Single(part * part);
                        double much = square < one ? square : one;
                        much = much < zero ? -much : much;
                        const double change = Single(Single(much * (isSame ? one : minusOne)) * fast);
                        return Single(-(change * Real(kLess) - fast));
                    };
                    const double slowedAhead = Slower(fastAhead, pitch, isAhead == (pitch > zero));
                    const double slowedSide = Slower(fastSide, roll, isLeft == (roll > zero));
                    fastAhead = slowedAhead;
                    fastSide = slowedSide;
                }
                double wanted = Single(fastSide * sidePart + Single(fastAhead * aheadPart));
                if ((Load16(data + 1096) >> 3 & 1) != 0)
                    wanted = Single(wanted * Real(kThirtieth));
                wanted = Single(wanted * boost);
                // The push that would give it that speed in one tick
                const double perSecond = Single(one / tick), wantX = Single(wanted * steerX), wantY = Single(wanted * steerY);
                const double pushX = Single(perSecond * Single(wantX - Real(inside)));
                const double pushY = Single(perSecond * Single(wantY - Real(inside + 4)));
                StoreFloat(push + 8, zero);
                StoreFloat(push, pushX);
                StoreFloat(push + 4, pushY);
                const bool isSteered = Real(data + 496) != zero || Real(data + 500) != zero;
                const double pushAngle = isSteered ? Atan2(ctx, base, wantY, wantX) : Atan2(ctx, base, -pushY, -pushX);
                const double pushAhead = Forward(pushAngle), part = std::fabs(pushAhead);
                const double pushSide = std::fabs(Single(Single(one - part) * (pushAngle > zero ? one : minusOne)));
                double most = Single(Real(kind + (isSteered ? 32 : 36)) * pushSide + Single(Real(kind + (isSteered ? 16 : 20)) * part));
                // Less, some ticks after it jumped
                if (const uint32_t ticks = Load8(data + 1102); ticks != 0 && std::fabs(Real(state + 12)) > Real(kFar))
                {
                    const double less = Single(Single(double(ticks)) * Real(kPerTick));
                    most = Single(Single(one - (less > Real(kMostLess) ? Real(kMostLess) : less)) * most);
                }
                ctx.f1.f64 = Single(most * boost);
                Call(ctx, base, vector3d_clamp_length, push);
            }
            Call(ctx, base, matrix4x3_transform_vector, matrix, push, push);
            // The air slows it down
            Vector pushes = ReadVector(push);
            const auto SlowDown = [&] {
                if (!(Real(kind + 44) > zero) && !(Real(kind + 48) > zero))
                    return;
                const uint32_t way = side;
                Copy(way, speedAt, 12);
                const double part = Single(Real(kind + 44) * Length(v.y, v.x, v.z)), slower = Single(part * part);
                Call(ctx, base, vector3d_normalize, way);
                const double fast = ctx.f1.f64;
                pushes = ReadVector(push);
                if (fast == zero)
                    return;
                const double room = Single(Real(kind + 48) - slower), stops = Single(TicksPerSecond(ctx) * fast);
                double more = stops > room ? room : stops;
                if (!(more > zero))
                    more = zero;
                const double all = -Single(more + slower);
                const Vector w = ReadVector(way);
                pushes = {Single(Single(w.x * all) + pushes.x), Single(Single(w.y * all) + pushes.y), Single(Single(w.z * all) + pushes.z)};
            };
            SlowDown();
            over = Real(state + 16);
            const double mass = Single(Real(control + 108) * over);
            force = {Single(mass * pushes.x + force.x), Single(mass * pushes.y + force.y), Single(mass * pushes.z + force.z)};
        }

        // In the air: turn it upright and to where it is steered
        const uint32_t noSpots = Load8(kind + 40) == 0 ? 1 : 0;
        ctx.f1.f64 = Real(kind + 52);
        ctx.f2.f64 = over;
        ctx.f3.f64 = Real(state + 12);
        Call(ctx, base, hover_push_add, control, spinAt, torqueAt, noSpots);
        Vector torque;
        if (over < one)
        {
            const Vector f = ReadVector(data + 96), u = ReadVector(data + 108);
            const Vector s = {Single(f.z * u.y - Single(f.y * u.z)), Single(f.x * u.z - Single(u.x * f.z)),
                              Single(u.x * f.y - Single(f.x * u.y))};
            Copy(front, data + 96, 8);
            Store32(inside, Load32(kZeroVector));
            Store32(inside + 4, Load32(kZeroVector + 4));
            StoreFloat(push, s.x);
            StoreFloat(push + 4, s.y);
            Copy(side, push, 8);
            Call(ctx, base, vector2d_normalize, front);
            Call(ctx, base, vector2d_normalize, side);
            double tips, leans;
            if (Real(data + 116) > zero)
            {
                const Vector now = ReadVector(data + 108);
                const double spinX = Real(spinAt), spinY = Real(spinAt + 4);
                const double frontX = Real(front), frontY = Real(front + 4), sideX = Real(side), sideY = Real(side + 4);
                const double turnSide = Single(spinX * sideX + Single(spinY * sideY));
                const double turnFront = -Single(spinX * frontX + Single(spinY * frontY));
                const double offFront = -Single(now.y * frontY + Single(now.x * frontX));
                const double offSide = Single(now.y * sideY + Single(sideX * now.x));
                double pitch = Single(-(turnSide * Real(kHalf) - offFront));
                double roll = Single(-(turnFront * Real(kHalf) - Single(Real(kZeroVector + 4) - offSide)));
                const auto Much = [&](double off, double steered) {
                    return Single(Single(std::fabs(off) * Single(Sign(Single(off * steered)))) + one);
                };
                // More when it helps, less when not, from 0.3 to 2.5
                const double muchPitch = Much(pitch, steerX), muchRoll = Much(roll, steerY), low = Real(least), high = Real(kLargest);
                const auto Limit = [&](double much) { return much > low ? (much < high ? much : high) : low; };
                const double steeredPitch = Single(Single(Limit(muchPitch) * steerX) * Real(kTurns));
                const double upright = Real(data + 116), tilted = Single(one - upright);
                const double steeredRoll = Single(Single(Limit(muchRoll) * steerY) * Real(kTurns) + Real(inside + 4));
                pitch = Single(pitch * tilted);
                roll = Single(roll * tilted);
                tips = Single(pitch * Real(kStrong) + steeredPitch);
                leans = Single(roll * Real(kStrong) + steeredRoll);
            }
            else
            {
                tips = Single(steerX * Real(kTurns));
                leans = Single(steerY * Real(kTurns) + Real(inside + 4));
            }
            const double aroundFront = -Single(Real(control + 60) * leans), aroundSide = Single(Real(control + 76) * tips);
            const double air = Single(one - over);
            const Vector now = ReadVector(data + 96), none = ReadVector(kZeroVector);
            const Vector t = {Single(aroundFront * now.x + Single(aroundSide * s.x)),
                              Single(now.y * aroundFront + Single(s.y * aroundSide + none.y)),
                              Single(now.z * aroundFront + Single(s.z * aroundSide + none.z))};
            torque = {Single(air * t.x + Real(torqueAt)), Single(t.y * air + Real(torqueAt + 4)), Single(t.z * air + Real(torqueAt + 8))};
        }
        else
            torque = ReadVector(torqueAt);

        // While it brakes hard, its nose goes up and it gets a lift; a jump carries it forward
        if ((Load16(data + 1096) >> 3 & 1) != 0 && Real(kind + 8) > Real(kAlmostZero))
        {
            const Vector f = ReadVector(data + 96), u = ReadVector(data + 108);
            const double fast = ClampToUnit(Single(Single(v.x * f.x + Single(f.y * v.y + Single(f.z * v.z))) / Real(kind + 8)));
            const Vector s = {Single(f.z * u.y - Single(f.y * u.z)), Single(f.x * u.z - Single(u.x * f.z)),
                              Single(u.x * f.y - Single(f.x * u.y))};
            if (fast > zero)
            {
                const double lift = Single(Single(Single(Real(control + 108) * over) * fast) * Real(kLift));
                const double dips = Single(Single(Single(Real(control + 76) * over) * fast) * Real(kDips)), none = Single(lift * zero);
                force = {Single(none + force.x), Single(none + force.y), Single(force.z + lift)};
                torque = {Single(dips * s.x + torque.x), Single(s.y * dips + torque.y), Single(s.z * dips + torque.z)};
            }
            if (const uint32_t ticks = Load8(data + 1099); ticks != 0)
            {
                WriteVector(inside, {Single(s.y - Single(s.z * zero)), Single(Single(s.z * zero) - s.x), Single(s.x * zero - Single(s.y * zero))});
                Call(ctx, base, vector3d_normalize, inside);
                if (ctx.f1.f64 > zero)
                {
                    const double part = ClampToUnit(Single(-(Single(double(ticks)) * tick - one)));
                    const double much = Single(Single(part * Single(one - over)) * Real(control + 108));
                    const double jumps = Single(much * Real(kJumps)), goes = Single(much * Real(kGoes)), none = Single(jumps * zero);
                    const Vector w = ReadVector(inside);
                    force = {Single(none + Single(w.x * goes + force.x)), Single(none + Single(w.y * goes + force.y)),
                             Single(Single(w.z * goes + force.z) + jumps)};
                }
            }
        }
        const double much = Real(nodes);
        WriteVector(forceAt, {Single(force.x * much), Single(force.y * much), Single(force.z * much)});
        WriteVector(torqueAt, {Single(torque.x * much), Single(torque.y * much), Single(torque.z * much)});
    }

    // How strong each spot hovers. Some can be lost together with a part of the vehicle
    Call(ctx, base, object_get_node_counts, vehicle, front, side, 0u, nodes);
    const uint32_t parts = Load32(nodes);
    const int32_t partCount = int32_t(Load32(front));
    for (int32_t i = 0; i < int32_t(Load32(spots + 60)); ++i)
    {
        const uint32_t spot = control + 304 + uint32_t(i) * 172, entry = Load32(spots + 64) + uint32_t(i) * 76;
        StoreFloat(spot, strength);
        double less = zero;
        if (Bit(Load32(entry + 4), 0))
            if (const int32_t part = Short(entry + 50); part >= 0 && part < partCount)
                less = Real(entry + uint32_t(Byte(parts + uint32_t(part) * 8 + 1) + 14) * 4);
        StoreFloat(spot + 4, less);
    }
    StoreFloat(control + 128, Real(state + 12));
    ctx.f1.f64 = zero;
    Call(ctx, base, vehicle_apply_forces, vehicle, control, 0u, 1u, forceAt, torqueAt, 0u);
    Call(ctx, base, fade_toward_occupancy, control, state + 16);

    // How it leans, and its fins
    const auto Lean = [&](double now, uint32_t limits, uint32_t matrix, double a, double b, double c) {
        ctx.f1.f64 = now;
        ctx.f2.f64 = Real(state + 16);
        ctx.f3.f64 = a;
        ctx.f4.f64 = b;
        ctx.f5.f64 = c;
        Call(ctx, base, thrust_update, 0u, 0u, isBoosting ? 1u : 0u, limits, steer, speedAt, matrix);
        return ctx.f1.f64;
    };
    const double lean = Lean(Real(state + 4), kind + 56, 0u, Real(kHalf), Real(least), Real(kTenth));
    StoreFloat(state + 4, lean);
    const double turn = Single(Single(Single(Real(kind + 64) - Real(kind + 60)) * lean) * TickSeconds(ctx) + Real(state));
    StoreFloat(state, turn);
    ctx.f1.f64 = turn;
    ctx.f2.f64 = ppc::LoadDouble(kOneAsDouble);
    Call(ctx, base, game_fmod);
    StoreFloat(state, Single(ctx.f1.f64));
    StoreFloat(state + 8, Lean(Real(state + 8), kind + 76, control + 12, Real(0x820265BC), zero, zero));
    MoveEngineAnimation(ctx, base, vehicle, data, kind + 96, state + 20, firstFunction, secondFunction, isActive);
    return ctx.r3.u32;
})

// Moves a vehicle that hangs on two engines, which turn to where it wants to fly.
//   In:  r3 its state {.., +8 how high it wants to be, +12 for four ticks how strong each engine was, +20 to +76 how the engines are
//        turned, .., +92 the animation}; r4 the vehicle's handle; r5 what steers it {.., +4 its physics, .., +36 up, .., +96 its middle,
//        +108 its mass}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82375B18, vtol_step, {
    constexpr uint32_t kLargestByte = 0x82000A2C;
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, control = ctx.r5.u32, data = Data(ctx, vehicle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t isActive = frame.Address(48), strongs = frame.Address(52), functions = frame.Address(60), steer = frame.Address(72);
    const uint32_t torqueAt = frame.Address(88), forceAt = frame.Address(104), speedAt = frame.Address(184), spare = frame.Address(168);
    // Nothing pushes yet
    StoreFloat(strongs, zero);
    StoreFloat(strongs + 4, zero);
    Copy(torqueAt, kZeroVector, 12);
    Copy(forceAt, kZeroVector, 12);
    const uint32_t kind = Load32(TagData(Load32(data)) + 872);
    Call(ctx, base, vtol_get_steering, vehicle, steer);

    // How high it wants to be: never far from where it is
    const double now = Real(control + 104);
    double wanted, range;
    if (const double climbs = Real(steer + 8); std::fabs(climbs) < Real(kAlmostNothing))
    {
        range = Real(kind + 40);
        wanted = Real(state + 8);
    }
    else
    {
        range = Real(kind + 44);
        wanted = Single(climbs * range + now);
        StoreFloat(state + 8, wanted);
    }
    wanted = Clamp(wanted, Single(now - range), Single(range + now));
    StoreFloat(state + 8, wanted);
    const double higher = Single(wanted - Real(control + 104));
    Call(ctx, base, object_get_velocities, vehicle, speedAt, spare);
    const Vector v = ReadVector(speedAt);
    // How much must it push to get there? It depends on how fast it rises now, how strongly it falls, and two numbers of its tag
    ctx.f1.f64 = v.z;
    ctx.f2.f64 = -Real(TlsSlot(ctx, tls::kPhysicsConstants));
    ctx.f3.f64 = Real(kind + 48);
    ctx.f4.f64 = Real(kind + 52);
    ctx.f5.f64 = higher;
    Call(ctx, base, arrival_acceleration_get);
    const double lift = ctx.f1.f64;

    // Each engine: which force it has, and where
    const auto Engine = [&](uint32_t index, uint32_t marker, uint32_t force, uint32_t place) {
        const uint32_t own = state + 20 + index * 16;
        Store32(frame.Address(4), own);  // the ninth to the thirteenth value, which have no registers
        Store32(frame.Address(12), own + 8);
        Store32(frame.Address(20), own + 32);
        Store32(frame.Address(28), own + 40);
        Store32(frame.Address(36), strongs + index * 4);
        ctx.f1.f64 = lift;
        Call(ctx, base, vtol_update_engine, state, vehicle, control, steer, 0u, marker, force, place);
    };
    const uint32_t firstForce = frame.Address(136), firstPlace = frame.Address(120), secondForce = frame.Address(152), secondPlace = spare;
    Engine(0, Load32(kind + 12), firstForce, firstPlace);
    Engine(1, Load32(kind + 16), secondForce, secondPlace);

    // Both forces together, and how they turn it around its middle
    const double less = -Single(Single(Real(data + 684) * Real(control + 108)) * Real(kHalf));
    const Vector middle = ReadVector(control + 96);
    const auto Add = [&](Vector& force, Vector& torque, uint32_t forceOf, uint32_t placeOf) {
        const Vector f = {Single(Real(forceOf) * less), Single(Real(forceOf + 4) * less), Single(Real(forceOf + 8) * less)};
        const Vector p = ReadVector(placeOf);
        const Vector r = {Single(p.x - middle.x), Single(p.y - middle.y), Single(p.z - middle.z)};
        force = {Single(force.x + f.x), Single(force.y + f.y), Single(force.z + f.z)};
        torque = {Single(torque.x + Single(f.z * r.y - Single(f.y * r.z))), Single(torque.y + Single(r.z * f.x - Single(f.z * r.x))),
                  Single(torque.z + Single(f.y * r.x - Single(r.y * f.x)))};
    };
    Vector force = ReadVector(forceAt), torque = ReadVector(torqueAt);
    Add(force, torque, firstForce, firstPlace);
    Add(force, torque, secondForce, secondPlace);
    WriteVector(forceAt, force);
    WriteVector(torqueAt, torque);
    // Each part of the physics hears how strongly it is driven
    for (int32_t i = 0; i < int32_t(Load32(Load32(control + 4) + 60)); ++i)
        StoreFloat(control + 304 + uint32_t(i) * 172, Real(data + 684));

    // The air slows it down {kind: +80 how much, +84 the most}
    if (Real(kind + 80) > zero || Real(kind + 84) > zero)
    {
        double fast = Length(v.x, v.y, v.z);
        if (std::fabs(fast) < Real(kAlmostNothing))
            fast = zero;
        const double part = Single(Real(kind + 80) * fast), slower = Single(part * part);
        if (fast != zero)
        {
            const double room = Single(Real(kind + 84) - slower), stops = Single(TicksPerSecond(ctx) * fast);
            double more = stops > room ? room : stops;
            if (!(more > zero))
                more = zero;
            const double all = -Single(more + slower), mass = Real(control + 108);
            WriteVector(forceAt, {Single(Single(v.x * all) * mass + force.x), Single(Single(v.y * all) * mass + force.y),
                          Single(Single(all * v.z) * mass + force.z)});
        }
    }
    // It stands itself upright
    Call(ctx, base, vector3d_angle_between_any, kUp, control + 36);
    const double tilt = std::fabs(ctx.f1.f64);
    const Vector up = ReadVector(control + 36);
    const Vector axis = {Single(up.y - Single(up.z * zero)), Single(Single(up.z * zero) - up.x), Single(up.x * zero - Single(up.y * zero))};
    const double length = Length(axis.z, axis.x, axis.y);
    if (!(std::fabs(length) < Real(kAlmostNothing)) && length != zero)
    {
        const double scale = Single(one / length);
        const Vector a = {Single(scale * axis.x), Single(axis.y * scale), Single(axis.z * scale)};
        ctx.f1.f64 = Single(Real(kind + 92) * tilt);
        ctx.f2.f64 = Real(kind + 88);
        Call(ctx, base, game_pow);
        const double much = Single(Single(Single(Real(kind + 96) * Real(data + 684)) * Single(ctx.f1.f64)) * Real(control + 108));
        WriteVector(torqueAt, {Single(much * a.x + torque.x), Single(a.y * much + torque.y), Single(a.z * much + torque.z)});
    }
    ctx.f1.f64 = zero;
    Call(ctx, base, vehicle_apply_forces, vehicle, control, 0u, 0u, forceAt, torqueAt, 0u);

    // Note how strong the engines were, for the last four ticks
    const auto ToByte = [](int32_t value) { return value <= 0 ? 0u : value < 255 ? uint32_t(value) : 255u; };
    const double most = Real(kLargestByte);
    const int32_t first = ppc::Fctiwz(Single(Real(strongs) * most)), second = ppc::Fctiwz(Single(Real(strongs + 4) * most));
    const uint32_t which = Now(ctx) & 3;
    Store8(state + 12 + which, ToByte(first));
    Store8(state + 16 + which, ToByte(second));
    // Over the ground it gets slower to the side, and the engines are shown as they are turned
    Call(ctx, base, vtol_apply_sideways_drag, vehicle);
    MoveEngineAnimation(ctx, base, vehicle, data, kind + 108, state + 92, functions, functions + 4, isActive);
    return ctx.r3.u32;
})

// Works out the force of one engine of such a vehicle, and turns the engine there.
//   In:  r3 not used; r4 the vehicle's handle; r5 what steers it; r6 how it is steered (forward, to the side); f1 how strong it must lift;
//        r8 the name of the engine's place; r9 where to put the force; r10 where to put its place; on the stack: how the engine is turned
//        and wants to be, how fast that changes, and where to put how strong it is, from 0 to 1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823761E0, vtol_update_engine, {
    constexpr uint32_t kDownwards = 0x82022518, kAlmostZero = 0x8203AA78;  // 0.3; 0.001
    const uint32_t vehicle = ctx.r4.u32, control = ctx.r5.u32, steer = ctx.r6.u32, marker = ctx.r8.u32, out = ctx.r9.u32;
    const uint32_t placeOut = ctx.r10.u32;
    const double lift = ctx.f1.f64;
    const uint32_t stack = ctx.r1.u32 + 84;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t vector = frame.Address(0), angles = frame.Address(16), matrix = frame.Address(80), found = frame.Address(160);
    const uint32_t down = frame.Address(32), ahead = frame.Address(44), left = frame.Address(56), turning = frame.Address(68);
    const uint32_t wanted = frame.Address(144);
    const uint32_t data = Data(ctx, vehicle), kind = Load32(TagData(Load32(data)) + 872);
    const double zero = Real(kZero), one = Real(kOne);
    // Without a place for the engine: no force, in the middle of the vehicle
    Copy(placeOut, control + 96, 12);
    Copy(out, kZeroVector, 12);
    if (int16_t(Call(ctx, base, object_markers_get, vehicle, marker, found, 1u, 0u)) != 1)
        return ctx.r3.u32;

    // The four things that it must do: lift, go forward, go to the side, turn
    const double goes = -Single(Real(kind + 72) * Real(steer)), slides = -Single(Real(steer + 4) * Real(kind + 68));
    StoreFloat(wanted, lift);
    StoreFloat(wanted + 4, goes);
    StoreFloat(wanted + 8, slides);
    Call(ctx, base, flyer_get_turn_speed, vehicle, control);
    const double turns = ctx.f1.f64;
    StoreFloat(wanted + 12, turns);

    // In which direction each of them pushes. "Forward" is where the driver looks, without up and down
    const auto Flat = [&](uint32_t to, uint32_t other) { Call(ctx, base, vector3d_normalize_with_fallback, to, other); };
    Copy(vector, data + 424, 8);
    StoreFloat(vector + 8, zero);
    Flat(vector, kForward);
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, vector, kUp);
    const Vector place = ReadVector(found + 96), middle = ReadVector(control + 96);
    WriteVector(vector, {Single(place.x - middle.x), Single(place.y - middle.y), Single(place.z - middle.z)});
    Copy(down, kDown, 12);
    Copy(ahead, matrix + 4, 12);
    Copy(left, matrix + 16, 12);
    Flat(vector, kLeft);
    const Vector r = ReadVector(vector);
    WriteVector(turning, {Single(r.y - Single(r.z * zero)), Single(Single(r.z * zero) - r.x), Single(r.x * zero - Single(r.y * zero))});
    Flat(turning, kDown);
    const Vector ways[4] = {ReadVector(down), ReadVector(ahead), ReadVector(left), ReadVector(turning)};
    // All four together give the direction in which it should push
    const auto Sum = [&](double d, double a, double l, double t) {
        return Single(d * lift + Single(t * turns + Single(l * slides + Single(a * goes))));
    };
    const Vector first = ReadVector(out);
    WriteVector(out, {Single(Sum(ways[0].x, ways[1].x, ways[2].x, ways[3].x) + first.x),
              Single(Sum(ways[0].y, ways[1].y, ways[2].y, ways[3].y) + first.y),
              Single(Sum(ways[0].z, ways[1].z, ways[2].z, ways[3].z) + first.z)});

    // Turn the engine into that direction, as the vehicle sees it
    Copy(vector, out, 12);
    StoreFloat(vector + 8, Single(Real(vector + 8) - Real(kDownwards)));
    Copy(matrix + 24, control + 12, 12);
    Copy(matrix + 12, control + 24, 12);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(matrix + i, Single(Real(control + 36 + i) * Real(kMinusOne)));
    Flat(vector, kDown);
    Call(ctx, base, matrix3x3_transform_vector_transposed, matrix, vector, vector);
    Call(ctx, base, vector3d_to_angles, angles, vector);
    // It turns only as far as the vehicle is driven
    const double strength = Real(data + 684);
    StoreFloat(angles + 4, Single(strength * Real(angles + 4)));
    StoreFloat(angles, Single(strength * Real(angles)));
    // Turn towards that direction, not all at once. A second set of angles follows the first
    const uint32_t now = Load32(stack);
    Call(ctx, base, vtol_turn_engines, vehicle, now, Load32(stack + 16), angles, 0u);
    Call(ctx, base, vtol_turn_engines, vehicle, Load32(stack + 8), Load32(stack + 24), now, 1u);

    // Then only that part of the force counts that goes in the direction of what it must do
    const uint32_t parts = vector;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const Vector o = ReadVector(out), w = ways[i];
        const double along = Single(w.x * o.x + Single(w.z * o.z + Single(w.y * o.y)));
        const double part = Single(along * Single(Sign(Real(wanted + i * 4))));
        StoreFloat(parts + i * 4, part);
        StoreFloat(parts + i * 4, ClampToUnit(part));
    }
    // Turning always counts fully
    StoreFloat(parts + 12, one);
    Copy(out, kZeroVector, 12);
    const double all[4] = {lift, goes, slides, turns};
    for (uint32_t i = 0; i < 4; ++i)
    {
        const double much = Single(Real(parts + i * 4) * all[i]);
        const Vector o = ReadVector(out), w = ways[i];
        WriteVector(out, {Single(w.x * much + o.x), Single(w.y * much + o.y), Single(w.z * much + o.z)});
    }
    const Vector o = ReadVector(out);
    const Vector force = {Single(o.x * strength), Single(o.y * strength), Single(o.z * strength)};
    WriteVector(out, force);

    // How strong is that, compared with the most that it must do?
    const double mostAhead = Real(kind + 72), side = Real(kind + 68), third = Real(kind + 56), larger = mostAhead > side ? mostAhead : side;
    if (const double most = third > larger ? third : larger; most > Real(kAlmostZero))
    {
        const uint32_t strongAt = Load32(stack + 32);
        const double strong = Single(Length(force.z, force.x, force.y) / most);
        StoreFloat(strongAt, strong);
        StoreFloat(strongAt, ClampToUnit(strong));
    }
    // The force works a bit below the engine and behind its jet
    const Vector f = ReadVector(out);
    Copy(angles, out, 12);
    const double length = Length(f.z, f.y, f.x);
    Vector way;
    if (std::fabs(length) < Real(kAlmostNothing))
    {
        Copy(angles, kDown, 12);
        way = ReadVector(angles);
    }
    else
    {
        const double scale = Single(one / length);
        way = {Single(scale * f.x), Single(f.y * scale), Single(f.z * scale)};
    }
    const double below = -Real(kind + 76);
    const Vector up = ReadVector(control + 36);
    const Vector from = {Single(up.x * below + place.x), Single(up.y * below + place.y), Single(up.z * below + place.z)};
    WriteVector(placeOut, {Single(below * way.x + from.x), Single(way.y * below + from.y), Single(way.z * below + from.z)});
    return ctx.r3.u32;
})

// Counts for how long a character does something, and in the first 0.2 seconds lets its body go on with that.
//   In:  r3 the unit's handle {.., +682 for how many ticks}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82378F20, biped_count_first_ticks, {
    const uint32_t unit = ctx.r3.u32, entry = ObjectEntry(ctx, unit), data = Load32(entry + 12);
    // Only a character with legs
    if ((ShiftBit(Load8(entry + 3)) & 1) == 0)
        return 1;
    ppc::FlushModeOff flushModeOff(ctx);
    // That time is over
    if (!(Single(TickSeconds(ctx) * Single(double(Byte(data + 682)))) < Real(kFifth)))
        return 1;
    GuestFrame frame(ctx, base, 32);
    // Its weight presses on what it stands on
    Call(ctx, base, biped_weigh_down_vehicle, unit, 0u);
    Store8(data + 682, Load8(data + 682) + 1);
    return 1;
})

// Lets a character jump over something.
//   In:  r3 the unit's handle; r4 what {.., +4 where, +16 in which direction, +28 two numbers to keep}
//   Out: r3 = 1 if it began
H3_REPLACE_INT(8237BE20, action_vault_begin, {
    constexpr uint32_t kTask = 37, kAnimation = 279, kState = 40, kNext = 84, kWord = h3::native::cries::kLift, kWhy = 11;
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t task = frame.Address(0);
    // What the movement needs: the animation, where it jumps to, and in which direction
    Store8(task + 1, 0);
    Store8(task, 1);
    Copy(task + 20, what + 4, 12);
    Store32(task + 8, kState);
    Store32(task + 4, kTask);
    Store32(task + 12, kAnimation);
    Store32(task + 16, kNext);
    Copy(task + 32, what + 16, 12);
    if (Call(ctx, base, motor_submit_task, unit, task) == 0)
        return 0;
    // Two numbers for the steps that follow
    const uint32_t data = Data(ctx, unit), motor = ListIn(data, 362);
    Copy(motor + 92, what + 28, 8);
    // It also makes a sound for that
    if (IsUnit(uint32_t(Byte(data + 154))))
        Call(ctx, base, unit_cry_if_silent, unit, kWord, kNone, kWhy, 0u);
    return 1;
})

// Lets a character pull itself up on something.
//   In:  r3 the unit's handle; r4 what {a number, +4 where, +16 in which direction, +28 two numbers to keep}
//   Out: r3 = 1 if it began
H3_REPLACE_INT(8237BFE0, action_hoist_begin, {
    constexpr uint32_t kTask = 38;
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t place = frame.Address(0), task = frame.Address(16);
    // How high it is decides which of the animations fits
    Store8(task, 0);
    Store8(task + 1, 0);
    Call(ctx, base, object_get_origin, unit, place);
    ctx.f1.f64 = Single(Real(what + 12) - Real(place + 8));  // how high is it?
    const uint32_t animation = Call(ctx, base, actor_object_get_hoist_type, unit);
    // What the movement needs: the animation, where the edge is, and in which direction
    Store32(task + 4, kTask);
    Store32(task + 8, Load32(what));
    Store32(task + 12, animation);
    Copy(task + 16, what + 4, 12);
    Store8(task, 1);
    Copy(task + 28, what + 16, 12);
    if (Call(ctx, base, motor_submit_task, unit, task) == 0)
        return 0;
    // Two numbers for the steps that follow
    Copy(ListIn(Data(ctx, unit), 362) + 92, what + 28, 8);
    return 1;
})

// Waits some ticks and then shows an effect.
//   In:  r3 the unit's handle
//   Out: r3 = 1 while it waits, 0 when it is over
H3_REPLACE_INT(8237CB68, action_emit_ai_update, {
    const uint32_t data = Data(ctx, ctx.r3.u32), motor = ListIn(data, 362);  // {.., +72 how many ticks, +74 what, +76 and +78 where}
    // Nothing is waited for
    if (Short(motor + 72) <= 0)
        return 1;
    const int32_t left = int16_t(Short(motor + 72) - 1);
    // One tick less
    Store16(motor + 72, uint32_t(left));
    if (left > 0)
        return 1;
    GuestFrame frame(ctx, base, 16);
    // Only if the creature is still alive
    if (!Bit(Load32(data + 276), 2))
        Call(ctx, base, squad_place_members, Short(motor + 74), uint32_t(Load16(motor + 76)), uint32_t(Load16(motor + 78)), 1u, 1u, 0u, 0u);
    // It is done, so it can't come twice
    Store16(motor + 74, 0xFFFF);
    Store16(motor + 78, 0xFFFF);
    return 0;
})

// Lets a character change into another shape (a corpse that the parasite takes over).
//   In:  r3 the unit's handle; r4 how {the action, +4 the new character's tag, +8 a new outfit or -1, +12 and +13 two bytes to keep, +14
//        from which side, +15 1: its computer-controlled mind changes too}
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(8237D080, action_transform_begin, {
    constexpr uint32_t kTask = 35, kState = 138, kStops = 3, kActorSize = 2700;
    constexpr uint32_t kAnimations[4] = {851, 853, 849, 854};
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, unit), motor = ListIn(data, 362);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t task = frame.Address(0);
    // Keep for the end what it becomes
    Store32(motor + 84, Load32(how + 4));
    Store8(motor + 88, Load8(how + 12));
    Store8(motor + 89, Load8(how + 13));
    Store8(motor + 90, Load8(how + 15));
    // There is an animation for each side from which it is attacked
    const uint32_t side = uint32_t(Byte(how + 14)), animation = kAnimations[side < 3 ? side : 3];
    Store8(task, 0);
    Store8(task + 1, 0);
    // Whatever it does now ends
    if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, kStops); slot != 0)
        Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    // What the movement needs
    Store32(task + 16, animation);
    Store8(task + 25, 0);
    Store8(task + 24, 0);
    Store32(task + 8, Load32(how));
    StoreFloat(task + 20, Real(kFifth));
    Store32(task + 4, kTask);
    Store32(task + 12, kState);
    Store8(task, 1);
    if (Call(ctx, base, motor_submit_task, unit, task) == 0)
        return 0;
    Store32(motor + 84, Load32(how + 4));
    if (const uint32_t outfit = Load32(how + 8); outfit != kNone)
        Call(ctx, base, object_attachment_add, unit, kStops, outfit);
    const uint32_t actor = Load32(data + 364);
    // A player has no such mind
    if (actor == kNone || Load8(how + 15) == 0)
        return 1;
    // From now on it is on the side of its new shape
    const uint32_t shape = Load32(how + 4), entry = Load32(TlsSlot(ctx, kActors) + 68) + (actor & 0xFFFF) * kActorSize;
    const uint32_t character = TagData(Load32(TagData(shape) + 32));
    Call(ctx, base, actor_change_squad, actor, kNone);
    Call(ctx, base, actor_set_team, actor, uint32_t(Load16(character + 252)));
    Store32(entry + 92, shape);
    return 1;
})

// Lets a character crouch down before it leaps at somebody, the lower the more it looks at the target.
//   In:  r3 the unit's handle; r4 how {.., +4 where to, +16 with which speed, .., in all 52 bytes}
//   Out: r3 = 1 if that began; 0 if it leaps at once
H3_REPLACE_INT(8237D510, action_leap_anticipation_begin, {
    constexpr uint32_t kAction = 32, kLeap = 33, kAnimation = 871, kOther = 188, kShort = 0x8202AEE0;  // the last: 0.27 seconds
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, entry = ObjectEntry(ctx, unit);
    if ((ShiftBit(Load8(entry + 3)) & 1) == 0)
        return 0;
    const uint32_t data = Load32(entry + 12);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t way = frame.Address(0), vector = frame.Address(16), task = frame.Address(32), leap = frame.Address(96);
    const double zero = Real(kZero);
    // Keep where it leaps to, and how fast
    Copy(data + 1504, how + 4, 12);
    Copy(data + 1516, how + 16, 12);
    Call(ctx, base, object_get_origin, unit, vector);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(data + 1504 + i) - Real(vector + i)));
    Call(ctx, base, vector3d_normalize, way);
    // Is there an animation for getting ready? First one for its weapon, then a general one
    bool begins = false;
    if (ctx.f1.f64 > zero)
    {
        Store8(task, 0);
        Store8(task + 1, 0);
        for (const uint32_t weapon : {kUsual, kOther})
        {
            ctx.f1.f64 = Real(kShort);
            Call(ctx, base, motor_wish_leap_anticipation, task, kAction, weapon, kAnimation, 0u, way);
            begins = Call(ctx, base, motor_submit_task, unit, task) != 0;
            if (begins)
                break;
        }
    }
    if (!begins)
    {
        // None: it leaps at once
        Call(ctx, base, memory_copy, leap, how, 52u);
        Store32(leap, kLeap);
        Call(ctx, base, object_submit_action, unit, leap);
        return 0;
    }
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, kAction);
    if (slot == 0)
        return 1;
    const uint32_t animation = Call(ctx, base, object_get_definition_of_record, unit, slot);
    if (animation == 0)
        return 1;
    // {tag: +1180 and +1184 how directly it must fly there to begin at the first or the last picture}
    const uint32_t tag = TagData(Load32(data));
    if (!(Real(tag + 1184) > zero))
        return 1;
    Call(ctx, base, object_get_velocities, unit, vector, 0u);
    double along = zero;
    // How much does it move into that direction already, compared with the speed of the leap?
    const uint32_t length = frame.Address(28);
    if (True(Call(ctx, base, unit_plan_leap, unit, how + 4, how + 16, 0u, way, length)) && Real(length) > Real(kAlmostNothing))
    {
        const Vector w = ReadVector(way), v = ReadVector(vector);
        along = Single(Single(v.x * w.x + Single(w.y * v.y + Single(w.z * v.z))) / Real(length));
    }
    const double least = Real(tag + 1180);
    // Not enough: the animation plays from the beginning
    if (!(along > least))
        return 1;
    // Otherwise a part of it is left out, the more the faster it is
    const double range = Single(Real(tag + 1184) - least), one = Real(kOne);
    double where = one;
    if (range > Real(kAlmostNothing))
    {
        where = Single(Single(along - least) / range);
        if (where > zero && !(where < one))
            where = one;
        else if (!(where > zero) || !(where > Real(kAlmostNothing)))
            return 1;
    }
    Call(ctx, base, animation_channel_check_last_frame, animation);
    ctx.f1.f64 = where;
    Call(ctx, base, animation_channel_set_fraction, animation);
    return 1;
})

// Lets a character reload the weapon in one of its hands.
//   In:  r3 the unit's handle; r4 the action; r5 which hand; r6 which magazine
//   Out: r3 = 1 if it began
// (name unconfirmed)
H3_REPLACE_INT(8237F0E0, action_reload_begin, {
    constexpr uint32_t kReloads = 8, kTask = 27, kFirst = 2, kFirstLeft = 468, kNoAnimation = 2,
        kShort = 0x8202AEE0;  // the last: 0.27 seconds
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32, hand = ctx.r5.u32, magazine = ctx.r6.u32;
    const uint32_t data = Data(ctx, unit), motor = ListIn(data, 362), isSecond = magazine != 0 ? 1 : 0;
    const uint32_t bits = hand == 0 ? 4 : 8, state = hand == 0 ? 0 : 3, animation = (hand == 0 ? kFirst : kFirstLeft) + isSecond;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // Not if its hands do something more important, or if they are busy
    Store32(motor, Load32(motor) & ~kReloads);
    if (!True(Call(ctx, base, motor_action_may_begin, unit, action, bits)))
        return 0;
    const uint32_t unitNow = Data(ctx, unit);
    if ((Load8(unitNow + 372) & 1) != 0)
        return 0;
    // Is there a weapon in this hand, and can it be loaded?
    const int32_t slot = Byte(unitNow + 602 + hand);
    if (slot == -1)
        return 0;
    const uint32_t weapon = Load32(unitNow + uint32_t(slot + 152) * 4);
    if (weapon == kNone || !True(Call(ctx, base, weapon_begin_reload, weapon, magazine)))
        return 0;
    Call(ctx, base, unit_stop_zoom, unit, 0u);  // look normally again, not through the sight
    // Some weapons load without a movement
    if (Load16(Data(ctx, weapon) + 564 + uint32_t(int32_t(int16_t(magazine))) * 24) == kNoAnimation)
    {
        Call(ctx, base, motor_stop_slots, unit, bits, bits);
        return 1;
    }
    const uint32_t task = frame.Address(0);
    Store8(task + 1, 0);
    Store32(task + 8, action);
    Store32(task + 12, animation);
    Store32(task + 16, state);
    StoreFloat(task + 20, Real(kShort));
    Store32(task + 4, kTask);
    Store8(task, 1);
    // The mark is only there while the movement begins: whoever is asked meanwhile sees that it is this one
    Store32(motor, Load32(motor) | kReloads);
    Call(ctx, base, motor_submit_task, unit, task);
    Store32(motor, Load32(motor) & ~kReloads);
    return 1;
})
