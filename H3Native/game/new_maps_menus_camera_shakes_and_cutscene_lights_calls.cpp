// What time it is, preparing all systems of the game for a new map, the menus' work in each picture, how the camera shakes and is kicked,
// how an effect begins its next part, and lights that belong to somebody in a cutscene.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.
// The functions with H3_REPLACE_BEHIND_HOOK_.. are called by a hook of ours in H3Recomp/hooks, which adds something to them (for films that
// play the same every time, for 60 ticks per second, for the texts of the PC version).

#include "comes_from.h"
#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "replace_behind_hook.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82089300, network_measure_and_send);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208B4F8, game_end_should_start);
H3_GAME_FUNCTION(8208B8E8, screen_close_current);
H3_GAME_FUNCTION(8208B958, menus_update);
H3_GAME_FUNCTION(8208C7E8, session_is_active);
H3_GAME_FUNCTION(8208CED8, alert_boxes_update);
H3_GAME_FUNCTION(8208DC48, network_session_get_mode);
H3_GAME_FUNCTION(8208DCF8, loading_wait_is_over);
H3_GAME_FUNCTION(8208DF10, rumble_update_enabled);
H3_GAME_FUNCTION(8208E208, user_plays_own_music);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D5BC8, user_first_controller_get);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820F75E8, decal_test_overlap);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(8212C528, matrix4x3_from_axis_angle);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821B7318, game_set_options);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821E74F0, render_thread_copy_states);
H3_GAME_FUNCTION(82233B10, effect_is_in_view);
H3_GAME_FUNCTION(82234688, effect_begin_playing);
H3_GAME_FUNCTION(822351E0, effect_begin);
H3_GAME_FUNCTION(82235650, effect_set_event);
H3_GAME_FUNCTION(82235728, effect_update_places);
H3_GAME_FUNCTION(82235F80, effect_get_location_matrix);
H3_GAME_FUNCTION(82236068, thing_find_map_part);
H3_GAME_FUNCTION(82238408, effect_send_begin_and_places);
H3_GAME_FUNCTION(82238618, effect_send_end);
H3_GAME_FUNCTION(82238708, effect_choose_next_event);
H3_GAME_FUNCTION(82238A60, effect_parts_mark);
H3_GAME_FUNCTION(82238ED8, object_location_pick_active_cluster);
H3_GAME_FUNCTION(82239528, effect_update);
H3_GAME_FUNCTION(8223AF38, chain_cursor_next);
H3_GAME_FUNCTION(8223B560, effect_system_set_scales);
H3_GAME_FUNCTION(8223B788, effect_geometry_sample_set_from_source);
H3_GAME_FUNCTION(8223EB20, camera_shake_apply);
H3_GAME_FUNCTION(822B8EE0, object_light_find_or_add);
H3_GAME_FUNCTION(822B9030, cinematic_lighting_rebuild_all);
H3_GAME_FUNCTION(82300E60, cinematic_light_new_for_object);  // makes one light of a cutscene
H3_GAME_FUNCTION(8233E1A0, damage_list_apply);
H3_GAME_FUNCTION(8234B940, weapon_add_age);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8246E080, typed_names_update);
H3_GAME_FUNCTION(8246EDF0, console_messages_choose_place);
H3_GAME_FUNCTION(8246F498, loading_screen_update);
H3_GAME_FUNCTION(824733B8, first_person_find_player);
H3_GAME_FUNCTION(82478648, sign_in_messages_update);
H3_GAME_FUNCTION(8247A028, pending_join_update);
H3_GAME_FUNCTION(8247A2A8, join_failure_show);
H3_GAME_FUNCTION(8247A4E8, network_menu_update);
H3_GAME_FUNCTION(8247B838, menu_begin_waiting_film);
H3_GAME_FUNCTION(82482CE8, console_notifications_handle);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(824A2F48, lobby_choose_first_settings);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);
H3_GAME_FUNCTION(82581930, XFlushUtilityDrive);  // part of the console's own library
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258EFF0, game_controlfp);  // chooses which mistakes in calculations stop the program (part of the C library)
H3_GAME_FUNCTION(82590950, game_rand);  // rand
H3_GAME_FUNCTION(825A0378, XLaunchNewImage);  // leaves the game, back to the console's own menu

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace atomics = h3::native::cseries::atomics;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::ComesFrom;
    using h3::native::GuestFrame;
    using h3::native::cseries::random_seeds::LocalRandomSeed;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // How the views of the players at this console shake (a place in the thread's list) {.., +8 to +16 how far a script's shaking moves,
    // +20 to +28 and turns, +32 how strong, +36 (16 bits) how many ticks are left, +38 of how many, +40 bit 0 = a script shakes it, bit 1 =
    // it gets weaker, not stronger}. The states of the players' own views begin at +52
    constexpr uint32_t kStateBytes = 164, kFirstState = 52;
    // In such a state, 1. a kick, such as from a shot that hit {+0 axis, +12 which way, +76 how many ticks, +80 (16 bits) how it ends, +84
    // angle, +88 how far, .., +132 (16 bits) ticks left, .., +160 how strong}. 2. shaking {+100 how many ticks, +104 (16 bits) how it
    // ends, +108 how far it moves, +112 and turns, +116 (16 bits) a wave that makes it stronger and weaker, +120 how long the wave is, +124
    // how much it does, .., +134 (16 bits) ticks left, .., +156 how strong}. +140 bit 2 and 3: the kick, the shaking doesn't end
    enum : uint32_t { kKickIsKept = 4, kShakingIsKept = 8 };
    constexpr uint32_t kIdentity = 0x8203AAC8;  // a matrix that changes nothing
    constexpr uint32_t kTwo = 0x820242D8;

    // The next random number for things that are only seen, 16 bits
    uint32_t NextRandom16()
    {
        const uint32_t seed = LocalRandomSeed();
        Store32(seed, Load32(seed) * 0x19660D + 0x3C6EF35F);
        return Load16(seed);
    }
    // The same as a fraction from -1 to 1
    double NextRandomBothWays()
    {
        constexpr uint32_t kOneOf65535 = 0x82000B34;
        const double share = Single(Single(double(NextRandom16())) * Real(kOneOf65535));
        return Single(share * Real(kTwo) - Real(kOne));
    }
}

// Tells what time it is, in seconds since 1970.
//   In:  r3 where to put it as well (64 bits), or 0
//   Out: r3 = the seconds (64 bits)
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT64(82095DB8, time_get_seconds, {
    // The console counts in steps of a ten-millionth of a second since 1601
    constexpr uint64_t kStepsUntil1970 = 116444736000000000, kStepsPerSecond = 10000000;
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t steps = frame.Address(0);
    Call(ctx, base, system_get_date, steps);
    const uint64_t seconds = (Load64(steps) - kStepsUntil1970) / kStepsPerSecond;
    if (out != 0)
        Store64(out, seconds);
    return seconds;
})

// Stops the parts of the sound chip that unpack a voice's sound, unless they are stopped already.
//   In:  r3 voice {how many parts, +4 bits: 0x10000 and 0x20000 = stopped, +8 their records, 96 bytes each {.., +80 (16 bits) number}}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82138CA0, xma_voice_lock_contexts, {
    constexpr uint32_t kIsStopping = 0x10000, kIsStopped = 0x30000, kRecordBytes = 96;
    constexpr uint32_t kStopBits = 0x7FEA1A40;  // of the sound chip itself: one bit for each part, 32 in each word
    const uint32_t voice = ctx.r3.u32;
    if ((Load32(voice + 4) & kIsStopped) == 0)
        for (uint32_t i = 0; i < Load32(voice); ++i)
        {
            const uint32_t number = Load16(Load32(voice + 8) + i * kRecordBytes + 80);
            // The chip has the bytes of a word the other way round
            Store32(kStopBits + (number >> 5) * 4, __builtin_bswap32(1u << (number & 31)));
        }
    Store32(voice + 4, Load32(voice + 4) | kIsStopping);
    return 0;
})

// Has all 92 systems of the game (objects, sound, AI, ..) begin anew for a map that was just loaded.
//   In:  r3 the options with which it is played
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821B7160, game_initialize_for_new_map, {
    constexpr uint32_t kSystems = 0x820397F0, kSystemCount = 92, kSystemBytes = 48, kBeginMap = 8;
    const uint32_t options = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
    for (const uint32_t list : { 63544u, 64056u, 64568u })
        Call(ctx, base, memory_fill, game + list, 0u, 512u);

    // Nothing may be drawn in the meantime
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    if (Load8(kChecksRounding) != 0)
        Call(ctx, base, game_controlfp, 0x0100001Fu, 0x000FFFFFu);
    Store8(TlsSlot(ctx, tls::kGameGlobals), 1);
    Call(ctx, base, game_set_options, options);
    for (uint32_t i = 0; i < kSystemCount; ++i)
        if (const uint32_t begin = Load32(kSystems + i * kSystemBytes + kBeginMap); begin != 0)
            CallIndirect(ctx, base, begin);
    Store8(TlsSlot(ctx, tls::kGameGlobals), 0);
    Store8(TlsSlot(ctx, tls::kGameGlobals) + 1, 1);
    Call(ctx, base, graphics_chip_release, taken);
    return ctx.r3.u32;
})

// Chooses with which numbers the random numbers begin: always the same one for those that decide what happens in a match, so that it can be
// played again from a film, and one from the clock for those that are only seen or heard.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821F6BA0, random_seeds_make, {
    constexpr uint32_t kFirstSeed = 30888;  // a place in the thread's list
    GuestFrame frame(ctx, base, 32);
    Store32(TlsSlot(ctx, tls::kRandomState), kFirstSeed);
    const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
    const uint32_t seconds = Call(ctx, base, time_get_seconds, 0u);
    const uint32_t number = Call(ctx, base, game_rand);
    Store32(LocalRandomSeed(), number ^ seconds ^ milliseconds);
    return ctx.r3.u32;
})

// Moves and turns a player's camera for everything that shakes it now: a script, a kick from a hit, an explosion, and an effect of the
// screen.
//   In:  r3 which player at this console, or -1; r4 the camera's matrix, which is changed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8212BF98, camera_apply_shaking, {
    constexpr uint32_t kScriptShakes = 1, kGetsWeaker = 2;
    constexpr uint32_t kMatrixBytes = 52, kPlace = 40;      // where the place is in a matrix
    const uint32_t player = ctx.r3.u32, camera = ctx.r4.u32;
    if (player == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t point = frame.Address(0), vector = frame.Address(16), turn = frame.Address(32);
    const uint32_t effects = TlsSlot(ctx, tls::kPlayerEffects);
    const double zero = Real(kZero), one = Real(kOne);

    if ((Load32(effects + 40) & kScriptShakes) != 0)
    {
        // Only the script counts. How strong is it now?
        double strength = Real(effects + 32);
        Call(ctx, base, memory_copy, turn, kIdentity, kMatrixBytes);
        if (const int32_t left = int16_t(Load16(effects + 36)); left > 0)
        {
            const double share = Single(Single(double(left)) / Single(double(int16_t(Load16(effects + 38)))));
            strength = Single(((Load32(effects + 40) & kGetsWeaker) != 0 ? share : Single(one - share)) * strength);
        }
        if (!(strength > zero))
            strength = zero;
        else if (!(strength < one))
            strength = one;
        StoreFloat(TlsSlot(ctx, tls::kRumble) + 552, strength);
        // Turn it a little by chance, and move it a little by chance
        const double tilt = NextRandomBothWays(), up = NextRandomBothWays(), side = NextRandomBothWays();
        ctx.f1.f64 = Single(Single(side * Real(effects + 20)) * strength);
        ctx.f2.f64 = Single(Single(Real(effects + 24) * up) * strength);
        ctx.f3.f64 = Single(Single(Real(effects + 28) * tilt) * strength);
        Call(ctx, base, matrix4x3_from_angles, turn);
        const double z = NextRandomBothWays(), y = NextRandomBothWays(), x = NextRandomBothWays();
        StoreFloat(turn + kPlace + 8, Single(Single(Real(effects + 16) * z) * strength));
        StoreFloat(turn + kPlace + 4, Single(Single(Real(effects + 8) * y) * strength));
        StoreFloat(turn + kPlace, Single(Single(x * Real(effects + 12)) * strength));
        Call(ctx, base, matrix4x3_multiply, camera, turn, camera);
        return ctx.r3.u32;
    }

    const uint32_t state = effects + kFirstState + player * kStateBytes;
    // How long something still lasts, in ticks: all of them less the ones that are over
    const auto TicksOver = [&](int32_t ticksLeft, uint32_t allTicksAt)
    {
        const double perTick = Real(TlsSlot(ctx, kGameTime) + 8);
        return -Single(perTick * Single(double(ticksLeft)) - Real(allTicksAt));
    };

    // A kick: turns the camera around the axis, and moves it
    if (const int32_t left = int16_t(Load16(state + 132)); left > 0 || (Load8(state + 140) & kKickIsKept) != 0)
    {
        double share = one;
        if ((Load8(state + 140) & kKickIsKept) == 0)
        {
            const double all = Real(state + 76);
            ctx.f1.f64 = Single(one - Single(Single(all - Single(double(left))) / all));
            Call(ctx, base, transition_function_evaluate, uint32_t(Load16(state + 80)));
            share = Single(ctx.f1.f64 * Real(state + 160));
        }
        // It turns around the line that is across the axis, on the level
        const double angle = Single(Real(state + 84) * share);
        const double axisX = Real(state), axisY = Real(state + 4);
        const double none = Single(Real(state + 8) * zero);
        StoreFloat(vector, Single(none - axisY));
        StoreFloat(vector + 4, Single(axisX - none));
        StoreFloat(vector + 8, Single(axisY * zero - Single(axisX * zero)));
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = Single(Real(state + 84) * share);
        Call(ctx, base, math_sine);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, matrix4x3_from_axis_angle, turn, vector);
        const double distance = Single(Real(state + 88) * share);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(turn + kPlace + i, Single(Real(state + 12 + i) * share + Single(Real(state + i) * distance)));
        Call(ctx, base, matrix4x3_multiply, camera, turn, camera);
    }

    // Shaking, such as from an explosion
    if (const int32_t left = int16_t(Load16(state + 134)); left > 0 || (Load8(state + 140) & kShakingIsKept) != 0)
    {
        Call(ctx, base, memory_copy, turn, kIdentity, kMatrixBytes);
        double share = one;
        if ((Load8(state + 140) & kShakingIsKept) == 0)
        {
            const uint32_t function = Load16(state + 104);
            ctx.f1.f64 = Single(one - Single(TicksOver(left, state + 100) / Real(state + 100)));
            Call(ctx, base, transition_function_evaluate, function);
            share = Single(ctx.f1.f64 * Real(state + 156));
        }
        // A wave makes it stronger and weaker
        const double part = Real(state + 124);
        const uint32_t wave = Load16(state + 116);
        ctx.f1.f64 = Single(TicksOver(left, state + 100) / Real(state + 120));
        Call(ctx, base, periodic_function_evaluate, wave);
        const double strength = Single(Single(ctx.f1.f64 * part + Single(one - part)) * share);
        const double distance = Single(Real(state + 108) * strength), angle = Single(Real(state + 112) * strength);
        ctx.f1.f64 = distance > zero ? distance : zero;
        ctx.f2.f64 = angle > zero ? angle : zero;
        Call(ctx, base, camera_shake_apply, 0u, 0u, turn);
        Call(ctx, base, matrix4x3_multiply, camera, turn, camera);
    }

    // An effect of the screen {its tag, .., +8 how long it has been on}, whose tag may have a curve for shaking
    const uint32_t effect = TlsSlot(ctx, tls::kCortanaEffect);
    if (const uint32_t tag = Load32(effect); tag != kNone)
    {
        Call(ctx, base, memory_copy, turn, kIdentity, kMatrixBytes);
        const uint32_t definition = TagData(tag);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = zero;
        if (Load32(definition + 80) != 0)
            if (const uint32_t shaking = Load32(definition + 84); shaking != 0 && Load32(shaking + 60) != 0)
            {
                Call(ctx, base, hud_animation_position_get, Load32(shaking + 64), Load32(effect + 8), point, vector, vector);
                ctx.f1.f64 = Real(point);
                ctx.f2.f64 = Real(point + 4);
            }
        Call(ctx, base, camera_shake_apply, 0u, 0u, turn);
        Call(ctx, base, matrix4x3_multiply, camera, turn, camera);
    }
    return ctx.r3.u32;
})

// Begins a kick of a player's camera, if it is stronger or longer than the one that goes on.
//   In:  r3 which player at this console; r4 the state of their view (see kStateBytes above); r5 what the kick is like {seconds, +4 (16 bits)
//        how it ends, +8 angle, +12 how far, +16 and +20 between which numbers it is moved}; r6 where the hit came from (a direction); f1
//        how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8223EE80, camera_kick_begin, {
    constexpr uint32_t kViewBytes = 108, kViewAngles = 972;  // a place in the thread's list; where each player looks
    constexpr uint32_t kFullTurn = 0x820249C8, kAlmostNothing = 0x8202490C;
    const uint32_t player = ctx.r3.u32, state = ctx.r4.u32, definition = ctx.r5.u32, from = ctx.r6.u32;
    const double strength = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t angles = frame.Address(0), direction = frame.Address(8), look = frame.Address(24);

    // A new one counts if it is longer than what is left, or stronger. If both are equally strong, the one that lasts longer
    const double seconds = Real(definition), ticksLeft = Single(double(int16_t(Load16(state + 132))));
    if (!(seconds > ticksLeft))
        if (const double before = Real(state + 160); !(strength > before))
            if (strength < before || !(Single(Real(TlsSlot(ctx, kGameTime) + 8) * ticksLeft) < seconds))
                return ctx.r3.u32;

    // From where did it come, and where do they look? Both on the level
    const double zero = Real(kZero), one = Real(kOne), almostNothing = Real(kAlmostNothing);
    Copy(direction, from, 12);
    StoreFloat(direction + 8, zero);
    Call(ctx, base, vector3d_normalize, direction);
    Copy(angles, TlsSlot(ctx, tls::kPlayerControlGlobals) + player * kViewBytes + kViewAngles, 8);
    Call(ctx, base, vector3d_from_angles, look, angles);
    StoreFloat(look + 8, zero);
    Call(ctx, base, vector3d_normalize, look);
    const auto HasLength1 = [&](uint32_t vector)
    {
        const double x = Real(vector), y = Real(vector + 4), z = Real(vector + 8);
        return std::fabs(Single(Single(z * z + Single(y * y + Single(x * x))) - one)) < almostNothing;
    };
    if (!HasLength1(direction) || !HasLength1(look))
        return ctx.r3.u32;
    Call(ctx, base, vector2d_angle_between, look, direction);
    const double angle = ctx.f1.f64;

    // Take over what it is like. The seconds become ticks
    Copy(state + 76, definition, 24);
    StoreFloat(state + 160, strength);
    const double ticks = Single(Single(double(int16_t(Load16(TlsSlot(ctx, kGameTime) + 4)))) * Real(state + 76));
    StoreFloat(state + 76, ticks);
    Store16(state + 132, uint16_t(ppc::Fctiwz(ticks)));

    // The axis
    ctx.f1.f64 = angle;
    {
        // At 60 ticks per second, H3Recomp/hooks/player_effects.cpp corrects the number of ticks here
        const ComesFrom place(ctx, 0x8223F030);
        const KeptRegister stateForHook(ctx.r31, state);
        const KeptRegister definitionForHook(ctx.r27, definition);
        Call(ctx, base, math_cosine);
    }
    StoreFloat(state, Single(ctx.f1.f64));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    StoreFloat(state + 4, Single(ctx.f1.f64));
    StoreFloat(state + 8, zero);

    // Which way it moves: some direction across the axis, by chance, and how far by chance, too
    constexpr uint32_t kOneOf65535 = 0x82000B34;
    const uint32_t movement = state + 12;
    const double least = Real(state + 92), room = Single(Real(state + 96) - least);
    const uint32_t firstRandom = NextRandom16(), secondRandom = NextRandom16();
    const double axisX = Real(state), axisY = Real(state + 4), none = Single(Real(state + 8) * zero);
    StoreFloat(movement + 4, Single(none - axisX));
    StoreFloat(movement, Single(axisY - none));
    StoreFloat(movement + 8, Single(axisX * zero - Single(axisY * zero)));
    const double distance = Single(room * Single(Single(double(firstRandom)) * Real(kOneOf65535)) + least);
    const double turned = Single(Single(Single(double(secondRandom)) * Real(kOneOf65535)) * Real(kFullTurn));
    Call(ctx, base, vector3d_normalize, movement);
    ctx.f1.f64 = turned;
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = turned;
    Call(ctx, base, math_sine);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, vector3d_rotate_about_axis, movement, state);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(movement + i, Single(Real(movement + i) * distance));
    Store8(state + 140, Load8(state + 140) | kKickIsKept);
    return ctx.r3.u32;
})

// Has an effect begin (again): chooses its random number and its first event, and starts its sound that repeats. Damage that it does on the
// way is collected, and done at the end.
//   In:  r3 effect
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82234688, effect_begin_playing, {
    constexpr uint32_t kEffectBytes = 156, kSoundBytes = 28;  // tables in the thread's list
    const uint32_t effect = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3088);
    const uint32_t cursor = frame.Address(0), damage = frame.Address(16);  // {52 bytes each, .., +416 how many, .., +2980 ..}
    // {.., +4 bits, +8 tag, +12 its sound, .., +92 where it plays: up to 16 places in the tag's list, .., +132 its random number}
    const uint32_t entry = TlsElement(ctx, tls::kEffects, effect, kEffectBytes);
    Store32(kEffectDamageList, damage);
    Store32(damage + 2980, 0);
    Store32(damage + 416, 0);
    const uint32_t definition = TagData(Load32(entry + 8));
    Store32(entry + 4, Load32(entry + 4) & ~0x2000u);
    Store32(entry + 4, Load32(entry + 4) & ~2u);
    uint32_t number = Load32(definition + 4);
    if (number == 0)
        number = NextRandom16();
    Store32(entry + 132, number);

    // Its events: all at once, or the first one that chance allows. If there is none, it is over already
    if ((Load32(definition) & 2) != 0)
        Call(ctx, base, effect_parts_mark, effect);
    else if (const uint32_t event = Call(ctx, base, effect_choose_next_event, entry); int32_t(event) < int32_t(Load32(definition + 44)))
        Call(ctx, base, effect_set_event, effect, uint32_t(int32_t(int16_t(event))));
    else
        Call(ctx, base, effect_mark_stopping, effect, 1u);

    // Its sound, at one of its places
    const uint32_t sound = Load32(definition + 68), which = uint32_t(int32_t(int8_t(Load8(definition + 72))));
    if (sound != kNone && which != kNone && (Load32(entry + 4) & 0x80000) == 0 && Load32(entry + 12) == kNone)
    {
        Store32(cursor, Load32(entry + 92 + which * 4));
        if (Call(ctx, base, chain_cursor_next, entry, cursor, 0u) != 0)
        {
            const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLoopingSounds));
            if (handle != kNone)
            {
                // {.., +2 and +3 kinds, +4 (16 bits) bits, +6 (16 bits), +8 how loud, +12 tag, +16, +20 to whom it belongs}
                const uint32_t record = TlsElement(ctx, tls::kLoopingSounds, handle, kSoundBytes);
                Store8(record + 3, 3);
                Store8(record + 2, 3);
                Store16(record + 4, 512);
                StoreFloat(record + 8, Real(kZero));
                Store32(record + 16, kNone);
                Store16(record + 6, 0xFFFF);
                Store32(record + 12, sound);
                Store32(record + 20, effect);
                Store16(record + 4, Load16(record + 4) | 1);
            }
            Store32(entry + 12, handle);
        }
    }
    Store32(kEffectDamageList, 0);
    Store32(entry + 4, Load32(entry + 4) | 0x2000);
    Call(ctx, base, damage_list_apply, damage);
    return ctx.r3.u32;
})

// Makes an effect (an explosion, sparks, dust, smoke from a weapon ..) and begins it. If one of its kind is very close already, that one is
// moved or made stronger.
//   In:  r3 what is wanted {bits (see below), +4 the effect's tag, +8 object or -1, .., +28 .., +32 (16 bits) part of the object, .., +36 ..,
//        +40 places that are known already, or 0, +44 how many, +48 how it moves, +60 .., +64 and +68 two values, +76 and +80 how strong and
//        how large, .., +92 a color or 0, +96 .., +100 the part of the map, +104 a physics body or 0}
//   Out: r3 = the effect's handle, or -1
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820F6DD8, effect_make, {
    enum : uint32_t { kBelongsToObject = 1, kHasValues = 2, kEvenIfNotSeen = 4, kWish8 = 8, kWish16 = 16 };  // bits of the wish
    enum : uint32_t { kUsesBattery = 0x8, kTag40 = 0x40, kRunsAtOnce = 0x100, kMayBeInWater = 0x4000 };      // bits of the effect's tag
    enum : uint32_t  // bits of the effect
    {
        kHasOwnValues = 0x1, kIsOnDeadBody = 0x10, kFirstPerson = 0x80, kEffect200 = 0x200, kEffect400 = 0x400, kEffect8000 = 0x8000,
        kEffect10000 = 0x10000, kEffect20000 = 0x20000, kEffect80000 = 0x80000, kEffect400000 = 0x400000, kIsInWater = 0x800000
    };
    constexpr uint32_t kEffectBytes = 156;  // places in the thread's list
    constexpr uint32_t kUnits = 4099, kBipeds = 1, kWeaponType = 2;                       // kinds of objects
    enum : uint32_t { kCampaign = 1, kMultiplayer = 2 };
    const uint32_t wish = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t tag = Load32(wish + 4), object = Load32(wish + 8);
    if (tag == kNone)
        return kNone;
    const uint32_t objectData = object != kNone ? Data(ctx, object) : 0;
    const uint32_t objectTag = objectData != 0 ? TagData(Load32(objectData)) : 0;
    const double zero = Real(kZero);

    // Some effects of a unit use up the battery of its weapon. If that is empty, there is no effect
    if (object != kNone && (Load32(TagData(tag)) & kUsesBattery) != 0 && objectData != 0 &&
        (ShiftBit(uint32_t(int32_t(int8_t(Load8(objectData + 154))))) & kUnits) != 0)
    {
        const uint32_t unit = Data(ctx, object), slot = uint32_t(int32_t(int8_t(Load8(unit + 602))));
        const uint32_t weapon = slot != kNone ? Load32(unit + (slot + 152) * 4) : kNone;
        if (weapon != kNone)
        {
            const uint32_t weaponTag = TagData(Load32(Data(ctx, weapon)));
            const uint32_t isEmpty = Call(ctx, base, weapon_battery_is_empty, weapon);
            // The campaign may have a value of its own
            double use = 0;
            if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == kCampaign)
                use = Real(weaponTag + 1236);
            if (!(use > zero))
                use = Real(weaponTag + 1232);
            ctx.f1.f64 = use;
            if (use > zero)
                Call(ctx, base, weapon_add_age, weapon);
            if (True(isEmpty))
                return kNone;
        }
    }
    if ((Load32(wish) & kEvenIfNotSeen) == 0 && !True(Call(ctx, base, effect_is_in_view, wish)))
        return kNone;

    // Is there one like it nearby?
    enum : uint32_t { kNotNear = 0, kIsNear = 2 };  // (1 = very close)
    uint32_t overlap = kNotNear, handle = kNone;
    if (Load32(wish + 40) != 0 && Real(TagData(Load32(wish + 4)) + 8) > zero)
        for (uint32_t other = kNone; (other = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), other)) != kNone;)
        {
            overlap = Call(ctx, base, decal_test_overlap, wish, other);
            if (overlap != kNotNear)
            {
                handle = other;
                break;
            }
        }
    if (overlap == kNotNear)
        handle = Call(ctx, base, effect_begin, wish);
    if (handle == kNone)
        return kNone;

    // {.., +4 bits, +8 tag, .., +16 to +28 values, +32 the part of the map, +36 how it moves, +48 object, .., +65 (byte) which controllers it
    // concerns, +66 (byte) which players see it in their own hands, +67 (byte) the first of those, or -1, +68 .., +76 and +80 how strong and how
    // large, +84 a color, .., +124 the surface with its particles, +128 .., +136 ..}
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, kEffectBytes), definition = TagData(Load32(effect + 8));
    const auto Mark = [&](uint32_t bit, bool isOn)
    { Store32(effect + 4, isOn ? Load32(effect + 4) | bit : Load32(effect + 4) & ~bit); };
    Store32(effect + 136, Load32(wish + 96));
    Store8(effect + 21, 0);
    Store32(effect + 16, Load32(wish + 60));
    StoreFloat(effect + 128, zero);
    Store8(effect + 20, Load8(wish + 35));
    Store32(effect + 32, kNone);
    Mark(kEffect8000, (Load32(wish) & kWish8) != 0);
    Mark(kEffect10000, (Load32(wish) & kWish16) != 0);
    Mark(kEffect80000, (Load32(wish + 36) & 1) != 0);
    if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == kMultiplayer && objectTag != 0)
        Mark(kEffect400, (Load16(objectTag + 2) & 0x2000) != 0);

    if ((Load32(wish) & kBelongsToObject) == 0)
        Copy(effect + 36, wish + 48, 12);
    else
    {
        const uint32_t owner = Load32(wish + 8);
        Store32(effect + 48, owner);
        if (objectData != 0)
        {
            // Which controllers belong to the unit?
            if (const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, owner, kUnits); unit != 0)
                if (const uint32_t player = Load32(unit + 380); player != kNone)
                {
                    Mark(kFirstPerson, true);
                    uint32_t controller = Call(ctx, base, user_first_controller_get, player);
                    while (controller != kNone)
                    {
                        Store8(effect + 65, Load8(effect + 65) | ShiftBit(controller));
                        controller = Call(ctx, base, player_next_user_get, player, controller);
                    }
                }
            if (Load8(objectData + 154) == kWeaponType)
            {
                // Which players hold this weapon in first person?
                constexpr uint32_t kDisplayBytes = 9264, kHandBytes = 4540;
                Mark(kFirstPerson, true);
                const uint32_t held = Load32(effect + 48);
                uint32_t user = Call(ctx, base, first_person_find_player, held);
                while (user != kNone)
                {
                    Store8(effect + 66, Load8(effect + 66) | ShiftBit(user));
                    uint32_t next = kNone;
                    for (uint32_t other = user + 1; int32_t(other) < 4; ++other)
                    {
                        const uint32_t hands = TlsSlot(ctx, tls::kFirstPersonWeapons) + other * kDisplayBytes + 60;
                        if (Load32(hands) == held || Load32(hands + kHandBytes) == held)
                            next = other;
                    }
                    user = next;
                }
                const uint32_t users = Load8(effect + 66);
                Store8(effect + 67, users == 0 ? 0xFF : uint32_t(std::countr_zero(users)));
            }
        }
    }

    if ((Load32(wish) & kHasValues) != 0)
    {
        Mark(kHasOwnValues, true);
        Store32(effect + 24, Load32(wish + 64));
        Store32(effect + 28, Load32(wish + 68));
    }
    else
    {
        const double large = Real(wish + 80);
        StoreFloat(effect + 76, Real(wish + 76));
        StoreFloat(effect + 80, large);
        Mark(kEffect400000, (Load32(definition) & kTag40) != 0);
    }

    // Is it on a body that has been dead for more than a second?
    constexpr uint32_t kDeadBodiesDiffer = 0x828C29CE;
    if (Load32(effect + 48) != kNone && Load8(kDeadBodiesDiffer) != 0)
        if (const uint32_t body = Call(ctx, base, object_try_and_get_and_verify_type, Load32(effect + 48), kBipeds); body != 0
            && (Load32(body + 276) & 4) != 0)
        {
            const uint32_t time = TlsSlot(ctx, kGameTime), died = Load32(body + 908);
            if (died != kNone && int32_t(uint32_t(int32_t(int16_t(Load16(time + 4)))) + died) < int32_t(Load32(time + 12)))
                Mark(kIsOnDeadBody, true);
        }
    Store32(effect + 68, Load32(wish + 28));
    if (Load32(wish + 28) != kNone)
    {
        Store8(effect + 24, Load8(wish + 64));
        Store8(effect + 28, Load8(wish + 68));
    }

    // Where is it, and in which part of the map?
    Call(ctx, base, effect_update_places, handle, Load32(effect + 48), Load8(effect + 66) != 0 ? 1u : 0u, Load32(wish + 40),
        Load32(wish + 44), uint32_t(int32_t(int16_t(Load16(wish + 32)))), overlap != kNotNear ? 1u : 0u);
    if (Load32(effect + 48) != kNone && (Load32(wish) & kBelongsToObject) != 0)
        Call(ctx, base, object_location_pick_active_cluster, effect);
    else if (Load8(wish + 100) != 255)
        Copy(effect + 32, wish + 100, 4);
    else
        Call(ctx, base, thing_find_map_part, effect);
    if (Load32(effect + 124) != kNone)
    {
        const uint32_t same = Call(ctx, base, effect_geometry_sample_set_from_source, handle, wish);
        Call(ctx, base, effect_send_end, same);
    }
    if ((Load32(definition) & kMayBeInWater) != 0)
    {
        const uint32_t matrix = Call(ctx, base, effect_get_location_matrix, effect, frame.Address(0)), water = frame.Address(64);
        bool isInWater = false;
        if (matrix != 0)
        {
            ctx.f1.f64 = zero;
            Store16(water + 60, 0xFFFF);
            isInWater = True(Call(ctx, base, water_find_at, 1u, matrix + 40, 0u, water));
        }
        Mark(kIsInWater, isInWater);
    }
    if (const uint32_t color = Load32(wish + 92); color != 0)
        Copy(effect + 84, color, 8);
    if (const uint32_t body = Load32(wish + 104); body != 0 && Load32(body) != 1 && Load32(body) != 3)
        Mark(kEffect20000, true);

    if (overlap != kNotNear)
    {
        // It was there already: only make it stronger, and move it
        ctx.f2.f64 = Real(wish + 80);
        ctx.f1.f64 = Real(wish + 76);
        Call(ctx, base, effect_system_set_scales, handle, Load32(wish + 4), 0u, 0u, overlap == kIsNear ? 1u : 0u);
        if (overlap == kIsNear)
            Call(ctx, base, effect_send_begin_and_places, handle);
        return handle;
    }
    // Begin it. Some begin as if a thirtieth of a second had gone by already
    constexpr uint32_t kOneTick = 0x82783120;
    Call(ctx, base, effect_begin_playing, handle);
    ctx.f1.f64 = zero;
    if ((Load32(definition) & kRunsAtOnce) != 0 && (Load32(effect + 4) & (kHasOwnValues | kEffect200)) == 0)
        ctx.f1.f64 = Real(kOneTick);
    Call(ctx, base, effect_update, handle);
    // It may be over already
    return Call(ctx, base, datum_try_and_get, TlsSlot(ctx, tls::kEffects), handle) != 0 ? handle : kNone;
})

// Has the lighting of a cutscene shine on an object: changes the light that it gets, and makes the lights that go with it.
//   In:  r3 object; r4 the name of the marker where the lights are, or 0 for the object's place; r5 the lighting's tag {how many lamps, ..,
//        +12 how many lights that go with it, +16 where, 32 bytes each, .., +24 how bright the light of the level stays}; r6 the matrix of
//        the cutscene
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(822B91E0, cinematic_light_object, {
    // A place in the thread's list {how many lights, then up to 16 {object, light}, .., +136 the light that objects get}
    constexpr uint32_t kMostLights = 16, kObjectLightBytes = 708;
    const uint32_t object = ctx.r3.u32, marker = ctx.r4.u32, tag = ctx.r5.u32, matrix = ctx.r6.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t place = frame.Address(0), found = frame.Address(16);  // {.., +96 the marker's place}
    const uint32_t lights = TlsSlot(ctx, tls::kCinematicLights), definition = TagData(tag);

    // Does it change the light at all?
    if (int32_t(Load32(definition)) > 0 || Real(definition + 24) != Real(kOne))
        if (const uint32_t which = Call(ctx, base, object_light_find_or_add, lights, object, 1u); which != kNone)
            Call(ctx, base, cinematic_lighting_rebuild_all, lights + 136 + which * kObjectLightBytes, tag, matrix);

    // Where is the object, or its marker?
    if (marker != 0 && int16_t(Call(ctx, base, object_markers_get, object, marker, found, 1u, 0u)) > 0)
        Copy(place, found + 96, 12);
    else
        Copy(place, Load32(TlsElement(ctx, tls::kObjects, object, 16) + 12) + 32, 12);

    // Make the lights. Each needs an entry in the list: a free one, or a new one at the end
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 12)); ++i)
    {
        const uint32_t light = Load32(definition + 16) + i * 32;
        const uint32_t count = Load32(lights);
        uint32_t free = 0;
        while (int32_t(free) < int32_t(count) && Load32(lights + 8 + free * 8) != kNone)
            ++free;
        if (int32_t(free) >= int32_t(count))
        {
            if (int32_t(count) >= int32_t(kMostLights))
                continue;
            free = count;
            Store32(lights + 4 + free * 8, object);
            Store32(lights + 8 + free * 8, kNone);
            Store32(lights, count + 1);
        }
        else
            Store32(lights + 4 + free * 8, object);
        const uint32_t handle = Call(ctx, base, cinematic_light_new_for_object, light, place, matrix, object, marker);
        Store32(lights + 8 + free * 8, handle);
    }
    return ctx.r3.u32;
})

// The menus' work in each picture: what the console tells, the windows and the messages, joining other games, and what the main menu does
// by itself.
//   In:  f1 how many seconds have gone by since the last time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82088FA0, user_interface_update, {
    // {.., +8 the menus' time in milliseconds, +12 when a button was pressed last, .., +36 shaking of the controllers, .., +60 when the main
    // menu was there last, .., +8772 when it was decided to leave the game, or -1, +8776 how many players there were, +8780 (byte) the
    // message was shown}
    constexpr uint32_t kMustExit = 0x828C484F;                       // (byte) the program is to end
    constexpr uint32_t kUserBytes = 2512;
    constexpr uint32_t kButtonPressed = kMenuMessages + 204;
    constexpr uint32_t kMilliseconds = 0x820336F0;  // 1000, and "..\\interface\\user_interface.cpp"
    enum : uint32_t { kCampaign = 1, kMainMenu = 3 };                // what is being played
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    atomics::Barrier();
    atomics::Add(base, kMenuState + 8, ppc::Fctiwz(Single(ctx.f1.f64 * Real(kMilliseconds))));
    const uint32_t now = Load32(kMenuState + 8);
    atomics::Barrier();
    const uint32_t players = uint32_t(int32_t(int16_t(Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180))));
    const bool hasChanged = players != Load32(kMenuState + 8776);
    Store32(kMenuState + 8776, players);
    if (Load8(kMustExit) != 0)
        Call(ctx, base, game_stop_for_bad_disc);

    // Is a map there, and not just being prepared?
    const auto Game = [&] { return TlsSlot(ctx, tls::kGameGlobals); };
    if (const uint32_t game = Game(); game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0)
    {
        Call(ctx, base, network_measure_and_send);
        Call(ctx, base, render_thread_copy_states);
        Call(ctx, base, console_notifications_handle);
        Call(ctx, base, loading_screen_update);
        // Close the windows of players who aren't there any more
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t user = kConsoleUsers + i * kUserBytes;
            const bool isThere = True(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & 4) != 0;
            if (!isThere && !True(Call(ctx, base, game_end_should_start, 0u)))
                Call(ctx, base, screen_close_current, i);
        }
        Call(ctx, base, menus_update, kMenus, now);
        Call(ctx, base, alert_boxes_update, kPlayerMessages);
        // The main menu opens the lobby that was wished for
        if (Load32(kLobbyChoices + 12) != kNone && True(Call(ctx, base, game_in_progress)) && Load32(Game() + 16) == kMainMenu)
        {
            Call(ctx, base, lobby_choose_first_settings, kLobbyChoices, kLobbyChoices + 12);
            Store32(kLobbyChoices + 12, kNone);
        }
        Call(ctx, base, pending_join_update);
        Call(ctx, base, sign_in_messages_update);
        Call(ctx, base, join_failure_show);
        Call(ctx, base, network_menu_update);
        Call(ctx, base, typed_names_update);
        // After a while without a button, the menu shows a film
        if (Load8(kButtonPressed) != 0)
        {
            const uint32_t time = Load32(kMenuState + 8);
            atomics::Barrier();
            atomics::Exchange(base, kMenuState + 12, time);
        }
        if (True(Call(ctx, base, loading_wait_is_over)))
            Call(ctx, base, menu_begin_waiting_film);
        Call(ctx, base, rumble_update_enabled, kMenuState + 36);
        if (Load32(Game() + 16) == kMainMenu)
        {
            atomics::Barrier();
            atomics::Exchange(base, kMenuState + 60, now);
        }

        // One message, once: in the campaign, or in the main menu without a running session
        bool isRightPlace = Load32(Game() + 16) == kCampaign;
        if (Load32(Game() + 16) == kMainMenu)
        {
            if (hasChanged)
                Call(ctx, base, console_messages_choose_place);
            isRightPlace = True(Call(ctx, base, session_is_active)) && Call(ctx, base, network_session_get_mode) == 0;
        }
        if (isRightPlace && Load8(kMenuState + 8780) == 0 && True(Call(ctx, base, user_plays_own_music)))
        {
            constexpr uint32_t kEverybody = 255;
            Call(ctx, base, player_message_show, kPlayerMessages, alerts::kCustomMusicInCampaign, 0u, 0u, kEverybody, 0u, 1u);
            Store8(kMenuState + 8780, 1);
        }
    }

    // Leave the game two seconds after that was decided
    if (Load32(kMenuState + 8772) != kNone)
        if (const uint32_t time = Call(ctx, base, system_milliseconds); time > Load32(kMenuState + 8772) + 2000)
        {
            if (Load8(kHasStorage) != 0)
                Call(ctx, base, XFlushUtilityDrive);
            Call(ctx, base, graphics_chip_take);
            Call(ctx, base, XLaunchNewImage, 0u, 0u);
        }
    return ctx.r3.u32;
})
