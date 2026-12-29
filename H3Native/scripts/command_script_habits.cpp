// Commands to single characters, part 2: where to look and shoot, and what they may do by themselves.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "game_function.h"
#include "scripts/script_commands.h"

H3_GAME_FUNCTION(820B71F8, cs_approach_stop);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(824FD400, scenario_group_reference_is_valid);
H3_GAME_FUNCTION(82512E60, actor_set_firing_target_slot);
H3_GAME_FUNCTION(82512EE0, command_script_order_set);
H3_GAME_FUNCTION(82512F58, cs_aim_player);
H3_GAME_FUNCTION(82513008, cs_look_at_object);  // cs_face_object_helper
H3_GAME_FUNCTION(82513080, command_script_order_start);
H3_GAME_FUNCTION(82513100, cs_face_object);
H3_GAME_FUNCTION(82513170, cs_face_player);
H3_GAME_FUNCTION(825131F0, cs_shoot_object);
H3_GAME_FUNCTION(82513290, cs_shoot_point);
H3_GAME_FUNCTION(82513330, cs_vehicle_speed_instantaneous);
H3_GAME_FUNCTION(82513430, cs_posture_set);
H3_GAME_FUNCTION(82513508, cs_posture_exit);
H3_GAME_FUNCTION(825135B8, cs_teleport);
H3_GAME_FUNCTION(82513820, cs_stop_custom_animation);
H3_GAME_FUNCTION(82513890, cs_melee_direction);
H3_GAME_FUNCTION(82513A30, cs_smash_direction);
H3_GAME_FUNCTION(8254F7D0, actor_set_weapon_raised);

namespace
{
    using namespace h3::native::scripts;
}

// Command to these characters: run to a point as a swarm.
// In scripts: "vs_swarm_to".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a fraction}
H3_REPLACE_INT(822CC148, hs_vs_swarm_to, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript == kNone)
            continue;
        const uint32_t point = Load32(arguments + 8);
        const double fraction = Real(arguments + 12);
        // Is there such a point?
        const uint32_t isPoint = Call(ctx, base, scenario_group_reference_is_valid, point);
        if (True(isPoint))
        {
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 27u, flag);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
        }
        yes = 1;
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: run away from a point as a swarm.
// In scripts: "cs_swarm_from".
//   The script gives: {a point, +4 a fraction}
H3_REPLACE_INT(822CC278, hs_cs_swarm_from, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t threadData = ThreadData(ctx, thread);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(threadData + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments);
            const double fraction = Real(arguments + 4);
            const uint32_t result = Call(ctx, base, cs_point_reference_valid, point);
            if (True(result))
            {
                // Give it one more thing to do
                const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 28u, 1u);
                // {+4 how near counts as "there" (0: the usual), .., +36 where to}
                StoreFloat(command + 4, fraction);
                Store32(command + 36, point);
            }
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: run away from a point as a swarm.
// In scripts: "vs_swarm_from".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a fraction}
H3_REPLACE_INT(822CC358, hs_vs_swarm_from, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript == kNone)
            continue;
        const uint32_t point = Load32(arguments + 8);
        const double fraction = Real(arguments + 12);
        // Is there such a point?
        const uint32_t isPoint = Call(ctx, base, cs_point_reference_valid, point);
        if (True(isPoint))
        {
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 28u, flag);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
        }
        yes = 1;
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: jump.
// In scripts: "vs_jump".
//   The script gives: {characters, +4 yes or no, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822CCA80, hs_vs_jump, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const double second = Real(arguments + 12);
            const double first = Real(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 10u, flag);
            StoreFloat(command + 4, first);
            StoreFloat(command + 8, second);
            yes = 1;
        }
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: jump to a point.
// In scripts: "vs_jump_to_point".
//   The script gives: {characters, +4 yes or no, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822CCC68, hs_vs_jump_to_point, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const double second = Real(arguments + 12);
            const double first = Real(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 11u, flag);
            StoreFloat(command + 4, first);
            StoreFloat(command + 8, second);
            yes = 1;
        }
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: fight in this style.
// In scripts: "cs_set_style".
//   The script gives: {a style}
H3_REPLACE_INT(822CF2A0, hs_cs_set_style, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const uint32_t script = CommandScript(ctx, commandScript);
            Store32(script + 340, Load32(arguments));
            Store8(script + 337, 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fight in this style.
// In scripts: "vs_set_style".
//   The script gives: {characters, +4 a style}
H3_REPLACE_INT(822CF360, hs_vs_set_style, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t script = CommandScript(ctx, commandScript);
            Store32(script + 340, Load32(arguments + 4));
            Store8(script + 337, 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// These characters behave as if a fight were this serious.
// In scripts: "vs_force_combat_status".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822CF4F8, hs_vs_force_combat_status, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t number = SignedShort(arguments + 4);
            if (int32_t(number) >= 0 && int32_t(number) <= 3)
                Store16(CommandScript(ctx, commandScript) + 338, Load16(arguments + 4));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may choose enemies, or not.
// In scripts: "vs_enable_targeting".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CF6B0, hs_vs_enable_targeting, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 331, flag);
            if (flag != 0)
                Store8(script + 332, flag);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may look around, or not.
// In scripts: "vs_enable_looking".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CF850, hs_vs_enable_looking, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 332, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: may move freely, or not.
// In scripts: "cs_enable_moving".
//   The script gives: {yes or no}
H3_REPLACE_INT(822CF928, hs_cs_enable_moving, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 333, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may move freely, or not.
// In scripts: "vs_enable_moving".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CF9E0, hs_vs_enable_moving, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 333, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: may speak freely, or not.
// In scripts: "cs_enable_dialogue".
//   The script gives: {yes or no}
H3_REPLACE_INT(822CFAB8, hs_cs_enable_dialogue, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 334, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may speak freely, or not.
// In scripts: "vs_enable_dialogue".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CFB70, hs_vs_enable_dialogue, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 334, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: keep on with what it does, whatever happens, or not.
// In scripts: "cs_suppress_activity_termination".
//   The script gives: {yes or no}
H3_REPLACE_INT(822CFC48, hs_cs_suppress_activity_termination, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 335, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: keep on with what they do, whatever happens, or not.
// In scripts: "vs_suppress_activity_termination".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CFD00, hs_vs_suppress_activity_termination, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 335, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Nobody but the character that runs this script speaks, or everybody again.
// In scripts: "cs_suppress_dialogue_global".
//   The script gives: {yes or no}
H3_REPLACE_INT(822CFDD8, hs_cs_suppress_dialogue_global, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 336, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Nobody but these characters speaks, or everybody again.
// In scripts: "vs_suppress_dialogue_global".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822CFE90, hs_vs_suppress_dialogue_global, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 336, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: look at a point, or not any more.
// In scripts: "cs_look".
//   The script gives: {yes or no, +4 a point}
H3_REPLACE_INT(822CFF68, hs_cs_look, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments);
            const uint32_t point = Load32(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            // {+288 (byte) on or off, +292 at what: 1 an object, 2 a point, +296 which one}
            Store8(script + 288, flag);
            if (flag != 0)
            {
                Store32(script + 296, point);
                Store16(script + 292, 2);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: look at a point, or not any more.
// In scripts: "vs_look".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822D0038, hs_vs_look, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments + 4);
            const uint32_t point = Load32(arguments + 8);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 288, flag);
            if (flag != 0)
            {
                Store16(script + 292, 2);
                Store32(script + 296, point);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: look at the player, or not any more.
// In scripts: "cs_look_player".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D0110, hs_cs_look_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, actor_set_firing_target_slot, actor, commandScript, uint32_t(Load8(arguments)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: look at the player, or not any more.
// In scripts: "vs_look_player".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D01C0, hs_vs_look_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, actor_set_firing_target_slot, value, commandScript, uint32_t(Load8(arguments + 4)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: look at an object, or not any more.
// In scripts: "cs_look_object".
//   The script gives: {yes or no, +4 an object}
H3_REPLACE_INT(822D0270, hs_cs_look_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments);
            const uint32_t object = Load32(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            // {+288 (byte) on or off, +292 at what: 1 an object, 2 a point, +296 which one}
            Store8(script + 288, flag);
            if (flag != 0)
            {
                Store32(script + 296, object);
                Store16(script + 292, 1);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: look at an object, or not any more.
// In scripts: "vs_look_object".
//   The script gives: {characters, +4 yes or no, +8 an object}
H3_REPLACE_INT(822D0340, hs_vs_look_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments + 4);
            const uint32_t object = Load32(arguments + 8);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 288, flag);
            if (flag != 0)
            {
                Store16(script + 292, 1);
                Store32(script + 296, object);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: aim at a point, or not any more.
// In scripts: "cs_aim".
//   The script gives: {yes or no, +4 a point}
H3_REPLACE_INT(822D0418, hs_cs_aim, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, command_script_order_set, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: aim at a point, or not any more.
// In scripts: "vs_aim".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822D04C8, hs_vs_aim, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, command_script_order_set, value, commandScript, uint32_t(Load8(arguments + 4)), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: aim at the player, or not any more.
// In scripts: "cs_aim_player".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D0580, hs_cs_aim_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_aim_player, actor, commandScript, uint32_t(Load8(arguments)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: aim at the player, or not any more.
// In scripts: "vs_aim_player".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D0630, hs_vs_aim_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_aim_player, value, commandScript, uint32_t(Load8(arguments + 4)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: aim at an object, or not any more.
// In scripts: "cs_aim_object".
//   The script gives: {yes or no, +4 an object}
H3_REPLACE_INT(822D06E0, hs_cs_aim_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_look_at_object, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: aim at an object, or not any more.
// In scripts: "vs_aim_object".
//   The script gives: {characters, +4 yes or no, +8 an object}
H3_REPLACE_INT(822D0790, hs_vs_aim_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_look_at_object, value, commandScript, uint32_t(Load8(arguments + 4)), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: turn to a point, or not any more.
// In scripts: "cs_face".
//   The script gives: {yes or no, +4 a point}
H3_REPLACE_INT(822D0848, hs_cs_face, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, command_script_order_start, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: turn to a point, or not any more.
// In scripts: "vs_face".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822D08F8, hs_vs_face, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, command_script_order_start, value, commandScript, uint32_t(Load8(arguments + 4)), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: turn to the player, or not any more.
// In scripts: "cs_face_player".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D09B0, hs_cs_face_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_face_player, actor, commandScript, uint32_t(Load8(arguments)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: turn to the player, or not any more.
// In scripts: "vs_face_player".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D0A60, hs_vs_face_player, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_face_player, value, commandScript, uint32_t(Load8(arguments + 4)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: turn to an object, or not any more.
// In scripts: "cs_face_object".
//   The script gives: {yes or no, +4 an object}
H3_REPLACE_INT(822D0B10, hs_cs_face_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_face_object, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: turn to an object, or not any more.
// In scripts: "vs_face_object".
//   The script gives: {characters, +4 yes or no, +8 an object}
H3_REPLACE_INT(822D0BC0, hs_vs_face_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t actor = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 1u);
        if (commandScript == kNone)
            continue;
        const uint32_t flag = Load8(arguments + 4);
        Call(ctx, base, cs_look_at_object, actor, commandScript, flag, Load32(arguments + 8));
        // Three marks (bytes) of the script: +303 it turns to something, +300 and +301 belong to it
        if (flag == 0)
        {
            const uint32_t script2 = CommandScript(ctx, commandScript);
            Store8(script2 + 303, 0);
        }
        else
        {
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 303, 1);
            Store8(script + 300, 1);
            Store8(script + 301, 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: may shoot, or not; or shoot at an object.
// In scripts: "cs_shoot".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D0CB8, hs_cs_shoot, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 276, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may shoot, or not; or shoot at an object.
// In scripts: "vs_shoot".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D0D70, hs_vs_shoot, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 276, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: may shoot, or not; or shoot at an object.
// In scripts: "cs_shoot".
//   The script gives: {yes or no, +4 an object}
H3_REPLACE_INT(822D0E48, hs_cs_shoot_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_shoot_object, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may shoot, or not; or shoot at an object.
// In scripts: "vs_shoot".
//   The script gives: {characters, +4 yes or no, +8 an object}
H3_REPLACE_INT(822D0EF8, hs_vs_shoot_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_shoot_object, value, commandScript, uint32_t(Load8(arguments + 4)), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: shoot at a point, or not any more.
// In scripts: "cs_shoot_point".
//   The script gives: {yes or no, +4 a point}
H3_REPLACE_INT(822D0FB0, hs_cs_shoot_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_shoot_point, actor, commandScript, uint32_t(Load8(arguments)), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: shoot at a point, or not any more.
// In scripts: "vs_shoot_point".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822D1060, hs_vs_shoot_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_shoot_point, value, commandScript, uint32_t(Load8(arguments + 4)), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: shoot with the weapon's second trigger, or not.
// In scripts: "cs_shoot_secondary_trigger".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D1118, hs_cs_shoot_secondary_trigger, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 277, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: shoot with the weapon's second trigger, or not.
// In scripts: "vs_shoot_secondary_trigger".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D11D0, hs_vs_shoot_secondary_trigger, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 277, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: lower the weapon, or not any more.
// In scripts: "cs_lower_weapon".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D12A8, hs_cs_lower_weapon, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 301, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: lower the weapon, or not any more.
// In scripts: "vs_lower_weapon".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D1360, hs_vs_lower_weapon, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 301, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: drive this fast, compared with the vehicle's highest speed.
// In scripts: "cs_vehicle_speed".
//   The script gives: {a fraction}
H3_REPLACE_INT(822D1438, hs_cs_vehicle_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const double speed = Real(arguments);
            // 0 means: as fast as it likes. {+312 (byte) whether there is a speed, +316 the speed, 1 is the highest}
            if (speed > Real(kZero))
            {
                const uint32_t script = CommandScript(ctx, commandScript);
                StoreFloat(script + 316, speed);
                Store8(script + 312, 1);
                return Answer(ctx, base, thread, 0);
            }
            const uint32_t script2 = CommandScript(ctx, commandScript);
            Store8(script2 + 312, 0);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: drive this fast, compared with the vehicle's highest speed.
// In scripts: "vs_vehicle_speed".
//   The script gives: {characters, +4 a fraction}
H3_REPLACE_INT(822D1510, hs_vs_vehicle_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t search = frame.Address(0);
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), search);
    while (Call(ctx, base, squad_actors_iterator_next, search) != 0)
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(search), thread, 1u);
        if (commandScript == kNone)
            continue;
        // 0 means: as fast as it likes. {.., +312 (byte) whether there is a speed, +316 the speed, 1 is the highest}
        const double speed = Real(arguments + 4);
        const bool hasSpeed = speed > Real(kZero);
        const uint32_t script = CommandScript(ctx, commandScript);
        if (hasSpeed)
            StoreFloat(script + 316, speed);
        Store8(script + 312, hasSpeed ? 1 : 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: have this speed in the vehicle at once.
// In scripts: "cs_vehicle_speed_instantaneous".
//   The script gives: {a fraction}
H3_REPLACE_INT(822D1600, hs_cs_vehicle_speed_instantaneous, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            ctx.f1.f64 = Real(arguments);
            Call(ctx, base, cs_vehicle_speed_instantaneous, actor, commandScript);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: have this speed in the vehicle at once.
// In scripts: "vs_vehicle_speed_instantaneous".
//   The script gives: {characters, +4 a fraction}
H3_REPLACE_INT(822D16B0, hs_vs_vehicle_speed_instantaneous, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            ctx.f1.f64 = Real(arguments + 4);
            Call(ctx, base, cs_vehicle_speed_instantaneous, value, commandScript);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: drive with the vehicle's boost, or not.
// In scripts: "cs_vehicle_boost".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D1760, hs_cs_vehicle_boost, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 328, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: drive with the vehicle's boost, or not.
// In scripts: "vs_vehicle_boost".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D1818, hs_vs_vehicle_boost, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 328, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: drive tighter or wider turns.
// In scripts: "cs_turn_sharpness".
//   The script gives: {yes or no, +4 a fraction}
H3_REPLACE_INT(822D18F0, hs_cs_turn_sharpness, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments);
            const double sharpness = Real(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            // {+320 (byte) whether there is one, +324 how sharp}
            Store8(script + 320, flag);
            if (flag != 0)
                StoreFloat(script + 324, sharpness);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: drive tighter or wider turns.
// In scripts: "vs_turn_sharpness".
//   The script gives: {characters, +4 yes or no, +8 a fraction}
H3_REPLACE_INT(822D19B8, hs_vs_turn_sharpness, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments + 4);
            const double fraction = Real(arguments + 8);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 320, flag);
            if (flag != 0)
                StoreFloat(script + 324, fraction);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: may be put at the end of a way that can't be walked, or not.
// In scripts: "vs_enable_pathfinding_failsafe".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D1B58, hs_vs_enable_pathfinding_failsafe, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 330, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: need this much room on the way.
// In scripts: "cs_set_pathfinding_radius".
//   The script gives: {a fraction}
H3_REPLACE_INT(822D1C30, hs_cs_set_pathfinding_radius, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
        Call(ctx, base, actor_find_command_script, actor, thread, 0u);
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: need this much room on the way.
// In scripts: "vs_set_pathfinding_radius".
//   The script gives: {characters, +4 a fraction}
H3_REPLACE_INT(822D1CD0, hs_vs_set_pathfinding_radius, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: don't go around obstacles, or do again.
// In scripts: "cs_ignore_obstacles".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D1D70, hs_cs_ignore_obstacles, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 329, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: don't go around obstacles, or do again.
// In scripts: "vs_ignore_obstacles".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D1E28, hs_vs_ignore_obstacles, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 329, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: don't follow anybody any more.
// In scripts: "cs_approach_stop".
H3_REPLACE_INT(822D1F00, hs_cs_approach_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_approach_stop, commandScript);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: don't follow anybody any more.
// In scripts: "vs_approach_stop".
//   The script gives: {characters}
H3_REPLACE_INT(822D1F78, hs_vs_approach_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t script = CommandScript(ctx, commandScript);
            if (Load8(script + 372) != 0 || Load32(script + 376) != kNone)
            {
                Store8(script + 372, 0);
                Store32(script + 376, kNone);
                Store8(script + 373, 0);
                Store8(script + 302, 0);
                Store8(script + 288, 0);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: crouch, or stand again.
// In scripts: "cs_crouch".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D2238, hs_cs_crouch, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 281, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: crouch, or stand again.
// In scripts: "vs_crouch".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D22F0, hs_vs_crouch, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 281, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: crouch, or stand again.
// In scripts: "cs_crouch".
//   The script gives: {yes or no, +4 a fraction}
H3_REPLACE_INT(822D23C8, hs_cs_crouch_2, {
    constexpr uint32_t kAlmostNothing = 0x8202490C;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            const double seconds = Real(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            // {+281 (byte) whether it crouches, +284 how much of the way down it goes per second}
            Store8(script + 281, Load8(arguments));
            // The script gives how many seconds it takes; with almost none the speed stays as it is
            if (seconds > Real(kAlmostNothing))
                StoreFloat(script + 284, Single(Real(kOne) / seconds));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: crouch, or stand again.
// In scripts: "vs_crouch".
//   The script gives: {characters, +4 yes or no, +8 a fraction}
H3_REPLACE_INT(822D24A8, hs_vs_crouch_2, {
    constexpr uint32_t kAlmostNothing = 0x8202490C;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    if (first != 0)
    {
        const double almostNothing = Real(kAlmostNothing);
        const double one = Real(kOne);
        // For each of these characters
        while (true)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
            if (commandScript != kNone)
            {
                const double seconds = Real(arguments + 8);
                const uint32_t script = CommandScript(ctx, commandScript);
                // {+281 (byte) whether it crouches, +284 how much of the way down it goes per second}
                Store8(script + 281, Load8(arguments + 4));
                // The script gives how many seconds it takes; with almost none the speed stays as it is
                if (seconds > almostNothing)
                    StoreFloat(script + 284, Single(one / seconds));
            }
            const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (next == 0)
                break;
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: walk instead of running, or not.
// In scripts: "cs_walk".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D25B8, hs_cs_walk, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 280, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: walk instead of running, or not.
// In scripts: "vs_walk".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822D2670, hs_vs_walk, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
            Store8(CommandScript(ctx, commandScript) + 280, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: take up a posture at a point.
// In scripts: "cs_posture_set".
//   The script gives: {a name, +4 yes or no}
H3_REPLACE_INT(822D2748, hs_cs_posture_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_posture_set, actor, commandScript, Load32(arguments), uint32_t(Load8(arguments + 4)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: take up a posture at a point.
// In scripts: "vs_posture_set".
//   The script gives: {characters, +4 a name, +8 yes or no}
H3_REPLACE_INT(822D27F8, hs_vs_posture_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_posture_set, value, commandScript, Load32(arguments + 4), uint32_t(Load8(arguments + 8)));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: leave the posture.
// In scripts: "cs_posture_exit".
H3_REPLACE_INT(822D28B0, hs_cs_posture_exit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_posture_exit, actor, commandScript);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: leave the posture.
// In scripts: "vs_posture_exit".
//   The script gives: {characters}
H3_REPLACE_INT(822D2940, hs_vs_posture_exit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_posture_exit, value, commandScript);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: put the weapon away.
// In scripts: "cs_stow".
H3_REPLACE_INT(822D2A00, hs_cs_stow, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, actor_set_weapon_raised, actor, 1u, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: put the weapon away.
// In scripts: "vs_stow".
//   The script gives: {characters}
H3_REPLACE_INT(822D2A90, hs_vs_stow, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone && value != kNone)
            Call(ctx, base, actor_set_weapon_raised, value, 1u, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: take the weapon in hand.
// In scripts: "cs_draw".
H3_REPLACE_INT(822D2B60, hs_cs_draw, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, actor_set_weapon_raised, actor, 0u, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: take the weapon in hand.
// In scripts: "vs_draw".
//   The script gives: {characters}
H3_REPLACE_INT(822D2BF0, hs_vs_draw, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone && value != kNone)
            Call(ctx, base, actor_set_weapon_raised, value, 0u, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: are put at a point, looking at another.
// In scripts: "cs_teleport".
//   The script gives: {a point, +4 a point}
H3_REPLACE_INT(822D2CC0, hs_cs_teleport, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_teleport, actor, 0u, Load32(arguments), Load32(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: are put at a point, looking at another.
// In scripts: "vs_teleport".
//   The script gives: {characters, +4 a point, +8 a point}
H3_REPLACE_INT(822D2D70, hs_vs_teleport, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_teleport, value, 0u, Load32(arguments + 4), Load32(arguments + 8));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: end the animation.
// In scripts: "cs_stop_custom_animation".
H3_REPLACE_INT(822D2E28, hs_cs_stop_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
            Call(ctx, base, cs_stop_custom_animation, actor, commandScript);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: end the animation.
// In scripts: "vs_stop_custom_animation".
//   The script gives: {characters}
H3_REPLACE_INT(822D2EB8, hs_vs_stop_custom_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
            Call(ctx, base, cs_stop_custom_animation, value, commandScript);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: strike in a direction.
// In scripts: "cs_melee_direction".
//   The script gives: {a number}
H3_REPLACE_INT(822D32A8, hs_cs_melee_direction, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t threadData = ThreadData(ctx, thread);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(threadData + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            Call(ctx, base, cs_melee_direction, actor, commandScript, 1u, Load32(arguments));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: strike in a direction.
// In scripts: "vs_melee_direction".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822D3360, hs_vs_melee_direction, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            Call(ctx, base, cs_melee_direction, value, commandScript, flag, Load32(arguments + 8));
            yes = 1;
        }
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: strike hard in a direction.
// In scripts: "cs_smash_direction".
//   The script gives: {a number}
H3_REPLACE_INT(822D3468, hs_cs_smash_direction, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t threadData = ThreadData(ctx, thread);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(threadData + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            Call(ctx, base, cs_smash_direction, actor, commandScript, 1u, Load32(arguments));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: strike hard in a direction.
// In scripts: "vs_smash_direction".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822D3520, hs_vs_smash_direction, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        const uint32_t value = Load32(frame.Address(0));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            Call(ctx, base, cs_smash_direction, value, commandScript, flag, Load32(arguments + 8));
            yes = 1;
        }
    }
    // If the script wants to wait: it goes on when all of them have done it
    if (True(yes) && flag != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store32(threadData + 32, characters);
        Store32(threadData + 8, kWaitsForCharacters);
    }
    return Answer(ctx, base, thread, 0);
})
