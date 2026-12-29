// Commands of the level scripts for bodies, vehicles, scenery that moves, and devices such as doors.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "game/game_state_layout.h"
#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/motor_names.h"

H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(8211FC98, unit_set_emotion);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(8228FFA0, unit_set_emotion_by_name);
H3_GAME_FUNCTION(82328558, unit_add_equipment);
H3_GAME_FUNCTION(8232DAE0, object_begin_disappearing);
H3_GAME_FUNCTION(8232DB50, unit_fade_restart);
H3_GAME_FUNCTION(823542A0, vehicle_auto_turret);
H3_GAME_FUNCTION(82354338, vehicle_hover);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82354FD8, object_animation_get_times);  // unit_get_custom_animation_time
H3_GAME_FUNCTION(823588C0, device_set_power);
H3_GAME_FUNCTION(82358938, device_group_set);
H3_GAME_FUNCTION(82358AE8, device_set_position_immediate);
H3_GAME_FUNCTION(82358BA8, device_group_set_immediate);
H3_GAME_FUNCTION(82358D88, device_group_change_only_once_more_set);
H3_GAME_FUNCTION(82359438, movement_plan_make);
H3_GAME_FUNCTION(823598C8, device_set_position_track);
H3_GAME_FUNCTION(82359EE8, device_set_overlay_track);
H3_GAME_FUNCTION(8235A958, unit_set_maximum_vitality);
H3_GAME_FUNCTION(8235A9C0, units_set_maximum_vitality);
H3_GAME_FUNCTION(8235AAE8, unit_set_current_vitality);
H3_GAME_FUNCTION(8235AC18, units_set_current_vitality);
H3_GAME_FUNCTION(8235AD08, unit_impervious);
H3_GAME_FUNCTION(8235AE78, unit_doesnt_drop_items);
H3_GAME_FUNCTION(8235AF70, unit_limit_lipsync_to_mouth_only);
H3_GAME_FUNCTION(8235B010, custom_animation_list);
H3_GAME_FUNCTION(8235B478, unit_enter_vehicle);
H3_GAME_FUNCTION(8235B5E8, unit_exit_vehicle);
H3_GAME_FUNCTION(8235B870, vehicle_load_magic);
H3_GAME_FUNCTION(8235BAE0, magic_melee_attack);
H3_GAME_FUNCTION(8235BBB0, custom_animation);
H3_GAME_FUNCTION(8235BC40, custom_animation_relative);
H3_GAME_FUNCTION(8235BE58, unit_play_random_ping);
H3_GAME_FUNCTION(823610A0, scenery_animation_idle);
H3_GAME_FUNCTION(82361150, scenery_get_animation_time);
H3_GAME_FUNCTION(82361278, scenery_animation_begin);  // scenery_animation_idle_helper
H3_GAME_FUNCTION(82361C88, unit_seek_animation);
H3_GAME_FUNCTION(82477C88, unit_is_playing_custom_first_person_animation);
H3_GAME_FUNCTION(82477CE8, unit_stop_first_person_custom_animation);
H3_GAME_FUNCTION(82478078, unit_start_first_person_custom_animation);

namespace
{
    namespace actions = h3::native::actions;
    using namespace h3::native::scripts;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // Where the addresses of some of the game's tables are
}

// Plays an animation on a scenery object.
// In scripts: "scenery_animation_start".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name}
H3_REPLACE_INT(822C0A78, hs_scenery_animation_start, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 0u, kNone, 1u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object again and again.
// In scripts: "scenery_animation_start_loop".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name}
H3_REPLACE_INT(822C0B00, hs_scenery_animation_start_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 0u, kNone, 1u, 1u);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object, as seen from another object.
// In scripts: "scenery_animation_start_relative".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name, +12 an object}
H3_REPLACE_INT(822C0B88, hs_scenery_animation_start_relative, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 0u, Load32(arguments + 12),
        1u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object again and again, as seen from another object.
// In scripts: "scenery_animation_start_relative_loop".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name, +12 an object}
H3_REPLACE_INT(822C0C10, hs_scenery_animation_start_relative_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 0u, Load32(arguments + 12),
        1u, 1u);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object from this frame on.
// In scripts: "scenery_animation_start_at_frame".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name, +12 a number}
H3_REPLACE_INT(822C0C98, hs_scenery_animation_start_at_frame, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), kNone, 1u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object from this frame on, as seen from another object.
// In scripts: "scenery_animation_start_relative_at_frame".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name, +12 an object, +16 a number}
H3_REPLACE_INT(822C0D20, hs_scenery_animation_start_relative_at_frame, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 16)), Load32(arguments + 12), 1u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Ends the animation of a scenery object.
// In scripts: "scenery_animation_idle".
//   The script gives: {a scenery object}
H3_REPLACE_INT(822C0DA8, hs_scenery_animation_idle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_idle, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// How many ticks does the animation of a scenery object still play?
// In scripts: "scenery_get_animation_time".
//   The script gives: {a scenery object}
//   The script gets: a number
H3_REPLACE_INT(822C0E18, hs_scenery_get_animation_time, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t animationTime = Call(ctx, base, scenery_get_animation_time, Load32(arguments));
    return Answer(ctx, base, thread, ShortAsWord(animationTime));
})

// Lets somebody's eyes blink, or not.
// In scripts: "unit_can_blink".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C0E90, hs_unit_can_blink, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 0x20000 at +372 means "doesn't blink", so it is set when the script says no
        if (Load8(arguments + 4) == 0)
        {
            Store32(data + 372, oldBits | 0x20000);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xFFFDFFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Makes somebody nearly invisible or visible again, over some seconds.
// In scripts: "unit_set_active_camo".
//   The script gives: {a character or vehicle, +4 yes or no, +8 a fraction}
H3_REPLACE_INT(822C0F40, hs_unit_set_active_camo, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    // How long the change takes
    const double seconds = Real(arguments + 8);
    if (unit != kNone)
    {
        // Two functions of the unit: one begins it, the other ends it; both get how many seconds it takes
        if (Load8(arguments + 4) != 0)
        {
            ctx.f1.f64 = seconds;
            Call(ctx, base, object_begin_disappearing, unit, 0u, 0u);
            return Answer(ctx, base, thread, 0);
        }
        ctx.f1.f64 = seconds;
        Call(ctx, base, unit_fade_restart, unit);
    }
    return Answer(ctx, base, thread, 0);
})

// Opens something that can open, such as a vehicle's door.
// In scripts: "unit_open".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C0FD8, hs_unit_open, {
    constexpr uint32_t kOpen = 18, kActionBytes = 52;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    if (const uint32_t unit = Load32(arguments); unit != kNone)
    {
        // An empty message with only its kind
        const uint32_t action = frame.Address(0);
        SetToZero(action, kActionBytes);
        Store32(action, kOpen);
        Call(ctx, base, object_submit_action, unit, action);
    }
    return Answer(ctx, base, thread, 0);
})

// Closes something that can open, such as a vehicle's door.
// In scripts: "unit_close".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C10A0, hs_unit_close, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
        Call(ctx, base, unit_begin_plain_task, unit, actions::kClose);
    return Answer(ctx, base, thread, 0);
})

// Kills somebody.
// In scripts: "unit_kill".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C1118, hs_unit_kill, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        Store32(data + 276, Load32(data + 276) | 64);
        Call(ctx, base, object_wake, unit);
    }
    return Answer(ctx, base, thread, 0);
})

// Kills somebody without a sound.
// In scripts: "unit_kill_silent".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C11B8, hs_unit_kill_silent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        Store32(data + 276, Load32(data + 276) | 128);
        Call(ctx, base, object_wake, unit);
    }
    return Answer(ctx, base, thread, 0);
})

// Is something still coming out of this one, such as a dropship that lets out its passengers?
// In scripts: "unit_is_emitting".
//   The script gives: {a character or vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C1258, hs_unit_is_emitting, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kIsDead = 1 << 2;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const bool isAlive = unit != kNone && (Load32(Data(ctx, unit) + 276) & kIsDead) == 0;
    return Answer(ctx, base, thread, FlagAsWord(isAlive ? Call(ctx, base, unit_does_action, unit, actions::kEmitAi) : 0));
})

// How many ticks does the animation that a script has begun still play?
// In scripts: "unit_get_custom_animation_time".
//   The script gives: {a character or vehicle}
//   The script gets: a number
H3_REPLACE_INT(822C1310, hs_unit_get_custom_animation_time, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kTicksPerSecond = 0x8202AF7C;                 // 30, for scripts
    constexpr uint32_t kIsPlaying = 64, kPlaysForScript = 182;  // a bit, and one of the states of the animations
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments), number = frame.Address(4);
    double secondsLeft = Real(kZero);
    if (unit != kNone)
    {
        // {.., +336 where the animations are, ..}: {.., +128 (2 bytes) bits, .., +144 the state, ..}
        const uint32_t data = Data(ctx, unit), animations = data + SignedShort(data + 336);
        if ((Load16(animations + 128) & kIsPlaying) != 0 && Load32(animations + 144) == kPlaysForScript)
        {
            // Gives how much was played, and puts how long it is into the number
            Call(ctx, base, object_animation_get_times, unit, number);
            secondsLeft = Single(Real(number) - ctx.f1.f64);
        }
    }
    // In ticks, rounded. Two less, so that the script goes on just before the end
    Store32(number, uint32_t(ppc::Fctiwz(Single(secondsLeft * Real(kTicksPerSecond) + Real(kHalf)))));
    const int32_t ticksLeft = int32_t(Load32(number) - 2);
    return Answer(ctx, base, thread, ShortAsWord(ticksLeft > 0 ? uint32_t(ticksLeft) : 0));
})

// Ends the animation that a script has begun on somebody.
// In scripts: "unit_stop_custom_animation".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C1428, hs_unit_stop_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
        Call(ctx, base, unit_begin_plain_task, unit, actions::kStopCustomAnimation);
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on somebody.
// In scripts: "custom_animation".
//   The script gives: {a character or vehicle, +4 a set of animations, +8 a name, +12 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C14A0, hs_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, custom_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load8(arguments + 12)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Plays an animation on somebody, as seen from another object.
// In scripts: "custom_animation_relative".
//   The script gives: {a character or vehicle, +4 a set of animations, +8 a name, +12 yes or no, +16 an object}
//   The script gets: yes or no
H3_REPLACE_INT(822C1618, hs_custom_animation_relative, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, custom_animation_relative, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load8(arguments + 12)), Load32(arguments + 16));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Plays an animation on all of a list.
// In scripts: "custom_animation_list".
//   The script gives: {a list of objects, +4 a set of animations, +8 a name, +12 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C1790, hs_custom_animation_list, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, custom_animation_list, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load8(arguments + 12)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Lets somebody play an animation from this frame on.
// In scripts: "unit_custom_animation_at_frame".
//   The script gives: {a character or vehicle, +4 a set of animations, +8 a name, +12 yes or no, +16 a number}
//   The script gets: yes or no
H3_REPLACE_INT(822C1818, hs_unit_custom_animation_at_frame, {
    constexpr uint32_t kSecondsPerFrame = 0x8202AED4;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t frameNumber = Load16(arguments + 16);
    // Begins the animation. It says no if there is no such animation, for example
    const uint32_t isPlaying = Call(ctx, base, custom_animation, unit, Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load8(arguments + 12)));
    uint32_t yes = 0;
    if (True(isPlaying))
    {
        // The frame's number / 30: the animations are made for 30 pictures per second. Jumps to this time
        ctx.f1.f64 = Single(Single(double(int16_t(frameNumber))) * Real(kSecondsPerFrame));
        Call(ctx, base, unit_seek_animation, unit);
        yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Lets somebody play an animation from this frame on, at a place that is given by an object.
// In scripts: "unit_custom_animation_relative_at_frame".
//   The script gives: {a character or vehicle, +4 a set of animations, +8 a name, +12 a name, +16 yes or no, +20 a number}
//   The script gets: yes or no
H3_REPLACE_INT(822C18D0, hs_unit_custom_animation_relative_at_frame, {
    constexpr uint32_t kSecondsPerFrame = 0x8202AED4;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t frameNumber = Load16(arguments + 20);
    // Begins the animation. It says no if there is no such animation, for example
    const uint32_t isPlaying = Call(ctx, base, custom_animation_relative, unit, Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load8(arguments + 16)), Load32(arguments + 12));
    uint32_t yes = 0;
    if (True(isPlaying))
    {
        // The frame's number / 30: the animations are made for 30 pictures per second. Jumps to this time
        ctx.f1.f64 = Single(Single(double(int16_t(frameNumber))) * Real(kSecondsPerFrame));
        Call(ctx, base, unit_seek_animation, unit);
        yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Does somebody still play the animation that a script has begun?
// In scripts: "unit_is_playing_custom_animation".
//   The script gives: {a character or vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C1990, hs_unit_is_playing_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    return Answer(ctx, base, thread, FlagAsWord(unit != kNone ? Call(ctx, base, unit_does_action, unit, actions::kCustomAnimation) : 0));
})

// Somebody moves as if a player controlled them, or not.
// In scripts: "unit_set_actively_controlled".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C1B88, hs_unit_set_actively_controlled, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 2 at +372
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 372, oldBits | 2);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xFFFFFFFD);
    }
    return Answer(ctx, base, thread, 0);
})

// Gives the number of somebody's team.
// In scripts: "unit_get_team_index".
//   The script gives: {a character or vehicle}
//   The script gets: a number
H3_REPLACE_INT(822C1C38, hs_unit_get_team_index, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 4099u);
    // +376 is the team
    const uint32_t team = unit != 0 ? Load32(unit + 376) : kNone;
    return Answer(ctx, base, thread, ShortAsWord(team));
})

// Somebody may aim without turning the body, or not.
// In scripts: "unit_aim_without_turning".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C1CC8, hs_unit_aim_without_turning, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 2048 at +372
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 372, oldBits | 2048);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xFFFFF7FF);
    }
    return Answer(ctx, base, thread, 0);
})

// Players may get into this vehicle, or not.
// In scripts: "unit_set_enterable_by_player".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C1D78, hs_unit_set_enterable_by_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 4096 at +372 means "not for players", so it is set when the script says no
        if (Load8(arguments + 4) == 0)
        {
            Store32(data + 372, oldBits | 4096);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xFFFFEFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// May players get into this vehicle?
// In scripts: "unit_get_enterable_by_player".
//   The script gives: {a character or vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C1E28, hs_unit_get_enterable_by_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t chosen = unit != kNone ? (Load32(Data(ctx, unit) + 372) >> 12) & 1 : 1;
    return Answer(ctx, base, thread, FlagAsWord(chosen));
})

// Only the players' team can hurt somebody, or everybody again.
// In scripts: "unit_only_takes_damage_from_players_team".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C1ED0, hs_unit_only_takes_damage_from_players_team, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 0x20000000 at +372
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 372, oldBits | 0x20000000);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xDFFFFFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Puts somebody into a seat of a vehicle.
// In scripts: "unit_enter_vehicle".
//   The script gives: {a character or vehicle, +4 a vehicle, +8 a name}
H3_REPLACE_INT(822C1F80, hs_unit_enter_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_enter_vehicle, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Somebody isn't hurt by falling, or is again.
// In scripts: "unit_falling_damage_disable".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C1FF8, hs_unit_falling_damage_disable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        const uint32_t oldBits = Load32(data + 372);
        // Bit 512 at +372
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 372, oldBits | 512);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 372, oldBits & 0xFFFFFDFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets somebody climb onto a vehicle and throw out whoever sits there.
// In scripts: "unit_board_vehicle".
//   The script gives: {a character or vehicle, +4 a name}
H3_REPLACE_INT(822C2248, hs_unit_board_vehicle, {
    constexpr uint32_t kSeatBytes = 228;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments), name = Load32(arguments + 4);
    // What it hangs on (+16) has to be a vehicle (kind 1), and must have a seat with this name
    const auto HasSeat = [&]
    {
        const uint32_t vehicle = Load32(Data(ctx, unit) + 16);
        if (vehicle == kNone || Load8(Data(ctx, vehicle) + 154) != 1)
            return false;
        // The seats: +672 how many, +676 where, the name at +4
        const uint32_t definition = TagData(Load32(Data(ctx, vehicle))), seats = Load32(definition + 672);
        for (uint32_t i = 0; int32_t(i) < int32_t(seats); ++i)
        {
            if (name == Load32(Load32(definition + 676) + i * kSeatBytes + 4))
                return true;
        }
        return false;
    };
    // The task "climb over to there"
    if (name != 0 && unit != kNone && HasSeat())
        Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleBoard);
    return Answer(ctx, base, thread, 0);
})

// Gives somebody's face an expression, by its number.
// In scripts: "unit_set_emotion".
//   The script gives: {a character or vehicle, +4 a number, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822C2360, hs_unit_set_emotion, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        // How strong the expression is, and how many seconds the change takes
        ctx.f1.f64 = Real(arguments + 8);
        ctx.f2.f64 = Real(arguments + 12);
        Call(ctx, base, unit_set_emotion, unit, Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Gives somebody's face an expression, by its name.
// In scripts: "unit_set_emotion_by_name".
//   The script gives: {a character or vehicle, +4 a name, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822C23E8, hs_unit_set_emotion_by_name, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        // The two fractions: how strong the expression is, and how many seconds the change takes
        const uint32_t data = Data(ctx, unit);
        ctx.f1.f64 = Real(arguments + 8);
        ctx.f2.f64 = Real(arguments + 12);
        Call(ctx, base, unit_set_emotion_by_name, SignedShort(data + 336) + data, Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Turns the light on somebody's helmet on or off.
// In scripts: "unit_set_integrated_flashlight".
//   The script gives: {a character or vehicle, +4 yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822C2490, hs_unit_set_integrated_flashlight, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t data = Data(ctx, Load32(arguments));
    // Can't be turned on while one of two things that it needs is missing (255 in +577 or +578)
    const uint32_t turnOn = flag != 0 && (Load8(data + 577) == 255 || Load8(data + 578) == 255) ? 0 : flag;
    const uint32_t oldBits = Load32(data + 372);
    // Bit 0x800000 at +372: the light is on
    if (True(turnOn))
    {
        Store32(data + 372, oldBits | 0x800000);
        return Answer(ctx, base, thread, 0);
    }
    Store32(data + 372, oldBits & 0xFF7FFFFF);
    return Answer(ctx, base, thread, 0);
})

// Turns on somebody's special way of seeing, or off.
// In scripts: "unit_enable_vision_mode".
//   The script gives: {a character or vehicle, +4 yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822C2560, hs_unit_enable_vision_mode, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // Which weapon it holds: +602 says in which of its places, the places begin at +608 (152 words)
        const uint32_t slot = Load8(data + 602);
        const uint32_t weapon = Signed8(slot) != kNone ? Load32(((Signed8(slot) + 152) << 2) + data) : kNone;
        const uint32_t oldBits = Load32(data + 372);
        // Bit 0x8000000 at +372
        const uint32_t newBits = flag != 0 ? oldBits | 0x8000000 : oldBits & 0xF7FFFFFF;
        Store32(data + 372, newBits);
        if (weapon != kNone)
        {
            const uint32_t weaponData = Data(ctx, weapon);
            // The weapon has to follow at once: its own switch (bit 16) off, how far it is (+416) at the end or at the beginning
            Store16(weaponData + 372, uint32_t(Load16(weaponData + 372)) & 0xFFEF);
            double howFar = 0;
            if (flag != 0)
                howFar = Real(kOne);
            else
                howFar = Real(kZero);
            StoreFloat(weaponData + 416, howFar);
            Call(ctx, base, object_wake, weapon);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// The camera stays close behind somebody, or not.
// In scripts: "unit_set_prefer_tight_camera_track".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C2860, hs_unit_set_prefer_tight_camera_track, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Only if it is a unit: a character, a vehicle or a giant (4099: one bit for each of these kinds)
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 4099u);
    if (unit != 0)
    {
        // Bit 0x10000 at +372: the camera stays close
        const uint32_t oldBits = Load32(unit + 372);
        if (Load8(arguments + 4) != 0)
        {
            Store32(unit + 372, oldBits | 0x10000);
            return Answer(ctx, base, thread, 0);
        }
        Store32(unit + 372, oldBits & 0xFFFEFFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets somebody get out of the vehicle.
// In scripts: "unit_exit_vehicle".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822C2900, hs_unit_exit_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_exit_vehicle, Load32(arguments), 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets somebody get out of the vehicle.
// In scripts: "unit_exit_vehicle".
//   The script gives: {a character or vehicle, +4 a number}
H3_REPLACE_INT(822C2970, hs_unit_exit_vehicle_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_exit_vehicle, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Sets how much health and shield somebody can have.
// In scripts: "unit_set_maximum_vitality".
//   The script gives: {a character or vehicle, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C29E0, hs_unit_set_maximum_vitality, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, unit_set_maximum_vitality, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Sets how much health and shield all of a list can have.
// In scripts: "units_set_maximum_vitality".
//   The script gives: {a list of objects, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C2A58, hs_units_set_maximum_vitality, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, units_set_maximum_vitality, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Sets how much health and shield somebody has now.
// In scripts: "unit_set_current_vitality".
//   The script gives: {a character or vehicle, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C2AD0, hs_unit_set_current_vitality, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, unit_set_current_vitality, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Sets how much health and shield all of a list have now.
// In scripts: "units_set_current_vitality".
//   The script gives: {a list of objects, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C2B48, hs_units_set_current_vitality, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, units_set_current_vitality, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Puts characters into the seats of a vehicle at once.
// In scripts: "vehicle_load_magic".
//   The script gives: {an object, +4 a seat, +8 a list of objects}
//   The script gets: a number
H3_REPLACE_INT(822C2BC0, hs_vehicle_load_magic, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vehicle_load_magic, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Chooses the set of animations that somebody uses.
// In scripts: "unit_set_animation_mode".
//   The script gives: {a character or vehicle, +4 a name}
H3_REPLACE_INT(822C2D58, hs_unit_set_animation_mode, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        Store32(SignedShort(data + 1018) + data + 48, Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Lets the player strike without a button.
// In scripts: "magic_melee_attack".
H3_REPLACE_INT(822C2DF8, hs_magic_melee_attack, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, magic_melee_attack);
    return Answer(ctx, base, thread, 0);
})

// Gives a list of all who sit in a vehicle.
// In scripts: "vehicle_riders".
//   The script gives: {a character or vehicle}
//   The script gets: a list of objects
H3_REPLACE_INT(822C2E30, hs_vehicle_riders, {
    constexpr uint32_t kCharacters = 0x1003;  // kinds of objects, one bit each
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit == kNone)
        return Answer(ctx, base, thread, kNone);
    const uint32_t data = Data(ctx, unit), list = Call(ctx, base, object_list_new);
    if (list != kNone)
    {
        // What hangs on the vehicle: the first at +12, each next one at +8. Riders are characters with a seat (+582)
        for (uint32_t part = Load32(data + 12); part != kNone;)
        {
            const uint32_t partData = Data(ctx, part);
            if ((ShiftBit(Signed8(Load8(partData + 154))) & kCharacters) != 0 && Load16(partData + 582) != 0xFFFF)
                Call(ctx, base, object_list_link_new, list, part);
            part = Load32(partData + 8);
        }
    }
    return Answer(ctx, base, thread, list);
})

// Gives the driver of a vehicle.
// In scripts: "vehicle_driver".
//   The script gives: {a character or vehicle}
//   The script gets: a character or vehicle
H3_REPLACE_INT(822C2F20, hs_vehicle_driver, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 4099u);
    // +664 is who drives
    const uint32_t driver = unit != 0 ? Load32(unit + 664) : kNone;
    return Answer(ctx, base, thread, driver);
})

// Gives the one at a vehicle's gun.
// In scripts: "vehicle_gunner".
//   The script gives: {a character or vehicle}
//   The script gets: a character or vehicle
H3_REPLACE_INT(822C2FA0, hs_vehicle_gunner, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 4099u);
    // +668 is who shoots
    const uint32_t gunner = unit != 0 ? Load32(unit + 668) : kNone;
    return Answer(ctx, base, thread, gunner);
})

// How many grenades does somebody have?
// In scripts: "unit_get_total_grenade_count".
//   The script gives: {a character or vehicle}
//   The script gets: a number
H3_REPLACE_INT(822C3020, hs_unit_get_total_grenade_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 4099u);
    // One byte for each of the four kinds of grenades, from +652 on. The original adds them as 16-bit numbers
    const uint32_t count = unit != 0
        ? Signed16(Signed8(Load8(unit + 655)) + Signed8(Load8(unit + 654)) + Signed8(Load8(unit + 653))
        + Signed8(Load8(unit + 652))) : 0;
    return Answer(ctx, base, thread, ShortAsWord(count));
})

// Does somebody carry any equipment?
// In scripts: "unit_has_any_equipment".
//   The script gives: {a character or vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C3270, hs_unit_has_any_equipment, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    const uint32_t yes = unit == kNone || Load32(Data(ctx, unit) + 640) == kNone ? 0u : 1u;
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Does somebody carry this equipment?
// In scripts: "unit_has_equipment".
//   The script gives: {a character or vehicle, +4 an object definition}
//   The script gets: yes or no
H3_REPLACE_INT(822C3320, hs_unit_has_equipment, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments), definition = Load32(arguments + 4);
    const auto HasIt = [&] {
        if (unit == kNone || definition == kNone)
            return false;
        // {.., +640 the equipment that it carries, ..}. The first word of an object is its definition
        const uint32_t equipment = Load32(Data(ctx, unit) + 640);
        return equipment != kNone && Load32(Data(ctx, equipment)) == definition;
    };
    return Answer(ctx, base, thread, FlagAsWord(HasIt()));
})

// Lets somebody do task 46 if the weapon in their hands is of a certain kind (bit 13 in the weapon's definition). The script's name says that
// it would write down what they do.
// In scripts: "unit_spew_action".
//   The script gives: {a character or vehicle}
// (name unconfirmed)
H3_REPLACE_INT(822C3600, hs_unit_spew_action, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t data = Data(ctx, unit);
        // Which weapon it holds: +602 says in which of its places, the places begin at +608 (152 words)
        const uint32_t slot = Load8(data + 602);
        if (Signed8(slot) != kNone)
        {
            const uint32_t weapon = Load32(((Signed8(slot) + 152) << 2) + data);
            if (weapon != kNone && (((Load32(TagData(Load32(Data(ctx, weapon))) + 428)) >> 13) & 1) != 0)
                Call(ctx, base, unit_begin_plain_task, unit, actions::kPrimaryWeaponDrop);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Lets somebody reload the weapon.
// In scripts: "unit_force_reload".
//   The script gives: {a character or vehicle}
// (name unconfirmed)
H3_REPLACE_INT(822C36F0, hs_unit_force_reload, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
        Call(ctx, base, unit_begin_plain_task, unit, actions::kInfectionSpew);
    return Answer(ctx, base, thread, 0);
})

// Those of a list drop nothing when they die.
// In scripts: "unit_doesnt_drop_items".
//   The script gives: {a list of objects}
H3_REPLACE_INT(822C3768, hs_unit_doesnt_drop_items, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_doesnt_drop_items, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Those of a list don't react to hits.
// In scripts: "unit_impervious".
//   The script gives: {a list of objects, +4 yes or no}
H3_REPLACE_INT(822C37D8, hs_unit_impervious, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_impervious, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Somebody hangs in the air and doesn't fall, or does again.
// In scripts: "unit_suspended".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C3848, hs_unit_suspended, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        constexpr uint32_t kHangsInTheAir = 0x80000;
        const uint32_t data = Data(ctx, unit), bits = Load32(data + 372);
        Store32(data + 372, Load8(arguments + 4) != 0 ? bits | kHangsInTheAir : bits & ~kHangsInTheAir);
        // In both cases it stands still at first (+120 is the speed)
        Copy(data + 120, kZeroVector, 12);
    }
    return Answer(ctx, base, thread, 0);
})

// Gives somebody the weapons and grenades of a starting profile.
// In scripts: "unit_add_equipment".
//   The script gives: {a character or vehicle, +4 a starting profile, +8 yes or no, +12 yes or no}
H3_REPLACE_INT(822C3918, hs_unit_add_equipment, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_add_equipment, Load32(arguments), uint32_t(Load16(arguments + 4)), uint32_t(Load8(arguments + 8)),
        uint32_t(Load8(arguments + 12)));
    return Answer(ctx, base, thread, 0);
})

// Lets a weapon shoot by itself, as if somebody held its trigger.
// In scripts: "weapon_hold_trigger".
//   The script gives: {a weapon, +4 a number, +8 yes or no}
H3_REPLACE_INT(822C3990, hs_weapon_hold_trigger, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kTriggers = 540, kTriggerSize = 12, kIsHeld = 128, kTriggerCount = 1104;  // the last one: in the definition of the weapon
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t weapon = Load32(arguments), which = Load32(arguments + 4);
    if (weapon != kNone)
    {
        // Has the weapon so many triggers? One bit holds each of them. The weapon has to wake up to notice it
        const uint32_t data = Data(ctx, weapon), trigger = data + kTriggers + which * kTriggerSize;
        if (int32_t(which) >= 0 && int32_t(which) < int32_t(Load32(TagData(Load32(data)) + kTriggerCount)))
        {
            const uint32_t bits = Load16(trigger + 6);
            Store16(trigger + 6, Load8(arguments + 8) != 0 ? bits | kIsHeld : bits & ~kIsHeld);
            Call(ctx, base, object_wake, weapon);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Turns the light on the Warthog's gun on or off.
// In scripts: "weapon_enable_warthog_chaingun_light".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C3A90, hs_weapon_enable_warthog_chaingun_light, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 586, (uint32_t(Load8(arguments)) == 0 ? 1u : 0u));
    return Answer(ctx, base, thread, 0);
})

// A device such as a door doesn't show that it is locked, or does again.
// In scripts: "device_set_never_appears_locked".
//   The script gives: {a device, +4 yes or no}
H3_REPLACE_INT(822C3B10, hs_device_set_never_appears_locked, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    if (device != kNone)
    {
        // Only devices (kind 7)
        const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, device, 128u);
        if (data != 0)
        {
            const uint32_t oldBits = Load32(data + 552);
            // Bit 16 at +552
            if (Load8(arguments + 4) != 0)
            {
                Store32(data + 552, oldBits | 16);
                return Answer(ctx, base, thread, 0);
            }
            Store32(data + 552, oldBits & 0xFFFFFFEF);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Turns a device on or off, 1 to 0.
// In scripts: "device_set_power".
//   The script gives: {a device, +4 a fraction}
H3_REPLACE_INT(822C3BB8, hs_device_set_power, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, device_set_power, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// How much power does a device have, 0 to 1?
// In scripts: "device_get_power".
//   The script gives: {a device}
//   The script gets: a fraction
H3_REPLACE_INT(822C3C28, hs_device_get_power, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    double amount = Real(kZero);
    if (device != kNone)
        amount = Real(Data(ctx, device) + 360);
    return Answer(ctx, base, thread, RealAsWord(amount));
})

// Lets a device such as a door move to this position, 0 to 1. The answer is whether it can.
// In scripts: "device_set_position".
//   The script gives: {a device, +4 a fraction}
//   The script gets: yes or no
H3_REPLACE_INT(822C3CC8, hs_device_set_position, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    uint32_t canMove = 0;
    if (device != kNone)
    {
        // +368 is the group (a switch in the level) that moves it. The device wakes up in any case
        const uint32_t group = Load32(Data(ctx, device) + 368);
        if (group != kNone)
        {
            // Sets the number of the group. Everything else that belongs to the group moves, too
            ctx.f1.f64 = Real(arguments + 4);
            canMove = Call(ctx, base, device_group_set, device, group);
        }
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, FlagAsWord(canMove));
})

// Puts a device, such as a door, at a position at once.
// In scripts: "device_set_position_immediate".
//   The script gives: {a device, +4 a fraction}
H3_REPLACE_INT(822C3E30, hs_device_set_position_immediate, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, device_set_position_immediate, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Sets the value that a group of devices shares.
// In scripts: "device_group_set".
//   The script gives: {a device, +4 a group of devices, +8 a fraction}
//   The script gets: yes or no
H3_REPLACE_INT(822C3F38, hs_device_group_set, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    const uint32_t result = Call(ctx, base, device_group_set, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Sets the value that a group of devices shares, at once.
// In scripts: "device_group_set_immediate".
//   The script gives: {a group of devices, +4 a fraction}
H3_REPLACE_INT(822C3FB8, hs_device_group_set_immediate, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, device_group_set_immediate, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// A door opens only for those who come from one side, or for all.
// In scripts: "device_one_sided_set".
//   The script gives: {a device, +4 yes or no}
H3_REPLACE_INT(822C4028, hs_device_one_sided_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Only if it is a machine such as a door (kind 7 of the objects, so the bit 128)
    const uint32_t device = Call(ctx, base, object_try_and_get_and_verify_type, Load32(arguments), 128u);
    if (device != 0)
    {
        // Bit 4 at +552: it opens from one side only
        const uint32_t oldBits = Load32(device + 552);
        if (Load8(arguments + 4) != 0)
        {
            Store32(device + 552, oldBits | 4);
            return Answer(ctx, base, thread, 0);
        }
        Store32(device + 552, oldBits & 0xFFFFFFFB);
    }
    return Answer(ctx, base, thread, 0);
})

// A device doesn't react to players, or does again.
// In scripts: "device_ignore_player_set".
//   The script gives: {a device, +4 yes or no}
H3_REPLACE_INT(822C40C8, hs_device_ignore_player_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    // Only devices (kind 7)
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, device, 128u);
    if (data != 0)
    {
        const uint32_t oldBits = Load32(data + 552);
        // Bit 128 at +552; then it has to wake up
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 552, oldBits | 128);
            Call(ctx, base, object_wake, device);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 552, oldBits & 0xFFFFFF7F);
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, 0);
})

// A door opens by itself when somebody comes near, or not.
// In scripts: "device_operates_automatically_set".
//   The script gives: {a device, +4 yes or no}
H3_REPLACE_INT(822C4170, hs_device_operates_automatically_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    // Only devices (kind 7)
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, device, 128u);
    if (data != 0)
    {
        const uint32_t oldBits = Load32(data + 552);
        // Bit 1 at +552 means "not by itself", so it is set when the script says no; then it has to wake up
        if (Load8(arguments + 4) == 0)
        {
            Store32(data + 552, oldBits | 1);
            Call(ctx, base, object_wake, device);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 552, oldBits & ~1u);
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, 0);
})

// A door closes by itself, or stays open.
// In scripts: "device_closes_automatically_set".
//   The script gives: {a device, +4 yes or no}
H3_REPLACE_INT(822C4218, hs_device_closes_automatically_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    // Only devices (kind 7)
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, device, 128u);
    if (data != 0)
    {
        const uint32_t oldBits = Load32(data + 552);
        // Bit 2 at +552 means "stays open", so it is set when the script says no; then it has to wake up
        if (Load8(arguments + 4) == 0)
        {
            Store32(data + 552, oldBits | 2);
            Call(ctx, base, object_wake, device);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 552, oldBits & 0xFFFFFFFD);
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets the value of a group of devices change just one more time.
// In scripts: "device_group_change_only_once_more_set".
//   The script gives: {a group of devices, +4 yes or no}
H3_REPLACE_INT(822C42C0, hs_device_group_change_only_once_more_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, device_group_change_only_once_more_set, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Chooses the animation by which a device moves.
// In scripts: "device_set_position_track".
//   The script gives: {a device, +4 a name, +8 a fraction}
//   The script gets: yes or no
H3_REPLACE_INT(822C4330, hs_device_set_position_track, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    const uint32_t result = Call(ctx, base, device_set_position_track, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Chooses a second animation that a device plays on top of its movement.
// In scripts: "device_set_overlay_track".
//   The script gives: {a device, +4 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C43B0, hs_device_set_overlay_track, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, device_set_overlay_track, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Lets a device move to a position in this many seconds, beginning and ending as softly as is said.
// In scripts: "device_animate_position".
//   The script gives: {a device, +4 a fraction, +8 a fraction, +12 a fraction, +16 a fraction, +20 yes or no}
H3_REPLACE_INT(822C4430, hs_device_animate_position, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments), goesOn = Load8(arguments + 20);
    const double position = Real(arguments + 4), seconds = Real(arguments + 8), easeIn = Real(arguments + 12), easeOut = Real(arguments + 16);
    const uint32_t data = device != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, device, 400u) : 0;
    // {.., +352 bits: 8 it has an animation for its position, 32 the way there is at its end, .., +384 the plan for the way, +388 its speed}
    constexpr uint32_t kHasAnimation = 8, kHasArrived = 32;
    if (data != 0 && (Load32(data + 352) & kHasAnimation) != 0)
    {
        Store32(data + 352, Load32(data + 352) & ~kHasArrived);
        // The script chooses whether it goes on with the speed that it has now, or begins from rest. At the end it always rests
        const double zero = Real(kZero);
        ctx.f1.f64 = position;
        ctx.f2.f64 = seconds;
        ctx.f3.f64 = easeIn;
        ctx.f4.f64 = easeOut;
        ctx.f5.f64 = goesOn != 0 ? Real(data + 388) : zero;
        ctx.f6.f64 = zero;
        Call(ctx, base, movement_plan_make, data + 384);
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets the second animation of a device go to a position in this many seconds, beginning and ending as softly as is said.
// In scripts: "device_animate_overlay".
//   The script gives: {a device, +4 a fraction, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822C4510, hs_device_animate_overlay, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t device = Load32(arguments);
    const double position = Real(arguments + 4), seconds = Real(arguments + 8), easeIn = Real(arguments + 12), easeOut = Real(arguments + 16);
    const uint32_t data = device != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, device, 400u) : 0;
    // {.., +352 bits: 16 it has a second animation, 64 the way there is at its end, .., +416 the plan for the way}
    constexpr uint32_t kHasOverlay = 16, kOverlayHasArrived = 64;
    if (data != 0 && (Load32(data + 352) & kHasOverlay) != 0)
    {
        Store32(data + 352, Load32(data + 352) & ~kOverlayHasArrived);
        // It begins and ends at rest
        const double zero = Real(kZero);
        ctx.f1.f64 = position;
        ctx.f2.f64 = seconds;
        ctx.f3.f64 = easeIn;
        ctx.f4.f64 = easeOut;
        ctx.f5.f64 = zero;
        ctx.f6.f64 = zero;
        Call(ctx, base, movement_plan_make, data + 416);
        Call(ctx, base, object_wake, device);
    }
    return Answer(ctx, base, thread, 0);
})

// Turns a vehicle that has fallen over on its wheels again.
// In scripts: "vehicle_flip".
//   The script gives: {a vehicle}
H3_REPLACE_INT(822C7C00, hs_vehicle_flip, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kActionBytes = 52;
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // An action {which one, +4 who does it: nobody here, .., all else is 0}
    const uint32_t vehicle = Load32(arguments), action = frame.Address(0);
    SetToZero(action, kActionBytes);
    Store32(action, actions::kVehicleFlip);
    Store32(action + 4, kNone);
    Call(ctx, base, object_submit_action, vehicle, action);
    return Answer(ctx, base, thread, 0);
})

// Lets a gun shoot by itself at whoever is in a trigger volume.
// In scripts: "vehicle_auto_turret".
//   The script gives: {a vehicle, +4 a trigger volume, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822D8968, hs_vehicle_auto_turret, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    ctx.f2.f64 = Real(arguments + 12);
    ctx.f3.f64 = Real(arguments + 16);
    Call(ctx, base, vehicle_auto_turret, Load32(arguments), SignedShort(arguments + 4), 0u, 0u, 0u, kNone);
    return Answer(ctx, base, thread, 0);
})

// Lets a flying vehicle stay in the air, or not.
// In scripts: "vehicle_hover".
//   The script gives: {a vehicle, +4 yes or no}
H3_REPLACE_INT(822D89F0, hs_vehicle_hover, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, vehicle_hover, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// How many has a vehicle run over?
// In scripts: "vehicle_count_bipeds_killed".
//   The script gives: {a vehicle}
//   The script gets: a number
H3_REPLACE_INT(822D8A60, hs_vehicle_count_bipeds_killed, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t vehicle = Load32(arguments);
    const uint32_t chosen = vehicle != kNone ? Load32(Data(ctx, vehicle) + 1292) : 0;
    return Answer(ctx, base, thread, chosen);
})

// Turns some effects of the Ghost on or off.
// In scripts: "vehicle_enable_ghost_effects".
//   The script gives: {yes or no}
H3_REPLACE_INT(822DB2A0, hs_vehicle_enable_ghost_effects, {
    constexpr uint32_t kPlace = 0x828C443C;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(kPlace, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets only the mouth move when somebody speaks, or the whole face.
// In scripts: "unit_limit_lipsync_to_mouth_only".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822DD450, hs_unit_limit_lipsync_to_mouth_only, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_limit_lipsync_to_mouth_only, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on the arms that a player sees.
// In scripts: "unit_start_first_person_custom_animation".
//   The script gives: {a character or vehicle, +4 a set of animations, +8 a name, +12 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822DD4C0, hs_unit_start_first_person_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, unit_start_first_person_custom_animation, Load32(arguments), Load32(arguments + 4),
        Load32(arguments + 8), uint32_t(Load8(arguments + 12)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Do the arms that a player sees still play the script's animation?
// In scripts: "unit_is_playing_custom_first_person_animation".
//   The script gives: {a character or vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822DD548, hs_unit_is_playing_custom_first_person_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t isPlayingCustomFirstPersonAn = Call(ctx, base, unit_is_playing_custom_first_person_animation, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(isPlayingCustomFirstPersonAn));
})

// Ends the script's animation on the arms that a player sees.
// In scripts: "unit_stop_first_person_custom_animation".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822DD5C0, hs_unit_stop_first_person_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_stop_first_person_custom_animation, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets somebody flinch.
// In scripts: "unit_play_random_ping".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822DD710, hs_unit_play_random_ping, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_play_random_ping, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Plays an animation on a scenery object again and again, from this frame on.
// In scripts: "scenery_animation_start_at_frame_loop".
//   The script gives: {a scenery object, +4 a set of animations, +8 a name, +12 a number}
H3_REPLACE_INT(822DDBF8, hs_scenery_animation_start_at_frame_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, scenery_animation_begin, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), kNone, 1u, 1u);
    return Answer(ctx, base, thread, 0);
})

// Gives the weapon in somebody's hands.
// In scripts: "unit_get_primary_weapon".
//   The script gives: {a character or vehicle}
//   The script gets: a weapon
H3_REPLACE_INT(822DE228, hs_unit_get_primary_weapon, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t data = Data(ctx, Load32(arguments));
    const uint32_t value = Load8(data + 602);
    const uint32_t chosen = Signed8(value) != kNone ? Load32(((Signed8(value) + 152) << 2) + data) : kNone;
    return Answer(ctx, base, thread, chosen);
})
