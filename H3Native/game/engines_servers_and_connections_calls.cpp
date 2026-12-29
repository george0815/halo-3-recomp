// How the engines of vehicles change gear, how characters get out of vehicles, are pushed, strike and take a pose, and some work of the
// network: servers, who talks to whom, downloads, and how much each connection may send.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(8208A238, network_player_is_talking);
H3_GAME_FUNCTION(8208A698, user_is_online_guest);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(8208B050, user_account_can_go_online);
H3_GAME_FUNCTION(8208FC38, path_make_short);
H3_GAME_FUNCTION(8208FFC0, network_settings_get);
H3_GAME_FUNCTION(82090140, content_find_state);
H3_GAME_FUNCTION(82090238, network_file_get_sum);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD7A8, motor_slot_begin);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(8219F058, sha1_make);  // sha1(data, bytes, ..., digest out)
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318D78, object_add_speed);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82354A18, object_set_forward);
H3_GAME_FUNCTION(82354B38, object_set_planar_forward);
H3_GAME_FUNCTION(82355460, object_animation_exists);
H3_GAME_FUNCTION(82355538, unit_animation_available);
H3_GAME_FUNCTION(82355A60, motor_stop_slots);
H3_GAME_FUNCTION(82356178, unit_get_combat_or_armored_mode);
H3_GAME_FUNCTION(823561F8, unit_begin_moving_animation);
H3_GAME_FUNCTION(82356FB8, unit_get_out);
H3_GAME_FUNCTION(82357610, unit_start_and_keep_movement);
H3_GAME_FUNCTION(823577D8, unit_begin_action);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(82394C00, curve_evaluate_segment);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823A36E8, title_server_choose);
H3_GAME_FUNCTION(823A3850, name_list_contains);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823B0CF0, session_set_peer_value);
H3_GAME_FUNCTION(823B2DB8, network_get_connection);
H3_GAME_FUNCTION(823B37E0, user_note_join_failure);
H3_GAME_FUNCTION(823B3D28, session_update_own_description);
H3_GAME_FUNCTION(823B4100, session_update_variant_and_name);
H3_GAME_FUNCTION(823B4450, session_send_player_report);
H3_GAME_FUNCTION(823B4610, session_update_player_names_and_teams);
H3_GAME_FUNCTION(823C00D0, user_is_friend);
H3_GAME_FUNCTION(823C1088, network_player_profile_update);
H3_GAME_FUNCTION(823C2700, voice_set_player_use);
H3_GAME_FUNCTION(823CA610, session_find_player);
H3_GAME_FUNCTION(823CABF8, session_player_is_on_peer);
H3_GAME_FUNCTION(823CEB90, session_ask_to_add_player);
H3_GAME_FUNCTION(823CEE70, session_get_join_answer);
H3_GAME_FUNCTION(823CEF48, nonce_slot_clear_if_equal);
H3_GAME_FUNCTION(823CF108, session_remove_own_player);
H3_GAME_FUNCTION(823D9388, connection_note_results);
H3_GAME_FUNCTION(823DBBE0, connection_limit_rate);
H3_GAME_FUNCTION(823DC918, connection_set_rate);
H3_GAME_FUNCTION(824046A8, network_answers_remember);
H3_GAME_FUNCTION(82404C08, network_list_begin_file);
H3_GAME_FUNCTION(82406198, server_request_init);
H3_GAME_FUNCTION(824063F0, server_queue_add_file);
H3_GAME_FUNCTION(82406590, server_queue_read_file);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);  // sends an event to the other consoles
H3_GAME_FUNCTION(8243C9D0, traffic_count_update);
H3_GAME_FUNCTION(8246C800, group_member_get_number);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(8246DED8, session_find_player_who_stays);
H3_GAME_FUNCTION(8246FF20, user_can_play_online);
H3_GAME_FUNCTION(82470030, profile_is_online);
H3_GAME_FUNCTION(82470108, users_any_without_online_rights);
H3_GAME_FUNCTION(824701E0, users_any_with_paid_rights);
H3_GAME_FUNCTION(8251E3B0, speech_event_begin);
H3_GAME_FUNCTION(8251E898, ai_dialogue_say_fitting);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(82609A30, XNetServerToInAddr);
H3_GAME_FUNCTION(82609D38, network_inet_addr);
H3_GAME_FUNCTION(826BD540, XUserMuteListQuery);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::cseries::whole_numbers::Divide;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC, kUp = 0x8203AAE4;
    constexpr uint32_t kUsual = 226;                // the name of an animation "for any" weapon or way of moving
    constexpr uint32_t kLittle = 0x82022838;        // 0.05
    constexpr uint32_t kSessionState = 0x679F8;     // in a session's data: 4 to 9 while it is open

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }
    // The square of how long a vector is
    double SquareLength(double x, double y, double z) { return Single(z * z + Single(x * x + Single(y * y))); }
    // Counts one up, but not above a limit
    uint32_t CountUp(uint32_t at, uint32_t most)
    {
        const uint32_t next = Load8(at) + 1, kept = next < most ? next : most;
        Store8(at, kept);
        return kept;
    }
    // The time in milliseconds
    uint32_t Milliseconds(PPCContext& ctx, uint8_t* base)
    {
        return Now(ctx, base);
    }
    bool IsSame(uint32_t a, uint32_t b, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }
}

// The engine of a vehicle for one tick: how hard it works, which gear it has, and how fast it turns.
//   In:  r3 the vehicle's handle; r4 the engine {how hard it works, 0 to 1, +4 how fast it turns, +8 how fast the wheels turn, +12 gear, -1
//        is backwards, +13 the gear it wants, or -2, +14 ticks since it changed, +15 ticks that it wants another one, +16 ticks in this
//        gear, +17 and +18 ticks that it turns too fast or too slowly}; r5 its tag {how heavy, +4 the highest speed, +8 gears of 68 bytes,
//        +32 a sound for changing gear}; f1 how much power the driver wants; r7 the gear that fits; r8 1: no power now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82394F98, vehicle_update_engine, {
    constexpr uint32_t kTiny = 0x8203AA78, kBackwards = 0x820254E4, kTooFast = 0x82026484;  // 0.001; -0.5; 1.5
    constexpr uint32_t kFollows = 0x82058BA8, kLongAgo = 0x820271B8;                         // 45.45 a second; 0.45 seconds
    constexpr uint32_t kMost = 0x8273D02C, kSlowsDown = 0x8202215C;                          // 1.3; 0.95
    constexpr uint32_t kGearSize = 68, kNoGear = 0xFE;
    const uint32_t vehicle = ctx.r3.u32, engine = ctx.r4.u32, tag = ctx.r5.u32, wantedByte = ctx.r7.u32;
    const bool hasNoPower = True(ctx.r8.u32);
    const int32_t wanted = int16_t(ctx.r7.u32);
    if (!(Real(tag + 4) > Real(kTiny)))
        return vehicle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t time = TlsSlot(ctx, kGameTime), waits = Load8(engine + 15);
    const double zero = Real(kZero), one = Real(kOne), power = waits != 0 || hasNoPower ? zero : ctx.f1.f64;
    const int32_t gear = Byte(engine + 12);
    const auto IsGear = [&](int32_t which) { return which >= 0 && which < int32_t(Load32(tag + 8)); };
    const auto GearTag = [&](int32_t which) { return Load32(tag + 12) + uint32_t(which) * kGearSize; };
    ctx.r3.u64 = waits;
    const double gives = IsGear(gear) ? Real(GearTag(gear) + 56) : zero;  // how much the wheels turn the engine

    // How fast does it turn, as a part of the highest speed?
    const double highest = Real(tag + 4), speed = Real(engine + 4), lowest = Single(highest * Real(kBackwards));
    const double raised = speed > lowest ? speed : lowest, limit = Single(highest * Real(kTooFast));
    const double part = Single((raised < limit ? raised : limit) / highest);
    // From standing or going back to going forward, or the other way
    const bool turnsAround = wanted != -2 && (wanted >= 1) != (gear >= 1);

    // How hard it works follows what the driver wants
    const double works = Single(Single(power - part) * Single(Real(time + 8) * Real(kFollows)) + Real(engine));
    StoreFloat(engine, ClampToUnit(works));
    const uint32_t ticks = CountUp(engine + 14, 254);

    bool hasChanged = false;
    if (turnsAround || (gear == -1 && wanted != -1))
    {
        // Change at once
        Store8(engine + 12, wantedByte);
        Store8(engine + 16, 0);
        Store8(engine + 17, 0);
        Store8(engine + 15, 0);
        Store8(engine + 13, kNoGear);
        Store8(engine + 18, 0);
        hasChanged = wanted != gear;
    }
    else if (const uint32_t next = Load8(engine + 13); next == kNoGear && wanted == gear)
    {
        Store8(engine + 15, 0);
        CountUp(engine + 16, 255);
        if (IsGear(gear))
        {
            const uint32_t gearTag = GearTag(gear);
            if (part > Real(gearTag + 52))
                CountUp(engine + 17, 255);
            else
                Store8(engine + 17, 0);
            if (part < Real(gearTag + 64))
                CountUp(engine + 18, 255);
            else
                Store8(engine + 18, 0);
        }
    }
    else
    {
        // It must want the other gear for a moment first
        const int32_t moment = ppc::Fctiwz(Single(Single(double(Short(time + 4))) * Real(kLittle)));
        if (waits == 0)
        {
            Store8(engine + 13, wantedByte);
            Store8(engine + 15, 1);
        }
        else if (int32_t(waits) != (moment > 1 ? moment : 1))
            Store8(engine + 15, waits + 1);
        else
        {
            Store8(engine + 12, next);
            for (uint32_t at : {16u, 17u, 18u, 15u})
                Store8(engine + at, 0);
            Store8(engine + 13, kNoGear);
            hasChanged = wanted != gear;
            if (Single(Single(double(ticks)) * Real(time + 8)) > Real(kLongAgo))
                Store8(engine + 14, 0);
        }
    }

    // How fast it turns now
    double turns;
    if (const int32_t now = Byte(engine + 12); now >= 0)
    {
        double push = zero;
        if (IsGear(now))
        {
            // Two curves: without and with power
            const uint32_t gearTag = GearTag(now);
            ctx.f1.f64 = speed;
            Call(ctx, base, curve_evaluate_segment, tag, 0u, gearTag);
            const double without = ctx.f1.f64;
            ctx.f1.f64 = speed;
            Call(ctx, base, curve_evaluate_segment, tag, 0u, gearTag + 24);
            const double load = Real(engine);
            push = Single(Single(one - load) * ctx.f1.f64 + Single(load * without));
        }
        push = Single(Real(engine + 8) * gives + push);
        turns = Single(push * Single(Real(time + 8) / Real(tag)) + Real(engine + 4));
        StoreFloat(engine + 4, turns);
        const double idles = Single(Real(tag + 4) * Real(kLittle)), most = Single(Real(tag + 4) * Real(kMost));
        const double atLeast = turns > idles ? turns : idles;
        turns = atLeast < most ? atLeast : most;
    }
    else
        turns = Single(speed * Real(kSlowsDown));
    StoreFloat(engine + 4, turns);
    if (const uint32_t sound = Load32(tag + 32); hasChanged && sound != kNone)
    {
        ctx.f1.f64 = one;
        Call(ctx, base, sound_play_impulse, vehicle, sound, kNone, kZeroVector, kForward);
    }
    return ctx.r3.u32;
})

// Lets a character get out of a vehicle.
//   In:  r3 the unit's handle; r4 how {.., +1 1: it needn't be allowed, +8 the way of moving (14: another animation), +12 and +15 two bits
//        to keep, +13 1: at once, without an animation}
//   Out: r3 = 1 if it is out, 2 if that goes on, 0 if it can't
H3_REPLACE_INT(82395A00, motor_task_biped_vehicle_exit_begin, {
    constexpr uint32_t kAtOnce = 1, kTask = 15, kExitSlot = 32, kIsThrownOut = 14, kThrownOut = 1190, kSays = 61;
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, unit), way = Load32(how + 8);
    GuestFrame frame(ctx, base, 160);
    const uint32_t isBusy = frame.Address(0), seat = frame.Address(4), speech = frame.Address(16);
    // At once: it stands beside the vehicle without any animation
    if (Load8(how + 13) != 0)
    {
        Store32(seat, kNone);
        if (Load8(how + 1) == 0 && !True(Call(ctx, base, motor_action_may_begin, unit, way, kAtOnce)))
            return 0;
        Call(ctx, base, motor_stop_slots, unit, 1u, 0u);
        Call(ctx, base, unit_start_and_keep_movement, unit, 0u, 0u, 0u, 0u, seat);
        // A character on two legs (0) goes on in the state of standing (1)
        if (Load8(ObjectEntry(ctx, unit) + 3) == 0)
            Call(ctx, base, unit_state_change, ListIn(data, 358), unit, 1u);
        return 1;
    }
    Store8(data + 682, 0);
    if (Load8(how + 1) == 0 && !True(Call(ctx, base, motor_action_may_begin, unit, way, kTask)))
        return 0;
    Store8(isBusy, 0);
    // With an animation. The game may refuse it, for example where there is no room to stand
    if (!True(Call(ctx, base, unit_get_out, unit, way == kIsThrownOut ? kThrownOut : names::kExit, isBusy)) || Load8(isBusy) != 0)
        return 0;
    if (Call(ctx, base, motor_slot_begin, unit, 0u, 1u, kTask, kExitSlot, way) == 0)
        return 0;
    // Two bits for later, when the animation is at its end
    const uint32_t bits = ListIn(data, 362);
    Store32(bits, Load8(how + 12) != 0 ? Load32(bits) | 1 : Load32(bits) & ~1u);
    Store32(bits, Load8(how + 15) != 0 ? Load32(bits) | 2 : Load32(bits) & ~2u);

    // It may say something about that
    if (const uint32_t actor = Load32(data + 364); actor != kNone)
    {
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            const uint32_t entry = Load32(TlsSlot(ctx, kActors) + 68) + (actor & 0xFFFF) * 2700;
            Call(ctx, base, actor_say, actor, kSays, Load32(entry + 904));
        }
    }
    else if (const uint32_t player = Load32(data + 380); player != kNone)
    {
        const uint32_t entry = Load32(TlsSlot(ctx, kPlayers) + 68) + (player & 0xFFFF) * 880;
        Call(ctx, base, speech_event_begin, speech, kSays, Load32(entry + 40), kNone, kNone, kNone, 0u);
        Call(ctx, base, ai_dialogue_say_fitting, speech);
    }
    return 2;
})

// Pushes a character, for example when something explodes near it. A strong push throws it into the air.
//   In:  r3 the unit's handle; r4 the push, a vector
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82395D50, biped_accelerate, {
    constexpr uint32_t kStrong = 0x82058C3C, kLift = 0x820271B8, kMostSpin = 0x82022518, kRightAngle = 0x82000A90;  // 1.96; 0.45; 0.3; 1.57
    constexpr uint32_t kIsImmovable = 20, kIsDead = 2, kIsFlying = 2, kIsLying = 3, kFalls = 7;
    const uint32_t unit = ctx.r3.u32, by = ctx.r4.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    if (Bit(Load32(tag + 248), kIsImmovable))
        return unit;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t axis = frame.Address(0), push = frame.Address(16), spin = frame.Address(32), task = frame.Address(48);
    const double zero = Real(kZero), half = Real(kHalf);
    const bool isBusy = int16_t(Call(ctx, base, unit_state_ask_at_32, unit)) != 0;
    const bool isStrong = isBusy || SquareLength(Real(by), Real(by + 4), Real(by + 8)) > Real(kStrong);
    const bool isDead = Bit(Load32(data + 276), kIsDead);
    Copy(push, by, 12);
    Copy(spin, kZeroVector, 12);
    if (!isDead)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(push + i, Single(Real(push + i) * half));
    if (!isBusy)
    {
        // Upwards a bit more
        const double x = Real(push), y = Real(push + 4), z = Real(push + 8);
        const double strength = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, push);
        StoreFloat(push + 8, Single(Real(push + 8) + Real(kLift)));
        Call(ctx, base, vector3d_normalize, push);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(push + i, Single(Real(push + i) * strength));
    }
    Store16(data + 1216, Load16(data + 1216) | 1);

    // It also turns around an axis across the push
    bool spins = false;
    if (isDead || Bit(Load32(tag + 908), 3) || Load8(data + 1218) == kIsFlying)
    {
        const double x = Real(push), y = Real(push + 4), z = Real(push + 8);
        const double random = Single(double(NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16));
        const double some = Single(Single(random * Real(kRandomToUnit) + Real(kOne)) * half);
        const double strength = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        const double wanted = Single(Single(strength * some) * Real(kRightAngle)), most = Real(kMostSpin);
        const double fast = wanted < most ? wanted : most;
        StoreFloat(axis + 8, Single(y * zero - Single(x * zero)));
        StoreFloat(axis, Single(Single(z * zero) - y));
        StoreFloat(axis + 4, Single(x - Single(z * zero)));
        Call(ctx, base, vector3d_normalize, axis);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(spin + i, Single(Real(axis + i) * fast));
        spins = isStrong || !isDead;
    }
    if (isStrong)
    {
        // Ask it to fall {1, 0, .., +4 what, +8 no object}
        Store8(task + 1, 0);
        Store32(task + 8, kNone);
        Store32(task + 4, kFalls);
        Store8(task, 1);
        Call(ctx, base, motor_submit_task, unit, task);
    }
    const bool moves = Load8(data + 1218) != kIsLying || isStrong;
    if (moves || spins)
        Call(ctx, base, object_add_speed, unit, kNone, 0u, moves ? push : 0u, spins ? spin : 0u);

    // A dead one that lies there turns into the direction of the push
    if (!Bit(Load32(data + 276), kIsDead) || !isStrong || Load32(data + 16) != kNone || Load8(data + 1218) != kIsLying)
        return ctx.r3.u32;
    if (int16_t(Call(ctx, base, unit_state_ask_at_32, unit)) != 0)
        return ctx.r3.u32;
    const double x = Real(by), y = Real(by + 4), z = Real(by + 8);
    if (!(Single(x * x + Single(y * y + Single(z * z))) > Real(kStrong)))
        return ctx.r3.u32;
    StoreFloat(spin + 8, zero);
    Copy(spin, by, 8);
    Call(ctx, base, vector3d_normalize, spin);
    if (ctx.f1.f64 > zero)
        Call(ctx, base, object_move_and_tell, unit, 0u, spin, kUp, 0u, 0u);
    return ctx.r3.u32;
})

// Lets a character strike with its weapon or its fist.
//   In:  r3 the unit's handle; r4 how {.., +8 the way of moving, +12 the animation, +16 a direction, +24 1: look there; 0: look where it
//        aims, +25 1: go on from the animation of now}
//   Out: r3 = 2 if it strikes, 0 if it can't
H3_REPLACE_INT(82396A78, motor_task_melee_begin, {
    constexpr uint32_t kTask = 19, kUnitTypes = 0x1003, kTurnsBody = 1;
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const double zero = Real(kZero);
    Store8(frame.Address(7), 0);  // the ninth value, which has no register
    ctx.f1.f64 = zero;
    const uint32_t begun = Call(ctx, base, unit_begin_action, unit, kTask, Load32(how + 8), Load32(how + 12), kUsual, 0u, 0u);
    if (begun == 0)
        return 0;
    // Begin the animation anew: the time in it goes back to 0
    if (Load8(how + 25) == 0)
    {
        const uint32_t animations = ListIn(Data(ctx, unit), 336);
        StoreFloat(animations + 104, zero);
        Store16(animations + 114, 0);
        StoreFloat(animations + 108, zero);
        Call(ctx, base, object_wake, unit);
    }
    // Only a character that stands freely turns to where it strikes: not in a seat
    if ((Load16(begun + 24) & kTurnsBody) == 0)
        return 2;
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 16) != kNone || (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & kUnitTypes) == 0)
        return 2;
    if (Load8(how + 24) != 0)
        Call(ctx, base, object_set_planar_forward, unit, how + 16);
    else
        Call(ctx, base, object_set_forward, unit, data + 424);
    return 2;
})

// Lets a character take a pose, for example to cheer or to crouch behind something. If its posture doesn't allow that, it first moves in
// another way.
//   In:  r3 the unit's handle; r4 what {.., +1 a byte for the animation, +8 the way of moving, +16 the animation, +20 how long it takes to
//        change to it, +25 1: also if only the usual way of standing has it}
//   Out: r3 = 2 if it plays, 0 if not
H3_REPLACE_INT(82397118, motor_task_biped_posture_animation_begin, {
    constexpr uint32_t kTask = 35, kPostures = 0x820239E0, kPostureSize = 20;
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32, animation = Load32(what + 16);
    GuestFrame frame(ctx, base, 112);
    const uint32_t onlyUsual = frame.Address(16);
    uint32_t data = Data(ctx, unit);
    const uint32_t before = Load32(ListIn(data, 358));
    bool isReady = True(Call(ctx, base, object_animation_exists, unit, kUsual, kUsual, kUsual, animation)) ||
        True(Call(ctx, base, object_has_animation, ListIn(Data(ctx, unit), 336), kUsual, kUsual, kUsual, animation));
    uint32_t stands = kUsual;
    data = Data(ctx, unit);  // (looked up again, as in the original)

    // Some postures, such as those of the injured, only allow a few of them
    const auto IsAllowed = [&] {
        const uint32_t actor = Load32(data + 364);
        if (actor == kNone)
            return true;
        const int32_t posture = int32_t(Call(ctx, base, actor_get_posture, actor));
        if (posture <= 0)
            return true;
        if (Load8(kPostures + 16 + uint32_t(posture) * kPostureSize) != 0)
            return false;
        const int32_t name = int32_t(Load32(what + 16));
        return name == 778 || name == 45 || name == 46 || (name >= 17 && name <= 20);
    };
    if (!isReady && IsAllowed())
    {
        // Does the animation exist for the way in which it holds itself now, or only for the usual one?
        const uint32_t now = Call(ctx, base, unit_get_combat_or_armored_mode, unit);
        Store8(onlyUsual, 0);
        if (True(Call(ctx, base, unit_animation_available, unit, now, Load32(what + 16), onlyUsual)))
        {
            stands = Load8(onlyUsual) == 0 ? now : Load8(what + 25) != 0 ? kNone : names::kCombat;
            if (stands != kNone)
            {
                const uint32_t state = ListIn(data, 358), moves = Call(ctx, base, unit_get_combat_or_armored_mode, unit);
                Call(ctx, base, unit_begin_moving_animation, unit, moves, kUsual, kUsual, names::kIdle);
                Call(ctx, base, unit_state_change, state, unit, 0u);
                isReady = true;
            }
        }
    }
    if (!isReady)
        return 0;
    Store8(frame.Address(7), Load8(what + 1));  // the ninth value, which has no register
    ctx.f1.f64 = Real(what + 20);
    const uint32_t begun = Call(ctx, base, unit_begin_action, unit, kTask, Load32(what + 8), Load32(what + 16), stands, 0u, 0u);
    if (begun == 0)
        return 0;
    // Its state before, to go back to it afterwards
    Store32(begun + 8, before);
    return 2;
})

// Chooses a server for some service: of all that offer it, the one that failed least often.
//   In:  r3 the list of servers {.., +72 how many the console knows, +76 how many the game knows itself, +80 how often each failed}; r4 the
//        service; r5 where to put how often it failed, or 0
//   Out: r3 = its number (first those of the console), or -1
// (name unconfirmed)
H3_REPLACE_INT(823A36E8, title_server_choose, {
    // The console's list: 208 bytes each {.., +12 the address, +20 a text about its services}. The game's: 218 bytes {address, +16 port,
    // +18 text}
    constexpr uint32_t kServices = 0x82F2495C, kConsoleSize = 208, kOwnTexts = 0x82F24970 + 18, kOwnSize = 218;
    constexpr uint32_t kMostFailures = kNetworkSettings + 5432, kTextSize = 200;
    const uint32_t servers = ctx.r3.u32, service = kServices + ctx.r4.u32 * 4, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 304);
    const uint32_t text = frame.Address(0);
    uint32_t best = kNone;
    int32_t least = int32_t(Load32(kMostFailures));
    // First the servers that the console knows
    for (int32_t i = 0; i < int32_t(Load32(servers + 72)); ++i)
    {
        const uint32_t server = Load32(kServerQueue) + uint32_t(i) * kConsoleSize + 12;
        Store8(text, 0);
        if (server == 0)
            continue;
        Call(ctx, base, csstrncpy, text, server + 8, kTextSize);
        Store8(text + kTextSize - 1, 0);
        if (!True(Call(ctx, base, name_list_contains, service, text)))
            continue;
        if (const int32_t failed = int32_t(Load32(servers + 80 + uint32_t(i) * 4)); failed < least)
        {
            best = uint32_t(i);
            least = failed;
        }
    }
    // Then those that the game knows itself. Their numbers follow
    for (int32_t i = 0; i < int32_t(Load32(servers + 76)); ++i)
    {
        if (!True(Call(ctx, base, name_list_contains, service, kOwnTexts + uint32_t(i) * kOwnSize)))
            continue;
        const uint32_t number = uint32_t(i) + Load32(servers + 72);
        if (const int32_t failed = int32_t(Load32(servers + 80 + number * 4)); failed < least)
        {
            best = number;
            least = failed;
        }
    }
    if (out != 0)
        Store32(out, uint32_t(least));
    return best;
})

// Gives the network address of the server for some service.
//   In:  r3 the list of servers {.., for each service 12 bytes: +4 the server's number, +8 its address, +12 its port; +160 16 requests of
//        60 bytes {state, +4 the service}}; r4 the service; r5 the port to use; r6 where to put the address; r7 where to put the port
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(823A3A10, title_server_get_address, {
    constexpr uint32_t kRequests = 160, kRequestSize = 60, kRequestCount = 16, kIsRunning = 2;
    constexpr uint32_t kConsoleSize = 208, kOwnServers = 0x82F24970, kOwnSize = 218;
    constexpr uint32_t kFound = kServerQueue + 12;  // for each of the console's servers {1 if its address is known, +4 the address}
    constexpr uint32_t kMostFailures = kNetworkSettings + 5432, kTitle = 0x4D530064;
    const uint32_t servers = ctx.r3.u32, service = ctx.r4.u32, port = ctx.r5.u32, address = ctx.r6.u32, portOut = ctx.r7.u32;
    const uint32_t chosen = servers + service * 12;
    GuestFrame frame(ctx, base, 128);
    const uint32_t scratch = frame.Address(0);
    // As long as a request runs, stay with the same server
    for (uint32_t i = 0; i < kRequestCount; ++i)
    {
        const uint32_t request = servers + kRequests + i * kRequestSize;
        if (Load32(request + 4) != service || Load32(request) != kIsRunning)
            continue;
        Store32(address, Load32(chosen + 8));
        Store16(portOut, Load16(chosen + 12));
        return 1;
    }
    Store32(scratch, Load32(kMostFailures));
    const uint32_t number = Call(ctx, base, title_server_choose, servers, service, scratch);
    if (number == kNone)
        return 0;
    // The same server as last time: its address is known. Else one of the console's, or one of the game's own
    if (number == Load32(chosen + 4))
    {
        Store32(address, Load32(chosen + 8));
        Store16(portOut, Load16(chosen + 12));
    }
    else if (int32_t(number) < int32_t(Load32(servers + 72)))
    {
        const uint32_t found = kFound + number * 8, server = Load32(kServerQueue) + number * kConsoleSize;
        if (Load8(found) != 0)
            Store32(address, Load32(found + 4));
        else
        {
            // Ask the console for its address
            if (!True(Call(ctx, base, console_is_online)) || Call(ctx, base, XNetServerToInAddr, Load32(server + 12), kTitle,
                scratch) != 0) return 0;
            Store32(address, Load32(scratch));
            Store8(found, 1);
            Store32(found + 4, Load32(address));
        }
        Store16(portOut, port);
    }
    else
    {
        Store32(address, Call(ctx, base, network_inet_addr, kOwnServers + (number - Load32(servers + 72)) * kOwnSize));
        Store16(portOut, Load16(kOwnServers + (number - Load32(servers + 72)) * kOwnSize + 16));
    }
    // Note it for the next time
    Store32(chosen + 4, number);
    Store32(chosen + 8, Load32(address));
    Store16(chosen + 12, Load16(portOut));
    return 1;
})

// The host tells the other consoles that something happened to an object.
//   In:  r3 the object's handle; r4 and r5 two bytes about it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823ABE70, object_tell_consoles_two_bytes, {
    constexpr uint32_t kEvent = 14, kEventSize = 3, kHowImportant = kNetworkSettings + 1424;
    const uint32_t object = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, callersStack = ctx.r1.u32;
    GuestFrame frame(ctx, base, 48);
    // The list with this one object lies where our caller has a place for our first value
    const uint32_t event = frame.Address(0), objects = callersStack + 20;
    Store32(objects, object);
    // Only in a game over the network, and only on the host
    if (uint32_t(int32_t(int8_t(Load8(TlsSlot(ctx, kGame) + 20))) - 4) > 1)
        return object;
    if (True(Call(ctx, base, game_is_playback)))
        return ctx.r3.u32;
    if (!True(Call(ctx, base, object_get_consoles_to_tell, object, 1u, event)))
        return ctx.r3.u32;
    const uint32_t consoles = Load32(event);
    Store8(event + 1, 0);
    Store8(event + 2, 0);
    Store8(event, 0);
    const uint32_t important = Load32(kHowImportant);
    Store8(event + 1, first);
    Store8(event + 2, second);
    return Call(ctx, base, simulation_event_send, kEvent, 1u, objects, consoles, kEventSize, event, important);
})

// Brings the four users of this console in line with a session: takes out those who have signed out, asks to add those who aren't in it yet,
// and sends again what has changed about the others. The host then also looks after the names and teams of all.
//   In:  r3 the session {.., +16 which of the three it is, .., +32 its members}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823B38D8, session_update_own_players, {
    constexpr uint32_t kUserBytes = 392, kSeen = 2432, kSeenSince = 2444;  // for each of the three sessions which one it was
    constexpr uint32_t kSessionKey = 0x682D8, kOptions = 0x67868, kIsThere = 1, kIsSomebodyElse = 21, kCampaign = 1;
    const uint32_t session = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    // Another session than before: forget when each user was last told about (+368), and when leaving was last asked for (+380)
    if (const uint32_t at = kOwnReports + Load32(session + 16) * 4, key = Load32(session + kSessionKey); key != Load32(at + kSeen))
    {
        Store32(at + kSeenSince, 0);
        for (uint32_t i = 0; i < 4; ++i)
        {
            Store32(at + 544 + i * kUserBytes, 0);
            Store32(at + 556 + i * kUserBytes, 0);
        }
        Store32(at + kSeen, key);
    }
    if (const uint32_t state = Load32(session + kSessionState); state < 4 || state >= 10)
        return session;
    if (True(Call(ctx, base, session_is_leaving, session)))
        return ctx.r3.u32;
    // What the session knows about this console
    const uint32_t options = (Load32(session + kOptions) & 1) != 0 ? session + kOptions + 4 : 0, members = session + 32;
    Call(ctx, base, session_update_own_description, session, members + Load32(members + 19060) * 280 + 40);
    if (Load32(members + 8) != kNone && Load32(members + 12) == Load32(members + 19060))
        Call(ctx, base, session_update_variant_and_name, session);
    const auto IsCampaign = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == kCampaign; };

    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t user = kOwnUsers + i * kUserBytes, userId = user + 4, state = Load32(user);
        const bool isStranger = state == kIsThere
            && !True(Call(ctx, base, session_player_is_on_peer, members, userId, Load32(members + 19060), i));
        // Does the session have a player at this place of this console?
        const uint32_t ownConsole = Load32(members + 19060);
        const bool hasPlayer = (Load32(members + (uint32_t(int32_t(ownConsole) >> 5) + 9) * 4) & 1u << (ownConsole & 31)) != 0 &&
            Load32(members + (ownConsole * 70 + i + 75) * 4) != kNone;
        // The user has gone, or somebody else has signed in there: take that player out of the session
        if (hasPlayer && (Load32(user) == 0 || isStranger))
        {
            if (True(Call(ctx, base, game_in_progress)) && IsCampaign() && (options == 0 || Load32(options) == 0))
                Call(ctx, base, session_set_peer_value, 3u, kNone);
            // Not too often: a setting says how many milliseconds must lie between two tries
            const uint32_t triedAt = user + (Load32(session + 16) + 95) * 4, last = Load32(triedAt);
            if (int32_t(Milliseconds(ctx, base) - last) < int32_t(Load32(kNetworkSettings + 908)))
                continue;
            if (True(Call(ctx, base, session_remove_own_player, session, i)))
                Store32(triedAt, Milliseconds(ctx, base));
            continue;
        }
        if (state != kIsThere)
        {
            Store32(user + (Load32(session + 16) + 95) * 4, 0);
            continue;
        }
        // The user isn't in the session yet: ask to be added. In matchmaking a session may be closed for new players
        if (isStranger)
        {
            if ((!True(Call(ctx, base, game_in_progress)) || IsCampaign()) && options != 0 && Load32(options) != 0)
                continue;
            const uint32_t answer = Call(ctx, base, session_get_join_answer, session, i, userId);
            if (answer == kIsSomebodyElse)
            {
                const uint32_t more = Load32(userId + 352);
                Call(ctx, base, session_ask_to_add_player, session, i, userId, Load32(userId + 284), Load32(userId + 8), userId + 12, more);
            }
            else
            {
                Call(ctx, base, user_note_join_failure, i, answer);
                Call(ctx, base, nonce_slot_clear_if_equal, session, i, userId);
            }
            if (answer != 0)
                continue;
        }
        else
            Call(ctx, base, nonce_slot_clear_if_equal, session, i, userId);
        // Does the session know the same things about the player as this console? If not, send them again
        const uint32_t member = members + Call(ctx, base, session_find_player, members, userId) * 312;
        if (Load32(member + 4556) != kNone && Load32(member + 4528) == Load32(userId + 284))
            Store32(kOwnReports + 544 + (i * 98 + Load32(session + 16)) * 4, 0);
        else
            Call(ctx, base, session_send_player_report, session, i);
    }
    if (True(Call(ctx, base, session_is_host, session)))
        Call(ctx, base, session_update_player_names_and_teams, session);
    return ctx.r3.u32;
})

// Finds out what the menus show about how a player talks: whether it talks now, may talk, and which others it doesn't hear.
//   In:  r3 the player's number, 0 to 15
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C14F8, player_update_voice_state, {
    // For each player 36 bytes {.., +16 its controller, +28 bits: 1 it is there, 2 it sits here, 8 it may talk, +32 whom it doesn't hear,
    // +34 bits}; for each controller 20 bytes {.., +4, +8 and +12 settings of its user, +18 whom it doesn't hear}
    constexpr uint32_t kPlayersAt = kVoices + 164, kPlayerSize = 36, kPlayerCount = 16, kControllers = kVoices + 740;
    constexpr uint32_t kUserSize = 2512;
    constexpr uint32_t kTalks = 1, kOnlyFriends = 2, kIsQuiet = 4, kAllMuted = 8, kHasSetting = 16;
    const uint32_t player = ctx.r3.u32, shown = kPlayersAt + player * kPlayerSize;
    GuestFrame frame(ctx, base, 128);
    const uint32_t scratch = frame.Address(0);
    const uint32_t controller = Load8(kVoices + 953) != 0 && (Load8(shown + 28) & 2) != 0 ? Load32(shown + 16) : kNone;
    const uint32_t user = kConsoleUsers + controller * kUserSize, mine = kControllers + controller * 20;
    const uint32_t second = Load32(user + 264), first = Load32(user + 260), third = Load32(user + 268);
    Store32(mine + 4, second);
    Store32(mine + 8, third);
    Store32(mine + 12, first);
    const bool onlyFriends = first == 1;

    bool isAllowed = true;
    if (True(Call(ctx, base, user_account_can_go_online, user)))
        isAllowed = True(Call(ctx, base, user_can_play_online, controller))
            && !True(Call(ctx, base, users_any_without_online_rights));
    const bool mayTalk = True(Call(ctx, base, network_player_is_talking, controller)) && !onlyFriends && isAllowed;
    const bool isHeard = True(Call(ctx, base, voice_set_player_use, player, mayTalk ? 1u : 0u)) && mayTalk;
    Store8(shown + 28, isHeard ? Load8(shown + 28) | 8 : Load8(shown + 28) & 0xF7);
    const auto Set = [&](uint32_t bit, bool isOn) { Store16(shown + 34, isOn ? Load16(shown + 34) | bit : Load16(shown + 34) & ~bit); };
    Set(kOnlyFriends, onlyFriends);
    Set(kTalks, True(Call(ctx, base, network_player_is_talking, controller)));
    Set(kIsQuiet, !isAllowed);
    Set(kAllMuted, Load8(kVoices + 952) != 0);
    Set(kHasSetting, Load32(mine + 8) == 1);

    // Whom doesn't it hear? One bit for each player
    uint32_t muted = 0;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t other = kPlayersAt + i * kPlayerSize;
        if (i == player || (Load8(other + 28) & 1) == 0)
            continue;
        // The number of its account, 64 bits
        uint64_t account = 0;
        Store32(scratch, 0);
        if (True(Call(ctx, base, squad_session_is_ready, scratch)))
            if (const uint32_t member = Call(ctx, base, session_find_player_who_stays, other, Load32(scratch)); member != kNone)
            {
                Call(ctx, base, group_member_get_number, member);
                account = ctx.r3.u64;
            }
        // Is it on the list of those that the user muted on the console?
        bool isMuted = false;
        if (True(Call(ctx, base, user_account_can_go_online, user)) && !True(Call(ctx, base, user_is_online_guest, user))
            && True(Call(ctx, base, console_is_online)))
        {
            Store32(scratch, 0);
            if (Call(ctx, base, XUserMuteListQuery, controller, Whole{account}, scratch) == 0)
                isMuted = Load32(scratch) != 0;
        }
        // Some may only talk to friends
        if (True(Call(ctx, base, profile_is_online, controller)) || True(Call(ctx, base, users_any_with_paid_rights)))
            if (!True(Call(ctx, base, user_is_friend, controller, Whole{account})))
                isMuted = true;
        const uint32_t bit = 1u << i;
        muted = isMuted ? muted | bit : muted & ~bit;
        if (isMuted)
            Store16(shown + 32, Load16(shown + 32) | bit);
        else if ((Load16(mine + 18) & bit) != 0)
            Store16(shown + 32, Load16(shown + 32) & ~bit);
    }
    Store16(mine + 18, muted);
    return Call(ctx, base, network_player_profile_update, controller);
})

// Goes on with the download of a file: asks for it, waits, and checks that what came is the right one.
//   In:  r3 the download {.., +4 the address of the file, +260 the server, +264 and +268 what for, +272 which connection, +276 1: its
//        checksum is known, +277 the checksum (20 bytes), +300 more for the request, +612 1: send that, +613 text to send, +1640 state,
//        +1644 the request, +1648, +1652 and +1656 the room for the file, +1660 how much came, +1676 how many tries}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823C31D8, download_step, {
    constexpr uint32_t kConnectionSize = 63576, kChecksumSize = 20, kNameSize = 80;
    enum : uint32_t
    {
        kAsks = 2,
        kWaits = 3,
        kIsStored = 4,
        kHasCome = 5,
        kHasFailed = 6,
        kIsMissing = 7,
    };
    const uint32_t download = ctx.r3.u32, connection = kWebConnections + Load32(download + 272) * kConnectionSize;
    const uint32_t state = Load32(download + 1640);
    GuestFrame frame(ctx, base, 1936);
    if (state == kAsks)
    {
        // The request {the address, .., +281 a text, +1304 its end, +1308 more}
        const uint32_t request = frame.Address(240);
        Call(ctx, base, server_request_init, request, download + 4, Load8(download + 612) != 0 ? 1u : 0u);
        if (Load8(download + 612) != 0)
            Call(ctx, base, memory_copy, request + 1308, download + 300, 312u);
        Call(ctx, base, csstrncpy, request + 281, download + 613, 1024u);
        Store8(request + 1304, 0);
        const uint32_t server = Load32(download + 260), room = Load32(download + 1652);
        const uint32_t number = Call(ctx, base, server_queue_add_file, connection, server, request, room, Load32(download + 1656));
        Store32(download + 1644, number);
        Store32(download + 1640, number != 0 ? kWaits : kHasFailed);
        return number;
    }
    // Nothing is under way
    if (state != kWaits)
        return download;

    const uint32_t why = frame.Address(0), checksum = frame.Address(16), known = frame.Address(48), name = frame.Address(80);
    const uint32_t shortName = frame.Address(160), size = download + 1660;
    // How far is the request: 1 all has come, 2 it goes on, else it failed
    const uint32_t result = Call(ctx, base, server_queue_read_file, connection, Load32(download + 1644), size, 0u, why);
    Call(ctx, base, path_make_short, download + 4, name);
    bool isBroken = false;
    const auto KeepFile = [&] {
        const uint32_t room = Load32(download + 1652), bytes = Load32(size);
        if (True(Call(ctx, base, network_list_begin_file, kWebCache, name, room, bytes, download + 277, download + 1648)))
            Store32(download + 1640, kIsStored);
    };
    // Compares it with the list of files that the server gave us before. Out: is it broken?
    const auto CheckWithList = [&] {
        const uint32_t list = Call(ctx, base, network_settings_get);
        if (list == 0)
            return false;
        if (Call(ctx, base, content_find_state, list, name) != 1)
        {
            Call(ctx, base, network_answers_remember, list, name, checksum, Load32(download + 268));
            return false;
        }
        if (!True(Call(ctx, base, network_file_get_sum, list, name, known)) || !IsSame(checksum, known, kChecksumSize))
            return true;
        if (Load32(list + 4) == 0)
            return false;
        // Note when we got it {how many files, +4 100 bytes for each}
        Call(ctx, base, csstrncpy, shortName, name, kNameSize);
        Store8(shortName + kNameSize - 1, 0);
        for (int32_t i = 0; i < int32_t(Load32(Load32(list + 4))); ++i)
            if (Call(ctx, base, game_strncmp, shortName, Load32(list + 4) + uint32_t(i) * 100 + 4, kNameSize) == 0)
            {
                const uint32_t now = Call(ctx, base, system_milliseconds);
                Store32(list + uint32_t(i + 3) * 4, now);
                break;
            }
        return false;
    };
    // The file is there. Is it the right one? Either the checksum was given, or the list of files knows it
    if (result == 1)
    {
        const uint32_t tries = Load32(download + 1676) + 1, what = Load32(download + 264);
        Store32(download + 1644, 0);
        Store32(download + 1640, kHasCome);
        Store32(download + 1676, tries);
        if (what != 0)
        {
            const uint32_t bytes = Load32(size);
            if (!True(Call(ctx, base, sha1_make, Load32(download + 1652), bytes, 1u, checksum)))
                isBroken = true;
            else if (Load8(download + 276) != 0)
            {
                isBroken = !IsSame(download + 277, checksum, kChecksumSize);
                if (!isBroken)
                    KeepFile();
            }
            else
            {
                isBroken = CheckWithList();
                if (!isBroken)
                {
                    Call(ctx, base, memory_copy, download + 277, checksum, kChecksumSize);
                    KeepFile();
                }
            }
        }
    }
    // It is over, or it goes on
    if (!isBroken && result != 2)
        return ctx.r3.u32;
    // It failed. The server may also have said that there is no such file
    const uint32_t reason = Load32(why);
    Store32(download + 1644, 0);
    const uint32_t tries = Load32(download + 1676) + 1;
    Store32(download + 1640, isBroken || reason != 1 ? kHasFailed : kIsMissing);
    Store32(download + 1676, tries);
    // The list remembers that there is no such file, so that nobody asks for it again soon
    if (reason == 1 && Load32(download + 264) == 2)
        if (const uint32_t list = Call(ctx, base, network_settings_get); list != 0)
            Call(ctx, base, network_answers_remember, list, name, 0u, Load32(download + 268));
    return ctx.r3.u32;
})

// Shares out how much the console may send now among its connections: those that the game can't do without get most.
//   In:  r3 the connections {.., +16 the settings, from +2728 32 connections of 4328 bytes}; r4 the least that it sends; r7 1: the game
//        runs already; r8 how many there are; r9 and r10 how many of two kinds are without a part of their own; on the stack 1: count what
//        is left as sent, and what to give back
//   Out: r3 = 1 if the last value isn't 0
// (name unconfirmed)
H3_REPLACE_INT(823DBD08, connections_share_out_bandwidth, {
    constexpr uint32_t kUsesOther = 0x21E0A, kPercent = 0x21E0C, kLimit = 0x21E10, kFixed = 0x21E14, kIsPlain = 0x21E08;
    constexpr uint32_t kTotal = 0x21F40, kLeft = 0x21F44, kFirst = 4132, kSize = 4328, kCount = 32;
    constexpr uint32_t kStep = kNetworkSettings + 564, kNeverThrottles = kNetworkSettings + 4290, kEight = 0x82026480;
    // Texts for the log
    constexpr uint32_t kThrottledUp = 0x82045AB0, kThrottledDown = 0x82045AC4, kHighLatency = 0x82045ADC;
    constexpr uint32_t kPacketLoss = 0x82045AEC, kLossSpike = 0x82045AF8, kToHost = 0x82045B0C, kToClient = 0x82045B1C,
        kToJoining = 0x82045B2C;
    const uint32_t all = ctx.r3.u32;
    const int32_t least = ctx.r4.s32, count = ctx.r8.s32, bearing = ctx.r9.s32, extra = ctx.r10.s32;
    const int32_t both = int32_t(ctx.r9.u32 + ctx.r10.u32);
    const bool isRunning = True(ctx.r7.u32);
    const uint32_t countsLeft = Load32(ctx.r1.u32 + 84), gives = Load32(ctx.r1.u32 + 92);  // the ninth and tenth value: on our caller's stack
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const auto Setting = [&](uint32_t at) { return Load32(Load32(all + 16) + at); };
    const auto Number = [&](uint32_t at) { return int32_t(Setting(at)); };
    const auto Percent = [](uint32_t of, uint32_t percent) { return int32_t(of * percent) / 100; };

    // How much in all?
    int32_t total;
    {
        const bool usesOther = Load8(all + kUsesOther) != 0;
        const int32_t part = Percent(Setting(usesOther ? 768 : 772), Load32(all + kPercent)), most = Number(usesOther ? 396 : 392);
        total = part > most ? most : part;
    }
    if (True(Call(ctx, base, network_get_connection, frame.Address(16), frame.Address(8), frame.Address(4), frame.Address(0))))
        if (const int32_t measured = Percent(Setting(776), Load32(frame.Address(32))); total > measured)
            total = measured;
    if (const uint32_t fixed = Load32(all + kFixed); fixed != kNone)
        total = int32_t(fixed);
    else if (const int32_t limit = int32_t(Load32(all + kLimit)); limit > total)
        total = limit;
    if (least > total)
        total = least;

    // A connection {-1404 what it is connected to, or 0, +0 it is open, +1 the game can't do without it, +2 it can be measured, +3 it is a
    // client's, +4 it is the host's, +5 it is used, +6 somebody joins, +8 how much it sends}
    const auto Connection = [&](int32_t i) { return all + kFirst + uint32_t(i) * kSize; };
    const auto Is = [&](uint32_t connection, uint32_t what) { return Load8(connection + what) != 0; };
    const auto IsOpen = [&](uint32_t connection) { return Load32(connection - 1404) != 0 && Is(connection, 0); };
    if (count > 0)
    {
        // At least what they all need together
        int32_t needs = 0;
        bool hasClients = false;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 2) || !Is(connection, 5))
                continue;
            const bool isClient = Is(connection, 3);
            needs = int32_t(Setting(isClient ? 452 : 448) + uint32_t(needs));
            hasClients |= isClient;
        }
        if (needs != 0 && !hasClients)
            needs = int32_t(Load32(kStep) + uint32_t(needs));
        if (needs > total)
            total = needs;
    }
    Store32(all + kTotal, uint32_t(total));
    const auto Finish = [&](uint32_t left) {
        Store32(all + kLeft, left);
        if (Load32(kFileTransfers + 10588) == kNone)
            Store32(kFileTransfers + 4216, left);
        return gives != 0 ? 1u : 0u;
    };
    if (count <= 0)
        return Finish(uint32_t(total));

    int32_t left = total, served = 0, done = 0;
    const uint32_t reserved = Setting(400) * uint32_t(bearing > 0 ? bearing : both);
    // How many parts are given out
    int32_t parts = int32_t(uint32_t(count) - uint32_t(both) + (bearing > 0 ? uint32_t(extra) : 0));
    // Shares out one part of a kind
    const auto Give = [&](int32_t i, int32_t share, uint32_t most, uint32_t atLeast, uint32_t text) {
        const int32_t amount = share > int32_t(most) ? int32_t(most) : share;
        return Call(ctx, base, connection_limit_rate, all, i, count, amount, atLeast, most);
    };

    // First, one step for each that has nothing yet, if there is enough
    if (const uint32_t step = Load32(kStep); parts > 0 && total >= int32_t(step + reserved))
    {
        served = 1;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || (Is(connection, 1) && bearing <= 0) || Is(connection, 2))
                continue;
            const int32_t wants = int32_t(Load32(connection + 168)), most = int32_t(Load32(kStep)), amount = wants > most ? most : wants;
            Store32(connection + 164, uint32_t(amount));
            Call(ctx, base, connection_set_rate, all, i, amount);
            if (done == 0)
                left -= int32_t(Load32(kStep));
            ++done;
        }
    }
    int32_t open = count - done;

    // Those that the game can't do without
    if (open != 0 && bearing == 0 && extra > 0)
    {
        const int32_t each = left / both, most = Number(408), share = each > most ? most : each;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 1))
                continue;
            const uint32_t settings = Load32(all + 16);
            const uint32_t given = Call(ctx, base, connection_limit_rate, all, i, count, share, Load32(settings + 388),
                Load32(settings + 408));
            --open;
            left -= int32_t(given);
            ++parts;
        }
    }

    // Look for connections that are bad, and note it in the log when that lasts for a while
    if (open != 0 && Load8(kNeverThrottles) == 0)
    {
        const int32_t each = left / open, most = Number(412), share = each > most ? most : each;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 2) || Load32(connection + 132) == kNone)
                continue;
            const auto Count = [&](bool isBad, uint32_t counter, uint32_t limit, uint32_t text) {
                if (!isBad)
                {
                    Store32(counter, 0);
                    return;
                }
                const uint32_t times = Load32(counter) + 1;
                Store32(counter, times);
                if (times == Setting(limit) && Is(connection, 0) && Is(connection, 2))
                    Call(ctx, base, connection_note_results, all, i, 1u);
            };
            const bool isClient = Is(connection, 3);
            const int32_t slow = Number(isClient ? 720 : 728), enough = Number(isClient ? 724 : 732);
            const int32_t slowDown = Number(isClient ? 728 : 720);
            Count(int32_t(Load32(connection + 8)) < slow && share > enough, connection + 188, 704, kThrottledUp);
            Call(ctx, base, traffic_count_update, connection - 1236);
            const double packets = ToReal(Load32(connection - 1028)), bytes = Single(packets * Real(connection - 1200));
            Count(ppc::Fctiwz(Single(bytes * Real(kEight))) < slowDown, connection + 192, 704, kThrottledDown);
            Count(int32_t(Load32(connection - 1320)) > Number(736), connection + 196, 708, kHighLatency);
            Count(int32_t(Load32(connection + 104)) > Number(740), connection + 200, 712, kPacketLoss);
            Count(int32_t(Load32(connection + 184)) >= Number(744), connection + 204, 716, kLossSpike);
            Store32(connection + 184, 0);
        }
    }

    // The rest is shared out in the order: to the host, to clients, and to those who are joining
    if (open != 0)
    {
        const int32_t each = left / open;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 4))
                continue;
            const bool isUsed = Is(connection, 5);
            const uint32_t atLeast = Setting(isUsed ? 420 : 388), most = Setting(isUsed ? 432 : 412);
            const uint32_t given = Give(i, each, most, atLeast, kToHost);
            --open;
            left -= int32_t(given);
            ++parts;
        }
    }
    if (open != 0)
    {
        const int32_t each = left / open;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 3))
                continue;
            const bool isUsed = Is(connection, 5);
            if (isUsed && Is(connection, 6))
                continue;
            const uint32_t most = Setting(!isUsed ? 416 : isRunning ? 444 : 436), atLeast = Setting(isUsed && !isRunning ? 424 : 388);
            const uint32_t given = Give(i, each, most, atLeast, kToClient);
            --open;
            left -= int32_t(given);
            ++parts;
        }
    }
    if (open != 0)
    {
        const int32_t each = left / open;
        for (int32_t i = 0; i < int32_t(kCount); ++i)
        {
            const uint32_t connection = Connection(i);
            if (!IsOpen(connection) || !Is(connection, 3) || !Is(connection, 5) || !Is(connection, 6))
                continue;
            const uint32_t given = Give(i, each, Setting(440), Setting(428), kToJoining);
            ++parts;
            left -= int32_t(given);
        }
    }

    // What is still left goes in whole steps to the parts
    const int32_t step = int32_t(Load32(kStep));
    if (left >= step && parts > served && Load8(all + kIsPlain) == 0)
    {
        const int32_t steps = int32_t(Divide(uint32_t(left), uint32_t(step))), more = parts - served, given = more > steps ? steps : more;
        left -= given * step;
        parts += given;
    }
    if (Load8(kVoices + 953) != 0)
    {
        Store32(kVoices + 8, uint32_t(parts));
        Store32(kVoices + 12, uint32_t(parts));
    }
    return Finish(countsLeft != 0 && Load8(all + kIsPlain) == 0 ? 0u : uint32_t(left));
})
