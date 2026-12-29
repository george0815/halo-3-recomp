// Projectiles and weapons: how a projectile flies, bounces and goes off, how a weapon fires, is charged, reloaded and filled up, and how a
// character's or vehicle's bones follow what it does.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_objects.h"
#include "types/string_names.h"
#include "types/weapon_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C3FF0, game_get_value_for_difficulty);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D5BC8, user_first_controller_get);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D8608, vector3d_signed_angle);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820DB930, vehicle_update_animations_by_type);
H3_GAME_FUNCTION(820DBA18, animation_graph_iterator_next);
H3_GAME_FUNCTION(820DBAD8, animation_state_record_clear_stopped);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820ED798, animation_channel_start_playing);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F68C0, user_first_with_player);
H3_GAME_FUNCTION(820F7D68, vector3d_perpendicular);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FAC38, ai_note_event_at);
H3_GAME_FUNCTION(820FC000, projectile_play_flyby_sound);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FC488, object_new_attachments);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(820FE1F0, quaternion_multiply);
H3_GAME_FUNCTION(821077C0, object_stays_in_level);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(821ECBA0, matrix3x3_orthonormalize);
H3_GAME_FUNCTION(821ECCD0, matrix4x3_from_point_and_axes);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82234020, effect_start_at_marker);
H3_GAME_FUNCTION(82238100, effect_send_places);
H3_GAME_FUNCTION(8223B460, effect_marked_locations_set);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(8228E7A8, animation_find);
H3_GAME_FUNCTION(8228ED80, animation_channel_find_by_kind);
H3_GAME_FUNCTION(8228F1A8, animations_restart);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231ACF8, object_wake_physics);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82321558, unit_apply_placement);
H3_GAME_FUNCTION(82322390, object_set_player_timers);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82337350, object_hit_from_outside);
H3_GAME_FUNCTION(8233ED38, object_get_wavering_target);
H3_GAME_FUNCTION(82340400, object_make_ground_effects);
H3_GAME_FUNCTION(82340E38, projectile_hit);
H3_GAME_FUNCTION(82342640, projectile_set_spin);
H3_GAME_FUNCTION(823429E8, projectile_find_hit);
H3_GAME_FUNCTION(82342EA0, projectile_try_to_combine);
H3_GAME_FUNCTION(823430B0, projectile_do_damage);
H3_GAME_FUNCTION(823432E0, projectile_detonate);
H3_GAME_FUNCTION(82343C08, projectile_begin_detonation_effect);
H3_GAME_FUNCTION(82343E00, projectile_show_impact);
H3_GAME_FUNCTION(82345060, object_get_stored_vector_in_world);
H3_GAME_FUNCTION(82345FC8, unit_place_beside_vehicle);
H3_GAME_FUNCTION(82347590, biped_put_upright);
H3_GAME_FUNCTION(823476E8, unit_begin_dead_movement);
H3_GAME_FUNCTION(82347760, unit_begin_usual_movement);
H3_GAME_FUNCTION(8234AC10, weapon_wait_for_host_numbers);
H3_GAME_FUNCTION(8234B158, weapon_can_be_dual_wielded);
H3_GAME_FUNCTION(8234B8C0, weapon_definition_can_run_out);
H3_GAME_FUNCTION(8234C9F8, weapon_try_reload);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234E2F8, weapon_trigger_reset);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(82352F98, unit_speak);
H3_GAME_FUNCTION(82353DB8, animation_advance);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(8235A378, player_begin_aim_effect);
H3_GAME_FUNCTION(82361D58, unit_get_animation_end);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(823AB290, network_tell_detonation);
H3_GAME_FUNCTION(823AB750, unit_tell_pickup);
H3_GAME_FUNCTION(823AC9D8, object_ask_for_refresh);
H3_GAME_FUNCTION(8251DF08, actor_prop_target_counter_update);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace weapon_kinds = h3::native::weapon_kinds;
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
    constexpr uint32_t kUnitTypes = 0x1003;
    constexpr uint32_t kUp = 0x8203AAE4, kForward = 0x8203AACC;
    constexpr uint32_t kTenth = 0x82022DBC, kMinusOne = 0x82032938;
    constexpr uint32_t kUsual = 226;               // the name of an animation "for any" weapon or way of moving

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsUnit(uint32_t type) { return (ShiftBit(type) & kUnitTypes) != 0; }
    // How long one tick is in seconds, how many a second has, and which one it is now
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }
    int32_t Now(const PPCContext& ctx) { return int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)); }
    // The nearest whole number of ticks for a time in seconds
    int32_t ToTicks(const PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(uint32_t(h3::native::cseries::ppc::Fctiwz(Single(seconds * perSecond + Real(kHalf)))));
    }
    // Only a guest in somebody else's game: the host decides what happens there
    bool IsGuest(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }
    // The object that an object hangs on in the end: itself, or the outermost one
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t outermost = object;
        for (uint32_t i = object; i != kNone; i = Load32(Data(ctx, i) + 16))
            outermost = i;
        return outermost;
    }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }

    using namespace h3::native::cseries::vectors;

    double Sign(double value) { return value == Real(kZero) ? 0.0 : value < Real(kZero) ? -1.0 : 1.0; }

    // Projectiles: +356 what becomes of them: 0 it flies, 1 it goes off, 2 it vanishes. It only ever goes up
    void Become(const PPCContext& ctx, uint32_t projectile, int32_t state)
    {
        const uint32_t data = Data(ctx, projectile);
        if (Byte(data + 356) < state)
            Store8(data + 356, uint32_t(state));
    }
    // Guests keep projectiles that the host knows about, until the host says what happens
    bool HostDecides(const PPCContext& ctx, uint32_t object) { return IsGuest(ctx) && Load32(Data(ctx, object) + 208) != kNone; }
    // From 0 to 1: how far a projectile has gone on the way from its first to its last speed
    double Progress(uint32_t data, uint32_t tag)
    {
        return ClampToUnit(Single(-(Real(tag + 600) * Real(data + 444) - Real(data + 484)) * Real(tag + 608)));
    }
    // Weapons: their magazines (24 bytes each, +6 how many more shots, +10 how many are loaded) and barrels (52 bytes each)
    uint32_t Magazine(uint32_t data, uint32_t index) { return data + 564 + index * 24; }
    uint32_t Barrel(uint32_t data, uint32_t index) { return data + 436 + index * 52; }
}

// Moves a projectile for one tick: it turns to its target, gets faster or slower, falls, hits things and bounces off, up to ten times per
// tick. At the end it may go off, or vanish.
//   In:  r3 the projectile's handle; r4 passed on to what happens when it hits. In its data: +84 the place, +96 forward, +108 up, +120 the
//        speed, +352 bits (3 it lies still, 5 its time runs, 8 no steering, 11 it hit something, 14 it sticks), +356 what becomes of it,
//        +380 its target, +412 and +420 two clocks and how fast they run, +428 how long it flies (from 0 to 1), +436 and +440 how far it
//        flew, +444 to +484 its speed and steering, +502 how many ticks
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233F130, projectile_move, {
    constexpr uint32_t kLastTarget = 0x8273D21C, kStrongHit = 0x82022518;          // the last: 0.3
    constexpr uint32_t kTimeRuns = 0x20, kHasHit = 0x800, kHitHard = 4, kWasSeen = 0x00040000;
    constexpr int32_t kMostBounces = 10;
    constexpr uint32_t kExplodes = 1, kVanishes = 2, kAimSkill = 19;
    const uint32_t projectile = ctx.r3.u32, how = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t goesOff = frame.Address(0), isInWater = frame.Address(1), speedAt = frame.Address(8), up = frame.Address(24);
    const uint32_t forward = frame.Address(40), newPlace = frame.Address(72), reached = frame.Address(120), moved = frame.Address(152);
    const uint32_t hit = frame.Address(208), turned = frame.Address(232);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const uint32_t data = Data(ctx, projectile), tag = TagData(Load32(data)), place = data + 84;

    Store32(kLastTarget, kNone);
    Store8(goesOff, 0);
    Store8(isInWater, 0);
    double left = TickSeconds(ctx);
    StoreFloat(data + 428, Single(Real(data + 432) + Real(data + 428)));
    Store16(data + 502, Load16(data + 502) + 1);

    // When does its time begin to run? At once, or after it hit something, or lies still...
    const uint32_t bits = Load32(data + 352);
    const int32_t rule = Short(tag + 252);
    bool runs = rule == 1 ? Bit(bits, 2) : rule == 2 ? Bit(bits, 4) : rule == 3 ? Bit(bits, 11) : true;
    runs = runs || Bit(bits, 5) || Bit(bits, 3);
    if (runs)
    {
        if (!Bit(bits, 5))
            Store32(data + 352, Load32(data + 352) | kTimeRuns);
        const double armed = Single(Real(data + 424) + Real(data + 420));
        StoreFloat(data + 420, armed);
        if (!(armed < one))
            Call(ctx, base, projectile_try_to_combine, projectile);
        const double life = Single(Real(data + 416) + Real(data + 412));
        StoreFloat(data + 412, life);
        if (!(life < one))
            Become(ctx, projectile, kExplodes);
    }

    bool wasHeard = false, wentTooFar = false;
    uint32_t hitObject = kNone;
    int32_t bounces = 0;
    // Each time around it flies to the next thing that it hits, or to the end of the tick
    while (left > zero)
    {
        if (const int32_t state = Byte(data + 356); state != 0)
            if (state != 1 || Real(data + 432) == zero || !(Real(data + 428) < one))
                break;
        if (Bit(Load32(data + 352), 3) || Bit(Load32(data + 172), 9) || Bit(Load32(data + 352), 14) || Load32(data + 16) != kNone)
            break;
        bool hasMoved = false;
        const Vector speed = ReadVector(data + 120);
        Copy(speedAt, data + 120, 12);
        Store16(frame.Address(240), 0xFFFF);
        double fast = Single(std::sqrt(Single(speed.z * speed.z + Single(speed.x * speed.x + Single(speed.y * speed.y)))));

        // Turn to the target
        const auto Steer = [&] {
            const uint32_t target = Load32(data + 380);
            ctx.r3.u64 = target;
            if (target == kNone || Call(ctx, base, object_try_and_get_and_verify_type, target, kNone) == 0 || !(Real(data + 476) > zero))
                return;
            const double turnsAtEnd = Real(tag + 596);
            double turn = Single(Single(Real(data + 476) - turnsAtEnd) * Progress(data, tag) + turnsAtEnd);
            const uint32_t handle = Load32(data + 380);
            ctx.r3.u64 = handle;
            if (IsUnit(uint32_t(Byte(Data(ctx, handle) + 154))))
            {
                // Tell the unit that something comes, and aim less well at players in easy games
                Call(ctx, base, object_set_player_timers, handle, projectile, Bit(Load32(tag + 248), 12) ? 12u : 13u);
                if (Load32(Data(ctx, Load32(data + 380)) + 380) != kNone)
                {
                    Call(ctx, base, game_get_value_for_difficulty, kAimSkill);
                    turn = Single(ctx.f1.f64 * turn);
                }
            }
            const uint32_t aim = frame.Address(184), way = frame.Address(136), axis = frame.Address(168);
            Call(ctx, base, object_get_wavering_target, projectile, aim);
            const Vector to = {Single(Real(aim) - Real(place)), Single(Real(aim + 4) - Real(place + 4)),
                               Single(Real(aim + 8) - Real(place + 8))};
            const Vector v = ReadVector(data + 120);
            WriteVector(way, to);
            WriteVector(axis, {Single(to.z * v.y - Single(to.y * v.z)), Single(v.z * to.x - Single(to.z * v.x)),
                       Single(to.y * v.x - Single(v.y * to.x))});
            // Some lose the target when it is behind them
            if (!Bit(Load32(tag + 248), 8))
                if (!(Single(to.x * v.x + Single(v.z * to.z + Single(v.y * to.y))) > zero))
                    return;
            Call(ctx, base, vector3d_normalize, axis);
            if (!(ctx.f1.f64 > zero))
                return;
            const double angle = Single(turn * left);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            ctx.f1.f64 = Single(ctx.f1.f64);
            ctx.f2.f64 = cosine;
            Call(ctx, base, vector3d_rotate_about_axis, speedAt, axis);
            if (!Bit(Load32(tag + 248), 6))
                return;
            // Its front turns at once, whatever its speed does
            const uint32_t front = frame.Address(104), top = frame.Address(88);
            Copy(front, way, 12);
            Copy(top, data + 108, 12);
            Call(ctx, base, vector3d_normalize, front);
            const Vector f = ReadVector(front), u = ReadVector(top);
            const Vector side = {Single(u.z * f.y - Single(f.z * u.y)), Single(f.z * u.x - Single(u.z * f.x)),
                                 Single(u.y * f.x - Single(f.y * u.x))};
            WriteVector(top, {Single(side.y * f.z - Single(side.z * f.y)), Single(side.z * f.x - Single(f.z * side.x)),
                      Single(f.y * side.x - Single(side.y * f.x))});
            Call(ctx, base, vector3d_normalize, top);
            Call(ctx, base, object_move_and_tell, projectile, 0u, front, top, 0u, 0u);
        };
        Steer();

        // Get faster or slower. "middle" is the speed on average until the end of this tick
        Vector middle = speed;
        if (!Bit(Load32(data + 352), 8))
        {
            const double first = Real(tag + 572), last = Real(tag + 576);
            if (first == zero || last == zero)
            {
                // (read again: the calls for turning may have changed it)
                Copy(speedAt, data + 120, 12);
                middle = ReadVector(data + 120);
            }
            else
            {
                const double clock = Real(data + 444), now = Real(data + 484);
                const Vector f = ReadVector(data + 96), v = ReadVector(speedAt);
                const double along = Single(f.y * v.y + Single(f.x * v.x + Single(f.z * v.z)));
                const double wanted = Single(Single(Single(last - first) * Progress(data, tag) + first) * clock);
                double next = Single(Single(wanted - Real(data + 480)) + along);
                if (last > first ? !(next < last) : !(next > last))
                    next = last;
                const double more = Single(next - along);
                StoreFloat(data + 480, wanted);
                StoreFloat(data + 484, Single(wanted * left + now));
                const Vector faster = {Single(f.x * more + v.x), Single(f.y * more + v.y), Single(f.z * more + v.z)}, old = ReadVector(data + 120);
                WriteVector(speedAt, faster);
                middle = {Single(Single(old.x + faster.x) * half), Single(Single(old.y + faster.y) * half),
                          Single(Single(old.z + faster.z) * half)};
                const double length =
                    Single(std::sqrt(Single(faster.x * faster.x + Single(faster.z * faster.z + Single(faster.y * faster.y)))));
                fast = Single(Single(length + fast) * half);
                // One without a range vanishes when it flew as far as it should
                if (Real(tag + 280) == zero && Real(tag + 272) == zero && !(Real(data + 436) < Real(data + 448)))
                    Become(ctx, projectile, kVanishes);
            }
        }

        // Fall
        Vector v = ReadVector(speedAt);
        const double weight = Real(tag + (Bit(Load32(data + 4), 3) ? 560 : 548));
        const double falls = Single(Single(Real(TlsSlot(ctx, tls::kPhysicsConstants)) * weight) * left);
        v.z = Single(v.z - falls);
        StoreFloat(speedAt + 8, v.z);
        middle.z = Single(-(falls * half - middle.z));

        // Does it get to the end of its range before? {tag: +280 when it goes off, +284 the furthest}
        double part = one;
        bool ends = false;
        const auto Limit = [&](double range, double flown) {
            if (range == zero)
                return;
            const double way = Single(fast * left);
            if (!(Single(way + flown) > range))
                return;
            part = fast == zero ? zero : Single(Single(range - flown) / way);
            wentTooFar = ends = true;
        };
        Limit(Real(tag + 280), Real(data + 436));
        Limit(Real(tag + 284), Real(data + 440));
        if (!(part > zero))
            part = zero;
        if (ends && !(Bit(Load32(tag + 248), 19) && part > zero))
            Become(ctx, projectile, kExplodes);

        // Where it would be then. Is something in the way?
        const double seconds = Single(part * left);
        WriteVector(newPlace, {Single(seconds * middle.x + Real(place)), Single(seconds * middle.y + Real(place + 4)),
                       Single(seconds * middle.z + Real(place + 8))});
        uint32_t bounced = 0;
        bool hasHit = false;
        if (bounces == kMostBounces)
            Become(ctx, projectile, kExplodes);
        else if (Load8(data + 356) != kVanishes)
        {
            hasMoved = true;
            hasHit = True(Call(ctx, base, projectile_find_hit, projectile, newPlace, hit));
        }
        if (hasHit)
        {
            // {+4 on which part of the way, +8 the place, +44 how steep, +60 the object}. Its speed when it hits:
            const double at = Real(hit + 4);
            const Vector old = ReadVector(data + 120);
            left = Single(Single(one - at) * left);
            Store32(data + 352, Load32(data + 352) | kHasHit);
            WriteVector(speedAt, {Single(Single(v.x - old.x) * at + old.x), Single(Single(v.y - old.y) * at + old.y),
                          Single(Single(v.z - old.z) * at + old.z)});
            if (Real(hit + 44) > Real(kStrongHit))
                Store32(data + 352, Load32(data + 352) | kHitHard);
            if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
                Call(ctx, base, actor_prop_target_counter_update, projectile, Load32(hit + 60));
            ++bounces;
            ctx.f1.f64 = left;
            bounced = Call(ctx, base, projectile_hit, projectile, hit, newPlace, speedAt, how, 0u, uint32_t(bounces), goesOff);
            hitObject = Load32(hit + 60);
            if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
                Call(ctx, base, ai_note_event_at, projectile, hit + 8, 2u, uint32_t(Load16(tag + 254)));
            v = ReadVector(speedAt);
            Copy(reached, hit + 8, 12);
        }
        else
        {
            left = zero;
            Copy(reached, newPlace, 12);
        }
        if (Load8(isInWater) == 0)
            Store8(isInWater, Call(ctx, base, object_make_ground_effects, projectile, reached));
        if (Bit(Load32(data + 352), 3) || !hasMoved)
            continue;

        // Move it there
        Copy(forward, data + 96, 12);
        Copy(up, data + 108, 12);
        const Vector way = {Single(Real(newPlace) - Real(place)), Single(Real(newPlace + 4) - Real(place + 4)),
                            Single(Real(newPlace + 8) - Real(place + 8))};
        WriteVector(moved, way);
        const double length = Single(std::sqrt(Single(way.y * way.y + Single(way.x * way.x + Single(way.z * way.z)))));
        const double flown = Single(Real(data + 436) + length), flownInAll = Single(length + Real(data + 440));
        StoreFloat(data + 436, flown);
        StoreFloat(data + 440, flownInAll);
        // A player who is near hears it fly by, once
        if (!wasHeard && Load32(tag + 460) != kNone)
            for (uint32_t user = Call(ctx, base, user_first_with_player); user != kNone; user = Call(ctx, base, user_next_with_player,
                user)) if (True(Call(ctx, base, projectile_play_flyby_sound, user, Load32(data + 192), Load32(tag + 460), place, moved,
                turned))) wasHeard = true;

        // Turn it: some always look where they fly, and some spin
        bool hasTurned = false;
        const auto Spin = [&](uint32_t what, uint32_t axis) {
            ctx.f1.f64 = Real(data + 464);
            ctx.f2.f64 = Real(data + 468);
            Call(ctx, base, vector3d_rotate_about_axis, what, axis);
        };
        if (Bit(Load32(tag + 248), 0) && (v.x != zero || v.y != zero || v.z != zero))
        {
            Copy(forward, speedAt, 12);
            Call(ctx, base, vector3d_normalize, forward);
            if (!(ctx.f1.f64 > zero))
                Copy(forward, data + 96, 12);
            else
            {
                const Vector f = ReadVector(forward), u = ReadVector(up);
                const Vector side = {Single(f.z * u.y - Single(u.z * f.y)), Single(u.z * f.x - Single(f.z * u.x)),
                                     Single(f.y * u.x - Single(u.y * f.x))};
                WriteVector(up, {Single(side.z * f.y - Single(side.y * f.z)), Single(f.z * side.x - Single(side.z * f.x)),
                         Single(side.y * f.x - Single(f.y * side.x))});
                Call(ctx, base, vector3d_normalize, up);
                if (ctx.f1.f64 == zero)
                    Call(ctx, base, vector3d_normalize, Call(ctx, base, vector3d_perpendicular, forward, up));
            }
            Spin(up, forward);
            hasTurned = true;
        }
        else if ((Load32(data + 352) & 1) != 0)
        {
            Spin(forward, data + 452);
            Spin(up, data + 452);
            hasTurned = true;
        }
        if (hasTurned)
        {
            // Make "up" exactly square to "forward" again
            Call(ctx, base, vector3d_normalize, forward);
            const Vector f = ReadVector(forward), u = ReadVector(up);
            const double off = -Single(f.x * u.x + Single(f.z * u.z + Single(u.y * f.y)));
            WriteVector(up, {Single(f.x * off + u.x), Single(f.y * off + u.y), Single(f.z * off + u.z)});
            Call(ctx, base, vector3d_normalize, up);
        }
        if (Load32(data + 16) == kNone)
        {
            Call(ctx, base, object_move_and_tell, projectile, newPlace, forward, up, turned, 0u);
            Call(ctx, base, object_set_velocities_and_wake, projectile, speedAt, 0u);
        }
        if (True(bounced))
        {
            // Its trails must not go straight through the corner {type (2: an effect), .., +4 its handle}
            const uint32_t list = ListIn(data, 324);
            const int32_t count = Short(data + 322) >> 3;
            for (int32_t i = 0; i < count; ++i)
            {
                const uint32_t effect = Load32(list + uint32_t(i) * 8 + 4), index = effect & 0xFFFF;
                if (Load8(list + uint32_t(i) * 8) != 2)
                    continue;
                ctx.r3.u64 = effect;
                const uint32_t effects = TlsSlot(ctx, tls::kEffects);
                if (effect == kNone || int32_t(index) >= int32_t(Load32(effects + 56)))
                    continue;
                const int32_t salt = Short(Load32(effects + 36) * index + Load32(effects + 68));
                if (salt != 0 && salt == int32_t(effect) >> 16)
                    Call(ctx, base, effect_send_places, effect, 0u);
            }
        }
    }

    // What becomes of it?
    int32_t state = Byte(data + 356);
    if (state == int32_t(kExplodes))
    {
        const bool isOver = (Load16(data + 352) & 1) != 0 || wentTooFar || Load8(goesOff) != 0 || Real(data + 432) == zero;
        if (isOver || !(Real(data + 428) < one))
        {
            if (HostDecides(ctx, projectile))
                Become(ctx, projectile, kVanishes);
            else
            {
                ctx.f1.f64 = left;
                Call(ctx, base, projectile_detonate, projectile, hitObject);
            }
            state = kVanishes;
        }
    }
    if (state == int32_t(kVanishes))
    {
        // If somebody steered it with a weapon, tell the weapon's barrels where it ended
        if (const uint32_t weapon = Load32(data + 388); weapon != kNone)
        {
            const uint32_t weaponData = Data(ctx, weapon);
            Call(ctx, base, object_get_origin, projectile, moved);
            const uint32_t weaponTag = TagData(Load32(weaponData));
            for (int32_t i = 0; i < int32_t(Load32(weaponTag + 1116)); ++i)
                Call(ctx, base, effect_marked_locations_set, Load32(weaponData + 484 + uint32_t(i) * 52), moved);
        }
        if (HostDecides(ctx, projectile))
            Call(ctx, base, object_set_hidden, projectile, 1u);  // only hide it
        else if (!Bit(Load32(data + 352), 19))
            Call(ctx, base, object_delete, projectile);
    }
    if ((Now(ctx) & 3) == 3)  // every fourth tick
        Store8(data + 357, 0);
    Store32(data + 352, Load32(data + 352) | kWasSeen);
    return ctx.r3.u32;
})

// Lets a projectile go off: an explosion or a hole in the wall, with its damage, light, sound and splinters. If enough needles of the same
// kind stick in somebody, they all go off together, much stronger.
//   In:  r3 the projectile's handle; r4 the object that it hit; r5 not used; f1 not used
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823432E0, projectile_detonate, {
    constexpr uint32_t kGoneOff = 0x1000, kCounted = 0x40, kLeftMark = 0x200;
    constexpr uint32_t kDown = 0x8203AB18, kWaysToWall = 0x82042D7C, kUsualMaterial = 0x827832DC;
    constexpr uint32_t kIsExplosion = 4104, kFromProjectile = 487;
    // What is shown: bits for the host to tell the others
    constexpr uint32_t kShowsEffect = 1, kShowsStrongEffect = 2, kShowsMark = 4, kShowsObject = 8, kIsInAir = 16;
    const uint32_t projectile = ctx.r3.u32, hitObject = ctx.r4.u32, data = Data(ctx, projectile);
    if (Bit(Load32(data + 352), 12))
        return projectile;  // once is enough
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 720);
    const uint32_t materialAt = frame.Address(16), sum = frame.Address(24), location = frame.Address(36), vector = frame.Address(40);
    const uint32_t place = frame.Address(56), forward = frame.Address(88), owner = frame.Address(104), damage = frame.Address(192);
    const uint32_t made = frame.Address(128);
    const uint32_t tag = TagData(Load32(data));
    const double strength = Real(data + 472), one = Real(kOne), zero = Real(kZero);
    uint32_t victim = kNone;
    bool isStrong = false, isInAir = true;
    Call(ctx, base, object_get_root_location, projectile, location);
    Store32(data + 352, Load32(data + 352) | kGoneOff);

    const uint32_t bits = Load32(data + 352);
    if (!IsGuest(ctx) && Bit(Load32(tag + 248), 3) && !Bit(bits, 6) && Bit(bits, 16) && Load32(data + 16) != kNone)
    {
        // How many of the same kind stick in the same object?
        const auto IsSame = [&](uint32_t other) { return Load32(other) == Load32(data) && !Bit(Load32(other + 352), 6); };
        const uint32_t first = Load32(Data(ctx, Load32(data + 16)) + 12);
        int32_t count = 0;
        for (uint32_t i = first; i != kNone; i = Load32(Data(ctx, i) + 8))
        {
            if (IsSame(Data(ctx, i)))
                ++count;
        }
        const int32_t together = Bit(bits, 17) ? count : Short(tag + 290);
        Copy(sum, kZeroVector, 12);
        double x = Real(sum), y = Real(sum + 4), z = Real(sum + 8);
        for (uint32_t i = first; i != kNone; i = Load32(Data(ctx, i) + 8))
        {
            const uint32_t other = Data(ctx, i);
            if (!IsSame(other))
                continue;
            if (count > Short(tag + 290))
            {
                // More than are needed: those go off soon, by themselves
                const uint32_t seed = TlsSlot(ctx, kRandomSeed);
                const double chance = NextRandomUnit(seed);
                StoreFloat(other + 412, Single(chance * Real(other + 412)));
                const double chance2 = NextRandomUnit(seed);
                StoreFloat(other + 428, Single(chance2 * Real(other + 428)));
            }
            else
            {
                Store32(other + 352, Load32(other + 352) | kCounted | kGoneOff);
                StoreFloat(other + 412, one);
                StoreFloat(other + 428, one);
                Call(ctx, base, object_get_origin, i, vector);
                x = Single(x + Real(vector));
                y = Single(y + Real(vector + 4));
                z = Single(z + Real(vector + 8));
            }
            --count;
        }
        // The explosion is in the middle of them
        const double part = Single(one / Single(double(together)));
        victim = Load32(data + 16);
        StoreFloat(sum, Single(part * x));
        StoreFloat(sum + 4, Single(y * part));
        StoreFloat(sum + 8, Single(z * part));
        Call(ctx, base, objects_detach, projectile);
        Copy(vector, data + 84, 12);
        Call(ctx, base, object_move_and_tell, projectile, sum, 0u, 0u, 0u, 0u);
        Call(ctx, base, object_stays_in_level, projectile, vector, Load32(data + 16));
        isStrong = true;
    }

    Call(ctx, base, object_get_origin, projectile, place);
    Call(ctx, base, object_get_orientation, projectile, forward, vector);
    if (const uint32_t object = Load32(tag + 420); object != kNone)
    {
        // Something is created there {+0 the place, +12 how it is turned, +28 its speed, +40 in which room}
        Copy(made, place, 12);
        Call(ctx, base, node_rotation_from_direction, made, forward);
        Store32(made + 40, Load32(location));
        Copy(made + 28, kZeroVector, 12);
        ctx.f1.f64 = one;
        Call(ctx, base, sound_start_at_place, object, made);
    }
    if (!IsGuest(ctx) && (Load8(Data(ctx, projectile) + 214) & 2) == 0)
    {
        // Damage what it sticks in
        const uint32_t damageTag = Load32(tag + (Bit(Load32(data + 352), 10) ? 544 : isStrong ? 440 : 372));
        if (!isStrong)
            victim = Load32(data + 16);
        if (victim != kNone && damageTag != kNone)
        {
            Store16(damage + 128, 0xFFFF);
            Call(ctx, base, object_placement_data_initialize, damage, damageTag);
            StoreFloat(damage + 84, strength);
            Store32(damage + 4, Load32(damage + 4) | kIsExplosion);
            Store8(damage + 136, Load8(tag + 424) << 2 | 2);
            Call(ctx, base, object_get_orientation, projectile, damage + 60, 0u);
            Call(ctx, base, object_get_origin, projectile, damage + 36);
            Copy(damage + 48, damage + 36, 12);
            Store16(damage + 130, Load16(data + 500));
            Copy(damage + 8, Data(ctx, projectile) + 192, 12);
            Call(ctx, base, object_cause_damage, damage, victim, kNone, kNone, kNone, 0u);
        }
    }

    // On which material does it go off? What it sticks in, or the floor if that is near, else in the air
    uint32_t shown = 0, material = Load16(data + 358);
    const double reach = Real(tag + 444);
    Store16(materialAt, material);
    if (Load32(data + 16) == kNone)
    {
        if (Bit(Load32(data + 172), 9))
            isInAir = false;
        else
        {
            material = Load16(kUsualMaterial);
            Store16(materialAt, material);
            if (reach != zero)
            {
                const uint32_t way = frame.Address(176), found = frame.Address(448);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(way + i, Single(Real(kWaysToWall + i) * reach));
                Store16(found + 32, 0xFFFF);
                if (True(Call(ctx, base, collision_test_vector, Whole{Load64(kLineTestShot)}, 1u, place, way, projectile, kNone, kNone, found)))
                {
                    material = Load16(found + 32);
                    Store16(materialAt, material);
                    isInAir = false;
                }
            }
        }
    }
    else
        isInAir = !Bit(Load32(tag + 248), 13);
    const uint32_t effect = Load32(tag + (isStrong ? 388 : isInAir ? 324 : 340));
    Copy(owner, Data(ctx, projectile) + 192, 12);
    if (material != 0xFFFF && !Bit(Load32(data + 352), 9))
    {
        // A mark on the wall
        Store32(data + 352, Load32(data + 352) | kLeftMark);
        shown = kShowsMark;
        Call(ctx, base, object_get_stored_vector_in_world, projectile, vector);
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, vector);
        Call(ctx, base, projectile_show_impact, Load32(data), place, forward, owner, material, vector, location);
    }
    if (effect != kNone && !Bit(Load32(data + 352), 21))
    {
        shown |= isStrong ? kShowsStrongEffect : kShowsEffect;
        uint32_t wall = 0;
        if (Load32(tag + 648) != 0)
        {
            // Look behind it, for blood on the wall for example {the place, +12 the direction, +24 487: from a projectile}
            const uint32_t distance = Load32(tag + 652), behind = frame.Address(72), found = frame.Address(352);
            Store16(found + 32, 0xFFFF);
            Copy(sum, data + 120, 12);
            Call(ctx, base, vector3d_normalize_with_fallback, sum, kDown);
            const double back = Single(Real(distance) * Real(kMinusOne));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(behind + i, Single(Real(place + i) + Single(Real(sum + i) * back)));
            const uint32_t isThere = Call(ctx, base, collision_test_between, Whole{Load64(kLineTestShot)}, place, behind,
                Load32(data + 372), projectile, found);
            Copy(made, True(isThere) ? found + 8 : behind, 12);
            Copy(made + 12, sum, 12);
            Store32(made + 24, kFromProjectile);
            wall = made;
        }
        const uint32_t kind = uint32_t(Load8(tag + 424)) << 2 & 0xFF;
        const uint32_t speed = Call(ctx, base, object_get_stored_vector_in_world, projectile, vector);
        Store32(frame.Address(4), location);  // the ninth and tenth values, which have no registers
        Store32(frame.Address(12), wall);
        Call(ctx, base, projectile_begin_detonation_effect, Load32(data), place, forward, speed, owner, kind, isStrong ? 1u : 0u,
            isInAir ? 1u : 0u);
    }
    if (Load32(tag + 420) != kNone)
        shown |= kShowsObject;
    if (const int32_t role = Byte(TlsSlot(ctx, kGame) + 20); role != 2 && role != 4 && shown != 0)
    {
        // Tell the others in the game
        if (isInAir)
            shown |= kIsInAir;
        const uint32_t speed = Call(ctx, base, object_get_stored_vector_in_world, projectile, vector);
        Call(ctx, base, network_tell_detonation, projectile, shown, materialAt, speed, location, shown >> 1 & 1);
    }
    // Damage everything around it, and give up what hangs on it. Characters nearby hear it
    ctx.f1.f64 = strength;
    Call(ctx, base, projectile_do_damage, projectile, place, isStrong ? 1u : 0u, 0u, forward, hitObject, 0u);
    Call(ctx, base, object_new_attachments, projectile);
    if (Real(tag + 264) > zero && Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        Call(ctx, base, ai_note_event_at, projectile, place, 3u, uint32_t(Load16(tag + 288)));
    return ctx.r3.u32;
})

// Lets a projectile (an arrow or a rocket) spin and turn in the air, so that its front follows the way that it flies, as feathers do.
//   In:  r3 the projectile's handle {.., +96 forward, +108 up, +120 the speed, +132 the spin}. Tag: +640 {+8 how fast it spins by itself,
//        +12 how fast that begins, +16, +20 and +24 how the air turns it, +32, +36, +40 and +44 the same after it hit something}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82344910, projectile_update_spin, {
    constexpr uint32_t kFastest = 0x8202A1A4;  // 4 units per second: faster ones don't turn faster
    const uint32_t projectile = ctx.r3.u32, data = Data(ctx, projectile), tag = TagData(Load32(data));
    // Most projectiles don't turn: their tag says nothing about it
    if (Load32(tag + 636) == 0)
        return projectile;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t air = Load32(tag + 640), forward = data + 96, spin = data + 132, first = frame.Address(0), second = frame.Address(16);
    const double one = Real(kOne), zero = Real(kZero);

    const auto InTheAir = [&] {
        // Not while it lies in something, or lies still
        if (Load32(data + 16) != kNone || Bit(Load32(data + 172), 9))
            return;
        // Around which axis does the front turn to where it flies?
        Copy(first, data + 120, 12);
        Call(ctx, base, vector3d_normalize, first);
        double fast = ctx.f1.f64;
        if (fast == zero)
            return;
        Vector f = ReadVector(forward);
        const Vector v = ReadVector(first);
        WriteVector(second, Cross(v, f));
        Call(ctx, base, vector3d_normalize, second);
        if (ctx.f1.f64 == zero)
            return;
        if (!(fast < Real(kFastest)))
            fast = Real(kFastest);
        Call(ctx, base, vector3d_angle_between_any, first, forward);
        // The larger the angle and the faster it flies, the stronger the air turns it
        const double angle = ctx.f1.f64, sign = Sign(angle), seconds = TickSeconds(ctx);
        ctx.f1.f64 = Single(std::fabs(angle) * Real(air + 16));
        ctx.f2.f64 = Real(air + 24);
        Call(ctx, base, game_pow);
        const double strong = Single(Single(Real(air + 20) * sign) * Single(ctx.f1.f64)), more = Single(Single(strong * seconds) * fast);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(spin + i, Single(Real(spin + i) + Single(Real(second + i) * more)));
        // Around its own length it spins at a certain speed; all other spin gets slower
        const Vector w = ReadVector(spin);
        f = ReadVector(forward);
        const double along = Single(f.x * w.x + Single(f.z * w.z + Single(f.y * w.y)));
        const Vector across = {Single(w.x - Single(f.x * along)), Single(w.y - Single(f.y * along)), Single(w.z - Single(f.z * along))};
        const double keeps = Single(one - ClampToUnit(Single(TickSeconds(ctx) * Real(air + 12)))), own = Real(air + 8);
        WriteVector(spin, {Single(Single(own * f.x) + Single(across.x * keeps)), Single(Single(f.y * own) + Single(across.y * keeps)),
                   Single(Single(f.z * own) + Single(across.z * keeps))});
        Call(ctx, base, projectile_set_spin, projectile);
    };
    InTheAir();

    if (!Bit(Load32(data + 172), 9) || !Bit(Load32(data + 352), 20))
        return ctx.r3.u32;
    // It hit something and didn't stop: it turns to the wall's direction (+360)
    const double minusOne = Real(kMinusOne);
    const Vector wall = {Single(Real(data + 360) * minusOne), Single(Real(data + 364) * minusOne), Single(Real(data + 368) * minusOne)};
    WriteVector(second, wall);
    WriteVector(first, Cross(ReadVector(forward), wall));
    Call(ctx, base, vector3d_normalize, first);
    if (ctx.f1.f64 == zero)
        return ctx.r3.u32;
    Call(ctx, base, vector3d_signed_angle, forward, second, first);
    const double angle = ctx.f1.f64, sign = Sign(angle);
    // Strength from the angle, as in the air. The spin itself gets slower, too
    const uint32_t matrix = frame.Address(32), newForward = matrix + 4, newUp = matrix + 28;
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, forward, data + 108);
    Copy(matrix + 40, data + 84, 12);
    ctx.f1.f64 = Single(std::fabs(angle) * Real(air + 36));
    ctx.f2.f64 = Real(air + 40);
    Call(ctx, base, game_pow);
    const double seconds = TickSeconds(ctx);
    const double more = Single(Single(Single(Real(air + 32) * Single(ctx.f1.f64)) * sign) * seconds);
    const Vector w = {Single(more * Real(first) + Real(spin)), Single(Real(first + 4) * more + Real(spin + 4)),
                      Single(Real(first + 8) * more + Real(spin + 8))};
    WriteVector(spin, w);
    const double keeps = Single(one - ClampToUnit(Single(Real(air + 44) * seconds)));
    WriteVector(spin, {Single(w.x * keeps), Single(w.y * keeps), Single(w.z * keeps)});

    // Turn it around that axis
    Copy(second, spin, 12);
    Call(ctx, base, vector3d_normalize, second);
    if (ctx.f1.f64 == zero)
        return ctx.r3.u32;
    const double turn = Single(ctx.f1.f64 * TickSeconds(ctx));
    ctx.f1.f64 = turn;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = turn;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    for (const uint32_t column : {newUp, newForward})
    {
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
        Call(ctx, base, vector3d_rotate_about_axis, column, second);
    }
    Call(ctx, base, matrix3x3_orthonormalize, newForward);
    if (Load32(data + 16) == kNone)
        return Call(ctx, base, object_move_and_tell, projectile, 0u, newForward, newUp, data + 28, 0u);
    // It sticks in something: turn it there
    Copy(forward, newForward, 12);
    Copy(data + 108, newUp, 12);
    return Call(ctx, base, object_family_wake, Outermost(ctx, projectile));
})

// Fills a weapon up with the shots from another weapon or a box of ammunition that lies around.
//   In:  r3 the weapon's handle; r4 the other thing's; r5 the unit; r6 its player; r7 where to put how many shots (a short number)
//   Out: r3 = 1 if it took some, else 0
// (name unconfirmed)
H3_REPLACE_INT(8234A308, weapon_take_ammunition, {
    constexpr uint32_t kWeaponBit = 4, kWasEmptied = 0x00100000;
    const uint32_t weapon = ctx.r3.u32, other = ctx.r4.u32, unit = ctx.r5.u32, player = ctx.r6.u32, takenAt = ctx.r7.u32;
    const uint32_t data = Data(ctx, weapon), otherData = Data(ctx, other), tag = TagData(Load32(data));
    const uint32_t otherTag = TagData(Load32(otherData));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const auto IsWeapon = [&] { return (ShiftBit(uint32_t(Short(otherTag))) & kWeaponBit) != 0; };
    // Go through the weapon's magazines
    bool hasMore = false;
    uint32_t took = 0;
    Store16(takenAt, 0);
    for (int32_t i = 0; i < int32_t(Load32(tag + 1092)); i = int16_t(i + 1))
    {
        // {tag: .., +12 the most, .., +116 a list of boxes: how many shots, .., +16 which box}
        const uint32_t kind = Load32(tag + 1096) + uint32_t(i) * 128, own = Magazine(data, uint32_t(i));
        const int32_t needs = int16_t(Load16(kind + 12) - Load16(own + 6));
        if (needs <= 0)
            continue;
        uint32_t from = 0;
        int32_t takes = 0;
        if (Load32(data) == Load32(otherData))
        {
            // The same kind of weapon: also take what is loaded, unless the other one can be used as a second weapon
            from = Magazine(otherData, uint32_t(i));
            const bool keepsLoaded = IsWeapon() && True(Call(ctx, base, weapon_can_be_dual_wielded, other));
            const int32_t has = keepsLoaded ? Short(from + 6) : Short(from + 10) + Short(from + 6);
            takes = int16_t(has > needs ? needs : has);
            took = takes > 0 ? 1 : 0;
        }
        else
            // Another thing: is it a box with shots for this magazine?
            for (int32_t k = 0; k < int32_t(Load32(kind + 116)); k = int16_t(k + 1))
            {
                const uint32_t box = Load32(kind + 120) + uint32_t(k) * 20;
                if (Load32(box + 16) != Load32(otherData))
                    continue;
                takes = Short(box) > needs ? needs : Short(box);
                took = 1;
                break;
            }
        if (takes <= 0 || True(Call(ctx, base, game_is_network_client)))
            continue;
        // Take them out of the other weapon: first those that aren't loaded
        if (from != 0)
        {
            const int32_t more = Short(from + 6), loaded = Short(from + 10);
            const int32_t fromMore = more > takes ? takes : more, rest = takes - fromMore, fromLoaded = loaded > rest ? rest : loaded;
            Store16(from + 6, uint32_t(more - fromMore));
            Store16(from + 10, uint32_t(loaded - fromLoaded));
            if (int16_t(more - fromMore) > 0 || int16_t(loaded - fromLoaded) > 0)
                hasMore = true;
        }
        // And put them into this one
        const uint32_t now = Load16(own + 6) + uint32_t(takes), taken = Load16(takenAt) + uint32_t(takes);
        Store16(own + 6, now);
        Store16(takenAt, taken);
        Call(ctx, base, weapon_wait_for_host_numbers, weapon);
    }
    if (took == 0)
        return 0;
    // Both have changed
    Call(ctx, base, object_wake, weapon);
    Call(ctx, base, object_wake, other);
    if (IsGuest(ctx))
    {
        Call(ctx, base, object_ask_for_refresh, other);
        return 0;
    }
    // Remove the other one if it is empty, unless it can be used as a second weapon
    const bool stays = IsWeapon() && True(Call(ctx, base, weapon_can_be_dual_wielded, other));
    if (!hasMore && !stays)
        Call(ctx, base, object_delete, other);
    // A player hears it, and sees a message: "picked up .. shots"
    if (IsWeapon())
    {
        if (Call(ctx, base, user_first_controller_get, player) != kNone)
            if (const uint32_t sound = Load32(tag + 972); sound != kNone)
            {
                ctx.f1.f64 = Real(kOne);
                Call(ctx, base, sound_play_without_place, sound);
            }
    }
    else
        Call(ctx, base, player_begin_aim_effect, player, Load32(otherData));
    Call(ctx, base, unit_tell_pickup, unit, Load32(otherData), Load32(data), uint32_t(Short(takenAt)));
    Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
    if (IsWeapon())
        Call(ctx, base, object_changed, other, kWasEmptied);
    return took;
})

// Begins to reload one of a weapon's magazines, and stops what its triggers and barrels do.
//   In:  r3 the weapon's handle; r4 which magazine; r5 passed on
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8234AE98, weapon_begin_reload, {
    constexpr uint32_t kIsLocked = 0x40, kIsPressed = 1, kStaysPressed = 11;
    const uint32_t weapon = ctx.r3.u32;
    const int32_t magazine = int32_t(ctx.r4.u32);
    const uint32_t tag = TagData(Load32(Data(ctx, weapon)));
    GuestFrame frame(ctx, base, 80);
    if (magazine < 0 || magazine >= int32_t(Load32(tag + 1092)))
        return 0;
    // Nothing left to load, or it is full
    if (!True(Call(ctx, base, weapon_try_reload, weapon, int16_t(magazine))))
        return 0;
    Call(ctx, base, object_wake, weapon);
    // All triggers are let go
    for (int32_t i = 0; i < int32_t(Load32(tag + 1104)); ++i)
        Call(ctx, base, weapon_trigger_reset, weapon, int16_t(i), 0u);
    for (int32_t i = 0; i < int32_t(Load32(tag + 1116)); ++i)
    {
        const int32_t index = int16_t(i);
        // The barrels: {how it is, +1 (byte) .., +4 (2 bytes) bits, +6 (2 bytes) for how many ticks, ..}
        const uint32_t data = Data(ctx, weapon), barrel = Barrel(data, uint32_t(index));
        if (index >= 0 && index < 2 && Load8(barrel + 1) != 1)
            Store16(barrel + 4, Load16(barrel + 4) & ~kIsLocked);
        // A shotgun is loaded shot by shot and can go on shooting
        if (Load16(tag + 1030) == weapon_kinds::kShotgun)
            continue;
        const uint32_t kinds = Load32(TagData(Load32(data)) + 1120);
        // All others are ready again. A pressed trigger counts anew, unless the barrel goes on as long as it is held
        Store8(barrel, 0);
        Store16(barrel + 6, 0);
        Store8(barrel + 1, 0);
        if (!Bit(Load32(kinds + uint32_t(index) * 308), kStaysPressed) && index != -1)
            Store16(barrel + 4, Load16(barrel + 4) & ~kIsPressed);
    }
    return 1;
})

// A trigger was held until the weapon is charged: it now waits for the shot, or for it to run out.
//   In:  r3 the weapon's handle; r4 which trigger (12 bytes each, from +540: how it is, .., +4 for how many ticks)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8234CFA8, weapon_trigger_is_charged, {
    constexpr uint32_t kIsCharged = 2, kFirstCharged = 7, kAnimation = 13;
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon);
    const uint32_t trigger = uint32_t(int32_t(int16_t(ctx.r4.u32)));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = Load32(TagData(Load32(data)) + 1108) + trigger * 144, state = data + 540 + trigger * 12;
    // +32 of the trigger's kind: for how many seconds it can stay charged
    const double seconds = Real(kind + 32);
    Store8(state, kIsCharged);
    Store16(state + 4, uint32_t(ToTicks(ctx, seconds)));
    // What the weapon shows, and what the one who holds it does
    Call(ctx, base, weapon_set_state, weapon, trigger + kFirstCharged, 1u);
    return Call(ctx, base, weapon_owner_play_animation, weapon, kAnimation);
})

// A trigger is pressed that must be held until the weapon is charged: shows and plays that, and notes how long it takes.
//   In:  r3 the weapon's handle; r4 which trigger (12 bytes each, from +540: how it is, .., +4 for how many ticks, +8 its effect)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8234E700, weapon_trigger_begin_charging, {
    constexpr uint32_t kIsCharging = 1;
    const uint32_t weapon = ctx.r3.u32, trigger = uint32_t(int32_t(int16_t(ctx.r4.u32))), data = Data(ctx, weapon);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t kind = Load32(TagData(Load32(data)) + 1108) + trigger * 144, state = data + 540 + trigger * 12;
    // Who has it in the hands?
    const uint32_t holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
    Store32(state + 8, Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, Load32(kind + 60)));
    // Charging can hurt what is near, too
    uint32_t result = Call(ctx, base, object_hit_from_outside, weapon, Load32(kind + 76));
    // (Its data again: the calls may have moved it.) +28 of the kind: how many seconds it takes
    const uint32_t now = Data(ctx, weapon) + 540 + trigger * 12;
    const double seconds = Real(kind + 28);
    Store8(now, kIsCharging);
    Store16(now + 4, uint32_t(ToTicks(ctx, seconds)));
    if (holder != kNone)
        result = Call(ctx, base, unit_stop_zoom, holder, 1u);  // look normally again, not through the sight
    return result;
})

// Plays a sound or an effect that belongs to a certain picture of a weapon's animation. Not if a player who holds it looks through their own
// eyes: then the animation of the hands does that.
//   In:  r3 what {.., +4 1 a sound, 2 an effect, +8 its tag, +12 bits, +16 the name of the place on the weapon}; r4 the weapon's handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82350B88, weapon_animation_event, {
    constexpr uint32_t kLeavesOut = 8, kNotWhenEmpty = 0x40, kMiddle = 146, kWhy = 104;
    const uint32_t event = ctx.r3.u32, weapon = ctx.r4.u32;
    if (weapon == kNone)
        return event;
    const uint32_t data = Data(ctx, weapon);
    if (Load8(data + 353) == 0 || Load32(data + 364) == kNone)
        return event;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // Is the one who holds it a player at this console, who looks through the character's eyes?
    if (const uint32_t player = Load32(Data(ctx, Load32(data + 364)) + 380); player != kNone)
        for (uint32_t user = kNone; (user = Call(ctx, base, player_next_user_get, player, user)) != kNone;)
            if (Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412) == 0)
                return ctx.r3.u32;
    const uint32_t kind = Load32(event + 4), what = Load32(event + 8), place = Load32(event + 16);
    if (what == kNone)
        return ctx.r3.u32;
    // A sound
    if (kind == 1)
    {
        if ((Load32(event + 12) & kLeavesOut) != 0)
            return ctx.r3.u32;
        // {which bone, .., +8 forward, .., +44 the place}
        const uint32_t marker = frame.Address(64);
        bool isFound = false;
        if (place != kNone && place != kMiddle)
            isFound = int16_t(Call(ctx, base, object_markers_get, weapon, place, marker, 1u, 0u)) >= 1;
        // Without such a place: from the weapon's middle, straight ahead
        if (!isFound)
        {
            Store16(marker, 0);
            Copy(marker + 44, kZeroVector, 12);
            Copy(marker + 8, kForward, 12);
        }
        // Some sounds are only right while the battery isn't empty
        if ((Load32(event + 12) & kNotWhenEmpty) != 0 && True(Call(ctx, base, weapon_definition_can_run_out, Load32(Data(ctx, weapon)))) &&
            True(Call(ctx, base, weapon_battery_is_empty, weapon)))
            return ctx.r3.u32;
        ctx.f1.f64 = Real(kOne);
        const uint32_t sound = Call(ctx, base, sound_play_impulse, weapon, Load32(event + 8), uint32_t(Load16(marker)), marker + 44,
            marker + 8);
        // Remember the sound, so that it can be stopped together with the animation
        const uint32_t animation = Load32(data + 636);
        Store32(data + 644, sound);
        Store32(data + 648, animation);
        return ctx.r3.u32;
    }
    if (kind != 2)
        return ctx.r3.u32;
    // An effect; whoever holds the weapon is to blame for damage by it
    const uint32_t owner = frame.Address(40);
    Call(ctx, base, unit_get_damage_owner, weapon, owner);
    const uint32_t marker = Load32(event + 16);
    Store32(frame.Address(32), what);
    ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
    Store32(frame.Address(4), 0);  // values that have no registers
    if (marker == kNone || marker == 0)
        return Call(ctx, base, effect_start_at_object, what, owner, kWhy, weapon);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    return Call(ctx, base, effect_start_at_marker, what, owner, kWhy, weapon, kNone, marker);
})

// Lets a unit say or shout something with a movement of its body, unless it does something similar already.
//   In:  r3 the unit's handle; r4 to r6 passed on; r7 passed on
//   Out: r3 = 1 if it does it
// (name unconfirmed)
H3_REPLACE_INT(82352E30, unit_cry_if_silent, {
    const uint32_t unit = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Go through what the team says at the moment
    const uint32_t team = uint32_t(int32_t(int16_t(Load32(Data(ctx, unit) + 376)))),
        timers = Call(ctx, base, vocalization_timers_get_for_team, team);
    for (uint32_t i = Load32(timers + 2000); i != kNone;)
    {
        const uint32_t said = Load32(TlsSlot(ctx, tls::kSpokenLines) + 68) + (i & 0xFFFF) * 92;
        if (Load32(said + 4) == unit && Load8(said + 80) == 0 && Load8(said + 72) == 0)
        {
            // It says something, or will within one second
            const int32_t until = int32_t(Load32(said + 20) - uint32_t(Now(ctx)));
            const double second = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
            if (until < int32_t(ToWhole(Single(second + Real(kHalf)))))
                return 0;
            break;
        }
        i = Load32(said + 88);
    }
    // Does its body do something already?
    const uint32_t data = Data(ctx, unit);
    if (Byte(ListIn(data, 1022) + 14) > 0)
        return 0;
    return Call(ctx, base, unit_speak, unit, a, b, c, 0u, d);
})

// Prepares a vehicle that was just put into the level: turns it, and begins its animation.
//   In:  r3 the vehicle's handle; r4 what the level says about it {.., +108 how it is turned, +112 bits: 1 it begins closed}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82353B30, vehicle_place, {
    constexpr uint32_t kIsPlaced = 64, kBeginsClosed = 2, kClosed = 97;
    const uint32_t vehicle = ctx.r3.u32, info = ctx.r4.u32, data = Data(ctx, vehicle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, unit_apply_placement, vehicle, info + 108);
    Store16(data + 1096, Load16(data + 1096) | kIsPlaced);
    // Most vehicles need nothing more
    if ((Load32(info + 112) & kBeginsClosed) == 0)
        return ctx.r3.u32;
    const auto Play = [&](uint32_t animation, uint32_t bits) {
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        ctx.f1.f64 = Real(kZero);
        return True(Call(ctx, base, unit_request_animation, vehicle, 1u, kUsual, kUsual, animation, 0u, 0u, bits));
    };
    // Closed from the first moment on, not little by little
    if (Play(kClosed, 29))
        Call(ctx, base, animations_restart, ListIn(data, 336));
    else
        Play(names::kIdle, 31);
    return Call(ctx, base, object_place_with_children, vehicle);
})

// Adds to a vehicle's bones what depends on how it drives: its wheels and springs, how it leans in curves, and what its parts do.
//   In:  r3 the vehicle's handle; r5 the matrices of its bones. In its data: +704 three numbers from -1 to 1 (how it is pushed), +1244 how
//        strongly each of the other animations is seen (0 to 255), +1856 for which animations the following is true, +1860 four animations
//        for the wheels, +1876 three for the pushes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82353E50, vehicle_move_bones, {
    constexpr uint32_t kMoveOne = 0x82353DB8;    // the function that the wheels' part calls for each animation
    constexpr uint32_t kByteToUnit = 0x82039294, kFirstWheel = 124, kFrozen = 64, kFrozenBlend = 0x8040, kMostParts = 31;
    const uint32_t vehicle = ctx.r3.u32, bones = ctx.r5.u32, data = Data(ctx, vehicle), model = Load32(TagData(Load32(data)) + 64);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 368);
    const uint32_t found = frame.Address(0), search = frame.Address(16), choice = frame.Address(64), first = frame.Address(112);
    const uint32_t second = frame.Address(176);
    Call(ctx, base, object_get_velocities, vehicle, found, 0u);
    if (model == kNone || Load16(Data(ctx, vehicle) + 336) == 0xFFFF)
        return ctx.r3.u32;
    const uint32_t graph = Load32(TagData(model) + 12);
    if (graph == kNone)
        return ctx.r3.u32;
    const uint32_t animations = ListIn(data, 336), graphData = TagData(graph);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);

    // Find its animations again if they have changed
    uint32_t hasChanged = 0;
    Call(ctx, base, animation_state_record_initialize, first);
    if (Load32(animations + 124) != Load32(data + 1856))
    {
        Store32(data + 1856, Load32(animations + 124));
        hasChanged = 1;
        const auto Keep = [&](uint32_t from, uint32_t to) {
            Store16(to, Load16(from));
            Store16(to + 2, Load16(from + 2));
        };
        for (uint32_t i = 0; i < 4; ++i)
            Keep(Call(ctx, base, animation_find, found, animations, kUsual, kUsual, kFirstWheel + i), data + 1860 + i * 4);
        for (uint32_t i = 0; i < 3; ++i)
            Keep(Call(ctx, base, animation_channel_find_by_kind, found, animations, i), data + 1876 + i * 4);
    }
    // The wheels, tracks or legs: that depends on the kind of vehicle
    Call(ctx, base, vehicle_update_animations_by_type, data + 1112, vehicle, kMoveOne, bones, first, hasChanged);

    // Puts one animation on top of the bones, at some place between its beginning and its end
    const auto Move = [&](uint32_t state, double where) {
        ctx.f1.f64 = where;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = one;
        Call(ctx, base, animation_advance, vehicle, graphData, state, 0u, 0u, 0u, bones);
    };
    // The animations of its parts (doors, guns...) {.., +32 which part, +36 which animation}
    Store32(search, kNone);
    Store32(search + 32, kNone);
    for (uint32_t i = 8; i <= 16; i += 4)
        StoreFloat(search + i, zero);
    for (uint32_t i = 36; i <= 42; i += 2)
        Store16(search + i, 0xFFFF);
    Call(ctx, base, animation_state_record_initialize, second);
    while (True(Call(ctx, base, animation_graph_iterator_next, animations, search)))
    {
        if (Load32(animations + 124) == kNone)
            continue;
        Call(ctx, base, record44_reset, choice);
        const uint32_t graphNow = Load32(animations + 124);
        Store16(choice + 12, kFrozen);
        Store32(choice, graphNow);
        Store32(choice + 8, Load32(search + 36));
        if (graphNow == kNone || !True(Call(ctx, base, animation_channel_start_playing, second, choice)))
            continue;
        const uint32_t part = Load32(search + 32);
        if (part > kMostParts)
            continue;
        const uint32_t where = Load8(data + 1244 + part);
        Move(second, where == 0xFF ? one : Single(Single(double(where)) * Real(kByteToUnit)));
    }
    Call(ctx, base, animation_state_record_clear_stopped, second);

    // How it leans: forward or back, to the sides, up or down
    for (uint32_t i = 0; i < 3; ++i)
    {
        // (-1 is the animation's beginning, 0 its middle, 1 its end)
        const uint32_t push = data + 704 + i * 4, animation = push + 1172;
        if (Load16(animation + 2) >= 0x8000)
            continue;
        const double where = ClampToUnit(Single(Real(push) * half + half));
        const uint32_t which = Load32(animation);
        if (Load32(animations + 124) == kNone)
            continue;
        Call(ctx, base, record44_reset, choice);
        Store32(choice + 8, which);
        Store16(choice + 12, kFrozenBlend);
        Store32(choice, Load32(animations + 124));
        if (True(Call(ctx, base, weapon_animation_start, animations, first, choice)))
            Move(first, where);
    }
    return Call(ctx, base, animation_state_record_clear, first);
})

// Begins an animation that moves a character through the level, from exactly where it is: it is turned so that the animation begins as it
// stands.
//   In:  r3 the unit's handle; r4 to r7 which animation (how it moves, its weapon's kind and name, the action)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823561F8, unit_begin_moving_animation, {
    constexpr uint32_t kGetOut = 79, kOnFoot = 4;  // an action; a way of moving
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, weaponKind = ctx.r5.u32, weaponName = ctx.r6.u32, action = ctx.r7.u32;
    const uint32_t data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const auto Begin = [&] {
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, unit_request_animation, unit, how, weaponKind, weaponName, action, 0u, 2u, 29u);
    };
    if (Load8(data + 154) != 0 || Load8(data + 1218) != kOnFoot)
    {
        Begin();
        if (!Bit(Load32(data + 172), 7))
            Call(ctx, base, object_wake_physics, unit);
        return ctx.r3.u32;
    }
    // Matrices {scale, +4 forward, +16 left, +28 up, +40 the place}
    const uint32_t before = frame.Address(48), root = frame.Address(176), end = frame.Address(112), inverse = frame.Address(240);
    const uint32_t way = frame.Address(16), foot = frame.Address(32);
    Call(ctx, base, object_get_world_matrix, unit, before);
    Call(ctx, base, memory_copy, root, ListIn(Data(ctx, unit), 316), 52u);
    const auto Turn = [&](uint32_t place, uint32_t forward,
                          uint32_t up) { Call(ctx, base, object_move_and_tell, unit, place, forward, up, 0u, 0u); };
    if (True(Call(ctx, base, unit_get_animation_end, unit, how, action, 0u, 3u, end)))
    {
        // Where will it be at the end of the animation? Look there
        Call(ctx, base, matrix4x3_inverse, end, inverse);
        Call(ctx, base, matrix4x3_multiply, root, inverse, end);
        Copy(way, end + 4, 8);
        StoreFloat(way + 8, Real(kZero));
        if (action == kGetOut)
        {
            // The place on the floor below its hip
            const uint32_t graph = Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 12);
            const uint32_t hip = Load32((graph != kNone ? TagData(graph) : 0) + 52);
            Copy(foot, root + 40, 8);
            StoreFloat(foot + 8, Single(Real(root + 48) - Real(hip + 20)));
            Call(ctx, base, matrix4x3_from_point_and_axes, before, foot, way, kUp);
            Turn(before + 40, before + 4, before + 28);
        }
        else
        {
            // Give the direction a length of 1
            Call(ctx, base, vector3d_normalize, way);
            if (ctx.f1.f64 > Real(kZero))
                Turn(0, way, kUp);
        }
    }
    if (action == kGetOut)
    {
        Call(ctx, base, unit_begin_dead_movement, unit);
        Turn(before + 40, before + 4, before + 28);
        Call(ctx, base, unit_place_beside_vehicle, unit, kNone);
    }
    else
        Call(ctx, base, unit_begin_usual_movement, unit);
    Begin();

    // Its first bone stays where it was, relative to how the unit stands now {how it is turned as four numbers, +16 the place}
    const uint32_t bone = ListIn(data, 308), turned = frame.Address(32);
    Call(ctx, base, object_get_world_matrix, unit, inverse);
    Call(ctx, base, matrix4x3_inverse, inverse, end);
    Call(ctx, base, matrix4x3_multiply, end, root, before);
    Call(ctx, base, matrix3x3_to_quaternion, before + 4, turned);
    Copy(bone + 16, before + 40, 12);
    Copy(bone, turned, 16);
    return Call(ctx, base, object_place_with_children, unit);
})

// Begins an animation for a unit that is taken to another place at the same time, and lets it look as if it glided there.
//   In:  r3 the unit's handle; r4 the action; r5 how it moves; r6 1: also put it there; r7 the new place; r8 its new front; r9 where to put
//        1 if it only could begin the usual animation, or 0
//   Out: r3 = 1 if it began one
// (name unconfirmed)
H3_REPLACE_INT(82356528, unit_begin_animation_at, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32, how = ctx.r5.u32, moves = ctx.r6.u32, place = ctx.r7.u32;
    const uint32_t forward = ctx.r8.u32, isUsual = ctx.r9.u32, data = Data(ctx, unit);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    if (isUsual != 0)
        Store8(isUsual, 0);
    const auto Begin = [&](uint32_t which, uint32_t bits) {
        Store8(frame.Address(7), 0);  // the ninth value, which has no register
        ctx.f1.f64 = Real(kTenth);
        return Call(ctx, base, unit_request_animation, unit, how, kUsual, kUsual, which, 0u, 0u, bits);
    };
    // If there is no such animation, the usual one for standing
    uint32_t result = Begin(action, 29);
    if (!True(result))
    {
        result = Begin(names::kIdle, 31);
        if (!True(result))
            return result;
        Store8(isUsual, 1);
    }
    // Only bodies are moved
    if (!True(moves) || Load8(data + 154) != 0)
        return result;
    // It leaves what it sits in
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, unit);
    // Matrices {scale, +4 forward, +16 left, +28 up, +40 the place}: how it stood, and how it stands now
    const uint32_t before = frame.Address(144), now = frame.Address(80), at = frame.Address(16);
    const uint32_t turnedBefore = frame.Address(64), turnedNow = frame.Address(48), turned = frame.Address(32);
    Call(ctx, base, object_get_world_matrix, unit, before);
    Call(ctx, base, biped_put_upright, unit, place, forward);
    const uint32_t bone = ListIn(data, 308);
    Call(ctx, base, matrix4x3_from_forward_and_up, now, forward, kUp);
    Copy(now + 40, place, 12);
    // Its first bone {how it is turned as four numbers, +16 the place} seen from the new place, so that nothing jumps
    Call(ctx, base, matrix4x3_transform_point, before, bone + 16, at);
    Call(ctx, base, matrix4x3_inverse_transform_point, now, at, at);
    Call(ctx, base, matrix3x3_to_quaternion, before + 4, turnedBefore);
    Call(ctx, base, matrix3x3_to_quaternion, now + 4, turnedNow);
    StoreFloat(turnedNow + 12, Single(Real(turnedNow + 12) * Real(kMinusOne)));
    Call(ctx, base, quaternion_multiply, turnedBefore, bone, turned);
    Call(ctx, base, quaternion_multiply, turnedNow, turned, turned);
    Copy(bone + 16, at, 12);
    Copy(bone, turned, 16);
    Call(ctx, base, object_place_with_children, unit);
    return result;
})
