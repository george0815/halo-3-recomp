// Commands to single characters, part 1: where to go, what to do and what to say.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(820D5140, actor_find_command_script);
H3_GAME_FUNCTION(824FBA58, command_script_order_begin);
H3_GAME_FUNCTION(824FBB30, actor_begin_command_script);  // cs_run_command_script
H3_GAME_FUNCTION(824FBC70, actor_put_command_script_first);  // cs_stack_command_script
H3_GAME_FUNCTION(824FBD30, actor_add_command_script);  // cs_queue_command_script
H3_GAME_FUNCTION(824FC080, actor_take_for_scene);  // vs_reserve
H3_GAME_FUNCTION(824FC878, scene_cast_roles);  // vs_cast
H3_GAME_FUNCTION(8250AEF8, cs_command_script_running);
H3_GAME_FUNCTION(82512328, vs_running_atom);
H3_GAME_FUNCTION(82512530, cs_go_to_nearest);
H3_GAME_FUNCTION(82512650, cs_approach);
H3_GAME_FUNCTION(82512710, cs_move_in_direction);
H3_GAME_FUNCTION(825127E8, cs_pause);
H3_GAME_FUNCTION(82512878, command_script_look_at);
H3_GAME_FUNCTION(825129A0, actor_order_to_point);
H3_GAME_FUNCTION(82512A70, cs_action_at_player);
H3_GAME_FUNCTION(82512BA8, actor_say_sound);
H3_GAME_FUNCTION(82512CE0, command_script_play_animation);
H3_GAME_FUNCTION(82513968, cs_player_melee);
H3_GAME_FUNCTION(82567A88, actor_say_prepared_line);

namespace
{
    using namespace h3::native::scripts;
    using namespace h3::native::vars;

    // Lets these characters play a sound. If the script wants to wait, it goes on when all of them have done it
    void SayToCharacters(PPCContext& ctx, uint8_t* base, uint32_t search, uint32_t thread, uint32_t arguments, double loudness)
    {
        const uint32_t characters = Load32(arguments), waits = Load8(arguments + 4);
        const double one = Real(kOne);
        bool isAny = false;
        Call(ctx, base, ai_reference_search_begin, characters, search);
        while (Call(ctx, base, squad_actors_iterator_next, search) != 0)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t actor = Load32(search), commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 1u);
            if (commandScript == kNone)
                continue;
            if (actor != kNone)
            {
                ctx.f1.f64 = loudness;
                ctx.f2.f64 = one;
                Call(ctx, base, actor_say_sound, actor, commandScript, waits, Load32(arguments + 8), 0u);
            }
            isAny = true;
        }
        if (isAny && waits != 0)
        {
            const uint32_t threadData = ThreadData(ctx, thread);
            Store32(threadData + 32, characters);
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
}

// Lets characters run a command script now.
// In scripts: "cs_run_command_script".
//   The script gives: {characters, +4 a command script}
H3_REPLACE_INT(822C88F8, hs_cs_run_command_script, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t commandScript = Load16(arguments + 4);
    if (commandScript != 0xFFFF)
    {
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
            Call(ctx, base, actor_begin_command_script, Load32(frame.Address(0)), commandScript, kNone);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets characters run a command script after the one that they are in.
// In scripts: "cs_queue_command_script".
//   The script gives: {characters, +4 a command script}
H3_REPLACE_INT(822C89B0, hs_cs_queue_command_script, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t commandScript = Load16(arguments + 4);
    if (commandScript != 0xFFFF)
    {
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
            Call(ctx, base, actor_add_command_script, Load32(frame.Address(0)), commandScript, kNone);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets characters run a command script now, and go on with the old one afterwards.
// In scripts: "cs_stack_command_script".
//   The script gives: {characters, +4 a command script}
H3_REPLACE_INT(822C8A68, hs_cs_stack_command_script, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t commandScript = Load16(arguments + 4);
    if (commandScript != 0xFFFF)
    {
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
            Call(ctx, base, actor_put_command_script_first, Load32(frame.Address(0)), commandScript, kNone);
    }
    return Answer(ctx, base, thread, 0);
})

// Reserves characters for a scene of this script, so that no other one takes them.
// In scripts: "vs_reserve".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822C8B20, hs_vs_reserve, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Call(ctx, base, actor_take_for_scene, Load32(frame.Address(0)), thread, 0u, number);
    return Answer(ctx, base, thread, 0);
})

// Reserves characters for a scene of this script, so that no other one takes them.
// In scripts: "vs_reserve".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822C8BD0, hs_vs_reserve_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Call(ctx, base, actor_take_for_scene, Load32(frame.Address(0)), thread, flag, number);
    return Answer(ctx, base, thread, 0);
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8C70, hs_vs_cast, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // A list with the one thing that the one character has to be able to say
    Store32(frame.Address(0), Load32(arguments + 12));
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(0), 1u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8D00, hs_vs_cast_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    const uint32_t name = Load32(arguments + 16);
    // The 2 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(0), Load32(arguments + 12));
    Store32(frame.Address(4), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(0), 2u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name, +20 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8D98, hs_vs_cast_3, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // The 3 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(8), Load32(arguments + 12));
    const uint32_t name = Load32(arguments + 20);
    Store32(frame.Address(12), Load32(arguments + 16));
    Store32(frame.Address(16), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(8), 3u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name, +20 a name, +24 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8E38, hs_vs_cast_4, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // The 4 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(16), Load32(arguments + 12));
    Store32(frame.Address(20), Load32(arguments + 16));
    const uint32_t name = Load32(arguments + 24);
    Store32(frame.Address(24), Load32(arguments + 20));
    Store32(frame.Address(28), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(16), 4u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name, +20 a name, +24 a name, +28 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8EE0, hs_vs_cast_5, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // The 5 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(16), Load32(arguments + 12));
    Store32(frame.Address(20), Load32(arguments + 16));
    Store32(frame.Address(24), Load32(arguments + 20));
    const uint32_t name = Load32(arguments + 28);
    Store32(frame.Address(28), Load32(arguments + 24));
    Store32(frame.Address(32), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(16), 5u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name, +20 a name, +24 a name, +28 a name, +32 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C8F90, hs_vs_cast_6, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // The 6 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(16), Load32(arguments + 12));
    Store32(frame.Address(20), Load32(arguments + 16));
    Store32(frame.Address(24), Load32(arguments + 20));
    Store32(frame.Address(28), Load32(arguments + 24));
    const uint32_t name = Load32(arguments + 32);
    Store32(frame.Address(32), Load32(arguments + 28));
    Store32(frame.Address(36), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(16), 6u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Chooses characters for the parts of a scene, by what each has to be able to say.
// In scripts: "vs_cast".
//   The script gives: {characters, +4 yes or no, +8 a number, +12 a name, +16 a name, +20 a name, +24 a name, +28 a name, +32 a name, +36
//   a name} The script gets: yes or no
H3_REPLACE_INT(822C9048, hs_vs_cast_7, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load16(arguments + 8);
    const uint32_t flag = Load8(arguments + 4);
    const uint32_t characters = Load32(arguments);
    // The 7 parts of the scene as a list, one behind the other: what each character has to be able to say
    Store32(frame.Address(16), Load32(arguments + 12));
    Store32(frame.Address(20), Load32(arguments + 16));
    Store32(frame.Address(24), Load32(arguments + 20));
    Store32(frame.Address(28), Load32(arguments + 24));
    Store32(frame.Address(32), Load32(arguments + 28));
    const uint32_t name = Load32(arguments + 36);
    Store32(frame.Address(36), Load32(arguments + 32));
    Store32(frame.Address(40), name);
    const uint32_t isCast = Call(ctx, base, scene_cast_roles, thread, characters, flag, number, frame.Address(16), 7u);
    Store8(frame.Address(0), isCast);
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Command to these characters: stop with the script when an enemy is noticed.
// In scripts: "cs_abort_on_alert" and "vs_abort_on_alert".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C91F0, hs_vs_abort_on_alert_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Bit 2 at +30 of the script's thread. actor_update_orders reads it: a character that has seen an enemy drops the script's orders
    if (Load8(arguments) != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store8(threadData + 30, uint32_t(Load8(threadData + 30)) | 2);
        return Answer(ctx, base, thread, 0);
    }
    const uint32_t threadData2 = ThreadData(ctx, thread);
    Store8(threadData2 + 30, uint32_t(Load8(threadData2 + 30)) & 0xFD);
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script when hurt.
// In scripts: "cs_abort_on_damage" and "vs_abort_on_damage".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C9298, hs_vs_abort_on_damage_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Bit 1 at +30 of the script's thread. actor_update_orders reads it: a character that has been hit drops the script's orders
    if (Load8(arguments) != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store8(threadData + 30, uint32_t(Load8(threadData + 30)) | 1);
        return Answer(ctx, base, thread, 0);
    }
    const uint32_t threadData2 = ThreadData(ctx, thread);
    Store8(threadData2 + 30, uint32_t(Load8(threadData2 + 30)) & ~1u);
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script when a fight gets this serious.
// In scripts: "cs_abort_on_combat_status" and "vs_abort_on_combat_status".
//   The script gives: {a number}
H3_REPLACE_INT(822C9340, hs_vs_abort_on_combat_status_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t threadData = ThreadData(ctx, thread);
    const uint32_t value = Load8(threadData + 30);
    Store8(threadData + 31, Load16(arguments));
    Store8(threadData + 30, value | 4);
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script on leaving the vehicle.
// In scripts: "cs_abort_on_vehicle_exit" and "vs_abort_on_vehicle_exit".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C93D8, hs_vs_abort_on_vehicle_exit_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Bit 8 at +30 of the script's thread. actor_update_orders reads it: a character that has left its vehicle drops the script's orders
    if (Load8(arguments) != 0)
    {
        const uint32_t threadData = ThreadData(ctx, thread);
        Store8(threadData + 30, uint32_t(Load8(threadData + 30)) | 8);
        return Answer(ctx, base, thread, 0);
    }
    const uint32_t threadData2 = ThreadData(ctx, thread);
    Store8(threadData2 + 30, uint32_t(Load8(threadData2 + 30)) & 0xF7);
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: stop with the script when an enemy is noticed.
// In scripts: "cs_abort_on_alert".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C9480, hs_cs_abort_on_alert, {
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
            Store8(CommandScript(ctx, commandScript) + 23, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script when an enemy is noticed.
// In scripts: "vs_abort_on_alert".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C9538, hs_vs_abort_on_alert, {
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
            Store8(CommandScript(ctx, commandScript) + 23, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: stop with the script when hurt.
// In scripts: "cs_abort_on_damage".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C9610, hs_cs_abort_on_damage, {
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
            Store8(CommandScript(ctx, commandScript) + 24, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script when hurt.
// In scripts: "vs_abort_on_damage".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C96C8, hs_vs_abort_on_damage, {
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
            Store8(CommandScript(ctx, commandScript) + 24, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: stop with the script when a fight gets this serious.
// In scripts: "cs_abort_on_combat_status".
//   The script gives: {a number}
H3_REPLACE_INT(822C97A0, hs_cs_abort_on_combat_status, {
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
            const uint32_t number = Load16(arguments);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 25, 1);
            Store16(script + 26, number);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script when a fight gets this serious.
// In scripts: "vs_abort_on_combat_status".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822C9860, hs_vs_abort_on_combat_status, {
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
            const uint32_t number = Load16(arguments + 4);
            const uint32_t script = CommandScript(ctx, commandScript);
            Store8(script + 25, 1);
            Store16(script + 26, number);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: stop with the script on leaving the vehicle.
// In scripts: "cs_abort_on_vehicle_exit".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C9928, hs_cs_abort_on_vehicle_exit, {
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
            Store8(CommandScript(ctx, commandScript) + 28, Load8(arguments));
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: stop with the script on leaving the vehicle.
// In scripts: "vs_abort_on_vehicle_exit".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C99E0, hs_vs_abort_on_vehicle_exit, {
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
            Store8(CommandScript(ctx, commandScript) + 28, Load8(arguments + 4));
    }
    return Answer(ctx, base, thread, 0);
})

// Chooses the script that runs when this scene ends.
// In scripts: "vs_set_cleanup_script".
//   The script gives: {a script}
H3_REPLACE_INT(822C9AB8, hs_vs_set_cleanup_script, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t script = Load16(arguments);
    const uint32_t threadData = ThreadData(ctx, thread);
    // Bit 16: the scene is ending already, then it is too late
    if ((uint32_t(Load8(threadData + 30)) & 0x10) == 0)
    {
        const uint32_t scenario = Load32(kScenario);
        // The level's scripts: +1012 how many, +1016 where they are, 52 bytes each
        if (int16_t(script) >= 0 && int16_t(script) < int32_t(Load32(scenario + 1012)))
        {
            const uint32_t scripts = Load32(scenario + 1016);
            const uint32_t offset = Signed16(script) * 52;
            const uint32_t description = offset + scripts;
            // Only a script of kind 3 (one that others call) that gives nothing back (+40)
            if (Load16(description + 32) == 3 && Load32(description + 40) == 0)
                Store16(threadData + 4, script);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Do these characters run this command script?
// In scripts: "cs_command_script_running".
//   The script gives: {characters, +4 a command script}
//   The script gets: yes or no
H3_REPLACE_INT(822C9D08, hs_cs_command_script_running, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, cs_command_script_running, Load32(arguments), SignedShort(arguments + 4));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Is the character that runs this script on the move?
// In scripts: "cs_moving".
//   The script gets: yes or no
H3_REPLACE_INT(822C9F68, hs_cs_moving, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Store32(frame.Address(0), 0);
    // The character that runs this script, and the state of its script
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(ThreadData(ctx, thread) + 32));
    if (actor != kNone)
    {
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 0u);
        if (commandScript != kNone)
        {
            // +1836: it has a way to go. +1828 is what it does with it; 1 is walking
            uint32_t yes = 0;
            const uint32_t actor2 = Actor(ctx, actor);
            if (Load8(actor2 + 1836) != 0 && Load16(actor2 + 1828) == 1)
                yes = 1;
            Store8(frame.Address(0), yes);
        }
    }
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Is the character that runs this script on the move?
// In scripts: "cs_moving".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822CA018, hs_cs_moving_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    Store32(frame.Address(0), 0);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(16));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t value = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            uint32_t yes = 0;
            const uint32_t actor = Actor(ctx, value);
            if (value != kNone && Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1)
                yes = 1;
            Store8(frame.Address(0), yes);
        }
    }
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Are these characters still busy with a command?
// In scripts: "vs_running_atom".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822CA120, hs_vs_running_atom, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vs_running_atom, Load32(arguments), 7u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Are these characters still busy with a command to move?
// In scripts: "vs_running_atom_movement".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822CA1A0, hs_vs_running_atom_movement, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vs_running_atom, Load32(arguments), 1u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Are these characters still busy with a command to do something?
// In scripts: "vs_running_atom_action".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822CA220, hs_vs_running_atom_action, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vs_running_atom, Load32(arguments), 2u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Are these characters still busy with a command to speak?
// In scripts: "vs_running_atom_dialogue".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822CA2A0, hs_vs_running_atom_dialogue, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vs_running_atom, Load32(arguments), 4u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Command to the character that runs this script: fly to a point.
// In scripts: "cs_fly_to".
//   The script gives: {a point}
H3_REPLACE_INT(822CA320, hs_cs_fly_to, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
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
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 17u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            Store32(command + 36, point);
            StoreFloat(command + 4, Real(kZero));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly to a point.
// In scripts: "vs_fly_to".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822CA3E0, hs_vs_fly_to, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    uint32_t yes = 0;
    if (first != 0)
    {
        const double zero = Real(kZero);
        // For each of these characters
        while (true)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
            if (commandScript != kNone)
            {
                const uint32_t point = Load32(arguments + 8);
                // Give it one more thing to do
                const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 17u, flag);
                // {+4 how near counts as "there" (0: the usual), .., +36 where to}
                StoreFloat(command + 4, zero);
                Store32(command + 36, point);
                yes = 1;
            }
            const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (next == 0)
                break;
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

// Command to the character that runs this script: fly to a point.
// In scripts: "cs_fly_to".
//   The script gives: {a point, +4 a fraction}
H3_REPLACE_INT(822CA4F8, hs_cs_fly_to_2, {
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
            const double fraction = Real(arguments + 4);
            const uint32_t point = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 17u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly to a point.
// In scripts: "vs_fly_to".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a fraction}
H3_REPLACE_INT(822CA5C0, hs_vs_fly_to_2, {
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
            const double fraction = Real(arguments + 12);
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 17u, flag);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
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

// Command to the character that runs this script: fly to a point and look at another.
// In scripts: "cs_fly_to_and_face".
//   The script gives: {a point, +4 a point}
H3_REPLACE_INT(822CA6D0, hs_cs_fly_to_and_face, {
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
            const uint32_t secondPoint = Load32(arguments + 4);
            const uint32_t destination = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 19u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
            StoreFloat(command + 4, Real(kZero));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly to a point and look at another.
// In scripts: "vs_fly_to_and_face".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a point}
H3_REPLACE_INT(822CA798, hs_vs_fly_to_and_face, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    uint32_t yes = 0;
    if (first != 0)
    {
        const double zero = Real(kZero);
        // For each of these characters
        while (true)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
            if (commandScript != kNone)
            {
                const uint32_t secondPoint = Load32(arguments + 12);
                const uint32_t destination = Load32(arguments + 8);
                // Give it one more thing to do
                const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 19u, flag);
                // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
                StoreFloat(command + 4, zero);
                Store32(command + 36, destination);
                Store32(command + 40, secondPoint);
                yes = 1;
            }
            const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (next == 0)
                break;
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

// Command to the character that runs this script: fly to a point and look at another.
// In scripts: "cs_fly_to_and_face".
//   The script gives: {a point, +4 a point, +8 a fraction}
H3_REPLACE_INT(822CA8B8, hs_cs_fly_to_and_face_2, {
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
            const double fraction = Real(arguments + 8);
            const uint32_t secondPoint = Load32(arguments + 4);
            const uint32_t destination = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 19u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly to a point and look at another.
// In scripts: "vs_fly_to_and_face".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a point, +16 a fraction}
H3_REPLACE_INT(822CA988, hs_vs_fly_to_and_face_2, {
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
        const double fraction = Real(arguments + 16);
        const uint32_t secondPoint = Load32(arguments + 12);
        const uint32_t destination = Load32(arguments + 8);
        // Give it one more thing to do
        const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 19u, flag);
        // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
        StoreFloat(command + 4, fraction);
        Store32(command + 36, destination);
        Store32(command + 40, secondPoint);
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

// Command to the character that runs this script: fly past a point.
// In scripts: "cs_fly_by".
//   The script gives: {a point}
H3_REPLACE_INT(822CAAA0, hs_cs_fly_by, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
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
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 18u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            Store32(command + 36, point);
            StoreFloat(command + 4, Real(kZero));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly past a point.
// In scripts: "vs_fly_by".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822CAB60, hs_vs_fly_by, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    uint32_t yes = 0;
    if (first != 0)
    {
        const double zero = Real(kZero);
        // For each of these characters
        while (true)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
            if (commandScript != kNone)
            {
                const uint32_t point = Load32(arguments + 8);
                // Give it one more thing to do
                const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 18u, flag);
                // {+4 how near counts as "there" (0: the usual), .., +36 where to}
                StoreFloat(command + 4, zero);
                Store32(command + 36, point);
                yes = 1;
            }
            const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (next == 0)
                break;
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

// Command to the character that runs this script: fly past a point.
// In scripts: "cs_fly_by".
//   The script gives: {a point, +4 a fraction}
H3_REPLACE_INT(822CAC78, hs_cs_fly_by_2, {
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
            const double fraction = Real(arguments + 4);
            const uint32_t point = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 18u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: fly past a point.
// In scripts: "vs_fly_by".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a fraction}
H3_REPLACE_INT(822CAD40, hs_vs_fly_by_2, {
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
            const double fraction = Real(arguments + 12);
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 18u, flag);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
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

// Command to the character that runs this script: go to a point.
// In scripts: "cs_go_to".
//   The script gives: {a point}
H3_REPLACE_INT(822CAE50, hs_cs_go_to, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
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
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 1u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            Store32(command + 36, point);
            StoreFloat(command + 4, Real(kZero));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: go to a point.
// In scripts: "cs_go_to".
//   The script gives: {a point, +4 a fraction}
H3_REPLACE_INT(822CB028, hs_cs_go_to_2, {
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
            const double fraction = Real(arguments + 4);
            const uint32_t point = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 1u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to a point.
// In scripts: "vs_go_to".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a fraction}
H3_REPLACE_INT(822CB0F0, hs_vs_go_to_2, {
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
            const double fraction = Real(arguments + 12);
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 1u, flag);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, point);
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

// Command to the character that runs this script: go past a point, towards another.
// In scripts: "cs_go_by".
//   The script gives: {a point, +4 a point}
H3_REPLACE_INT(822CB200, hs_cs_go_by, {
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
            const uint32_t secondPoint = Load32(arguments + 4);
            const uint32_t destination = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 2u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
            StoreFloat(command + 4, Real(kZero));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go past a point, towards another.
// In scripts: "vs_go_by".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a point}
H3_REPLACE_INT(822CB2C8, hs_vs_go_by, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
    const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
    uint32_t yes = 0;
    if (first != 0)
    {
        const double zero = Real(kZero);
        // For each of these characters
        while (true)
        {
            // The state of its script; without one it doesn't belong to this scene any more
            const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
            if (commandScript != kNone)
            {
                const uint32_t secondPoint = Load32(arguments + 12);
                const uint32_t destination = Load32(arguments + 8);
                // Give it one more thing to do
                const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 2u, flag);
                // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
                StoreFloat(command + 4, zero);
                Store32(command + 36, destination);
                Store32(command + 40, secondPoint);
                yes = 1;
            }
            const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(0));
            if (next == 0)
                break;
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

// Command to the character that runs this script: go past a point, towards another.
// In scripts: "cs_go_by".
//   The script gives: {a point, +4 a point, +8 a fraction}
H3_REPLACE_INT(822CB3E8, hs_cs_go_by_2, {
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
            const double fraction = Real(arguments + 8);
            const uint32_t secondPoint = Load32(arguments + 4);
            const uint32_t destination = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 2u, 1u);
            // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
            StoreFloat(command + 4, fraction);
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go past a point, towards another.
// In scripts: "vs_go_by".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a point, +16 a fraction}
H3_REPLACE_INT(822CB4B8, hs_vs_go_by_2, {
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
        const double fraction = Real(arguments + 16);
        const uint32_t secondPoint = Load32(arguments + 12);
        const uint32_t destination = Load32(arguments + 8);
        // Give it one more thing to do
        const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 2u, flag);
        // {+4 how near counts as "there" (0: the usual), .., +36 where to, +40 the second point}
        StoreFloat(command + 4, fraction);
        Store32(command + 36, destination);
        Store32(command + 40, secondPoint);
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

// Command to the character that runs this script: go to a point and look at another.
// In scripts: "cs_go_to_and_face".
//   The script gives: {a point, +4 a point}
H3_REPLACE_INT(822CB5D0, hs_cs_go_to_and_face, {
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
            const uint32_t secondPoint = Load32(arguments + 4);
            const uint32_t destination = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 3u, 1u);
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to a point and look at another.
// In scripts: "vs_go_to_and_face".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a point}
H3_REPLACE_INT(822CB690, hs_vs_go_to_and_face, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t secondPoint = Load32(arguments + 12);
            const uint32_t destination = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 3u, flag);
            Store32(command + 36, destination);
            Store32(command + 40, secondPoint);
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

// Command to the character that runs this script: go to a point and take up a posture there.
// In scripts: "cs_go_to_and_posture".
//   The script gives: {a point, +4 a name}
H3_REPLACE_INT(822CB798, hs_cs_go_to_and_posture, {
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
            const uint32_t name = Load32(arguments + 4);
            const uint32_t point = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 4u, 1u);
            Store32(command + 36, point);
            Store32(command + 40, name);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to a point and take up a posture there.
// In scripts: "vs_go_to_and_posture".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a name}
H3_REPLACE_INT(822CB858, hs_vs_go_to_and_posture, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t name = Load32(arguments + 12);
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 4u, flag);
            Store32(command + 36, point);
            Store32(command + 40, name);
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

// Command to the character that runs this script: go to the nearest point of a set.
// In scripts: "cs_go_to_nearest".
//   The script gives: {a point}
H3_REPLACE_INT(822CB960, hs_cs_go_to_nearest, {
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
            Call(ctx, base, cs_go_to_nearest, actor, commandScript, 1u, Load32(arguments));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to the nearest point of a set.
// In scripts: "vs_go_to_nearest".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822CBA18, hs_vs_go_to_nearest, {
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
            Call(ctx, base, cs_go_to_nearest, value, commandScript, flag, Load32(arguments + 8));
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

// Command to the character that runs this script: go this far in a direction.
// In scripts: "cs_move_in_direction".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822CBB20, hs_cs_move_in_direction, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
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
            ctx.f1.f64 = Real(arguments);
            ctx.f2.f64 = Real(arguments + 4);
            ctx.f3.f64 = Real(arguments + 8);
            Call(ctx, base, cs_move_in_direction, commandScript, 1u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go this far in a direction.
// In scripts: "vs_move_in_direction".
//   The script gives: {characters, +4 yes or no, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822CBBD8, hs_vs_move_in_direction, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            ctx.f1.f64 = Real(arguments + 8);
            ctx.f2.f64 = Real(arguments + 12);
            ctx.f3.f64 = Real(arguments + 16);
            Call(ctx, base, cs_move_in_direction, commandScript, flag);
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

// Command to the character that runs this script: go straight towards a place.
// In scripts: "cs_move_towards".
//   The script gives: {an object}
H3_REPLACE_INT(822CBCD8, hs_cs_move_towards, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            const uint32_t object = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 6u, 1u);
            Store32(command + 36, object);
            Store8(command + 8, 0);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go straight towards a place.
// In scripts: "vs_move_towards".
//   The script gives: {characters, +4 yes or no, +8 an object}
H3_REPLACE_INT(822CBD98, hs_vs_move_towards, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t object = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 6u, flag);
            Store32(command + 36, object);
            Store8(command + 8, 0);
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

// Command to the character that runs this script: go straight towards a place.
// In scripts: "cs_move_towards".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822CBEA0, hs_cs_move_towards_2, {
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
            const uint32_t flag = Load8(arguments + 4);
            const uint32_t object = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 6u, 1u);
            Store32(command + 36, object);
            Store8(command + 8, flag);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go straight towards a place.
// In scripts: "vs_move_towards".
//   The script gives: {characters, +4 yes or no, +8 an object, +12 yes or no}
H3_REPLACE_INT(822CBF60, hs_vs_move_towards_2, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t option = Load8(arguments + 12);
            const uint32_t object = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 6u, flag);
            Store32(command + 36, object);
            Store8(command + 8, option);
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

// Command to the character that runs this script: wait for some seconds.
// In scripts: "cs_pause".
//   The script gives: {a fraction}
H3_REPLACE_INT(822CC488, hs_cs_pause, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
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
            ctx.f1.f64 = Real(arguments);
            Call(ctx, base, cs_pause, commandScript, 1u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: wait for some seconds.
// In scripts: "vs_pause".
//   The script gives: {characters, +4 yes or no, +8 a fraction}
H3_REPLACE_INT(822CC538, hs_vs_pause, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            ctx.f1.f64 = Real(arguments + 8);
            Call(ctx, base, cs_pause, commandScript, flag);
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

// Command to the character that runs this script: throw a grenade at a point.
// In scripts: "cs_grenade".
//   The script gives: {a point, +4 a number}
H3_REPLACE_INT(822CC630, hs_cs_grenade, {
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
            const uint32_t number = Load16(arguments + 4);
            const uint32_t point = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 7u, 1u);
            Store32(command + 36, point);
            Store16(command + 2, number);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: throw a grenade at a point.
// In scripts: "vs_grenade".
//   The script gives: {characters, +4 yes or no, +8 a point, +12 a number}
H3_REPLACE_INT(822CC6F0, hs_vs_grenade, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t number = Load16(arguments + 12);
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 7u, flag);
            Store32(command + 36, point);
            Store16(command + 2, number);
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

// Command to the character that runs this script: use equipment at a point.
// In scripts: "cs_equipment".
//   The script gives: {a point}
H3_REPLACE_INT(822CC7F8, hs_cs_equipment, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 8u, 1u);
            Store32(command + 36, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: use equipment at a point.
// In scripts: "vs_equipment".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822CC8B0, hs_vs_equipment, {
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 8u, flag);
            Store32(command + 36, point);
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

// Command to the character that runs this script: make a sound of a certain kind.
// In scripts: "cs_vocalize".
//   The script gives: {a number}
H3_REPLACE_INT(822CCD80, hs_cs_vocalize, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            const uint32_t number = Load16(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 14u, 1u);
            Store16(command + 2, number);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: make a sound of a certain kind.
// In scripts: "vs_vocalize".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822CCE38, hs_vs_vocalize, {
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t number = Load16(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 14u, flag);
            Store16(command + 2, number);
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

// Command to the character that runs this script: speak: this plays a sound.
// In scripts: "cs_play_sound".
//   The script gives: {a sound}
H3_REPLACE_INT(822CCF38, hs_cs_play_sound, {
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
            const double number = Real(kOne);
            ctx.f1.f64 = number;
            ctx.f2.f64 = number;
            Call(ctx, base, actor_say_sound, actor, commandScript, 1u, Load32(arguments), 0u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: speak: this plays a sound.
// In scripts: "vs_play_sound".
//   The script gives: {characters, +4 yes or no, +8 a sound}
H3_REPLACE_INT(822CD000, hs_vs_play_sound, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    SayToCharacters(ctx, base, frame.Address(0), thread, arguments, Real(kOne));
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: speak: this plays a sound.
// In scripts: "cs_play_sound".
//   The script gives: {a sound, +4 a fraction}
H3_REPLACE_INT(822CD128, hs_cs_play_sound_2, {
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
            ctx.f1.f64 = Real(arguments + 4);
            ctx.f2.f64 = Real(kOne);
            Call(ctx, base, actor_say_sound, actor, commandScript, 1u, Load32(arguments), 0u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: speak: this plays a sound.
// In scripts: "vs_play_sound".
//   The script gives: {characters, +4 yes or no, +8 a sound, +12 a fraction}
H3_REPLACE_INT(822CD1F0, hs_vs_play_sound_2, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    SayToCharacters(ctx, base, frame.Address(0), thread, arguments, Real(arguments + 12));
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: speak: this plays a sound.
// In scripts: "cs_play_sound".
//   The script gives: {a sound, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822CD318, hs_cs_play_sound_3, {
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
            ctx.f1.f64 = Real(arguments + 4);
            ctx.f2.f64 = Real(arguments + 8);
            Call(ctx, base, actor_say_sound, actor, commandScript, 1u, Load32(arguments), 0u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: speak: this plays a sound.
// In scripts: "vs_play_sound".
//   The script gives: {characters, +4 yes or no, +8 a sound, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822CD3E0, hs_vs_play_sound_3, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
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
            if (value != kNone)
            {
                ctx.f1.f64 = Real(arguments + 12);
                ctx.f2.f64 = Real(arguments + 16);
                Call(ctx, base, actor_say_sound, value, commandScript, flag, Load32(arguments + 8), 0u);
            }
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

// Command to the character that runs this script: do something at a point, such as waving or pointing.
// In scripts: "cs_action".
//   The script gives: {a point, +4 a number}
H3_REPLACE_INT(822CD4F8, hs_cs_action, {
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
            Call(ctx, base, actor_order_to_point, actor, commandScript, 1u, Load32(arguments), uint32_t(Load16(arguments + 4)));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: do something towards an object, such as waving or pointing.
// In scripts: "cs_action_at_object".
//   The script gives: {an object, +4 a number}
H3_REPLACE_INT(822CD6C0, hs_cs_action_at_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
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
            const uint32_t object = Load32(arguments);
            // Builds the description of what it looks at: kind 7 is an object. Words that aren't used are 0
            if (object != kNone)
            {
                const uint32_t number = Load16(arguments + 4);
                Store32(frame.Address(0), 0);
                Store32(frame.Address(4), 0);
                Store32(frame.Address(8), 0);
                Store32(frame.Address(12), 0);
                Store32(frame.Address(16), 0);
                Store32(frame.Address(4), object);
                Store32(frame.Address(0), 7);
                // The number says what it does towards the object
                Call(ctx, base, command_script_look_at, actor, commandScript, 1u, frame.Address(0), number);
            }
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: do something towards an object, such as waving or pointing.
// In scripts: "vs_action_at_object".
//   The script gives: {characters, +4 yes or no, +8 an object, +12 a number}
H3_REPLACE_INT(822CD7A8, hs_vs_action_at_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 176);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(32));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(32)))
    {
        const uint32_t value = Load32(frame.Address(32));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript == kNone)
            continue;
        const uint32_t object = Load32(arguments + 8);
        if (value != kNone && object != kNone)
        {
            const uint32_t number = Load16(arguments + 12);
            Store32(frame.Address(0), 0);
            Store32(frame.Address(4), 0);
            Store32(frame.Address(8), 0);
            Store32(frame.Address(12), 0);
            Store32(frame.Address(16), 0);
            Store32(frame.Address(0), 7);
            Store32(frame.Address(4), object);
            Call(ctx, base, command_script_look_at, value, commandScript, flag, frame.Address(0), number);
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

// Command to the character that runs this script: do something towards the player, such as waving or pointing.
// In scripts: "cs_action_at_player".
//   The script gives: {a number}
H3_REPLACE_INT(822CD8E8, hs_cs_action_at_player, {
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
            Call(ctx, base, cs_action_at_player, actor, commandScript, 1u, uint32_t(Load16(arguments)));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: do something towards the player, such as waving or pointing.
// In scripts: "vs_action_at_player".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822CD9A0, hs_vs_action_at_player, {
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
            Call(ctx, base, cs_action_at_player, value, commandScript, flag, uint32_t(Load16(arguments + 8)));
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

// Command to the character that runs this script: play an animation.
// In scripts: "cs_custom_animation".
//   The script gives: {a set of animations, +4 a name, +8 yes or no}
H3_REPLACE_INT(822CDAA8, hs_cs_custom_animation, {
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
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 1u, 0u, animations, name, flag, kNone);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: play an animation.
// In scripts: "cs_custom_animation".
//   The script gives: {a set of animations, +4 a name, +8 yes or no, +12 a point}
H3_REPLACE_INT(822CDC98, hs_cs_custom_animation_2, {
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
            const uint32_t point = Load32(arguments + 12);
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 1u, 0u, animations, name, flag, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: play an animation.
// In scripts: "vs_custom_animation".
//   The script gives: {characters, +4 yes or no, +8 a set of animations, +12 a name, +16 yes or no, +20 a point}
H3_REPLACE_INT(822CDD68, hs_vs_custom_animation_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(16));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t actor = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments + 20);
            const uint32_t option = Load8(arguments + 16);
            const uint32_t name = Load32(arguments + 12);
            const uint32_t animations = Load32(arguments + 8);
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, actor, commandScript, flag, 0u, animations, name, option, point);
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

// Command to the character that runs this script: play an animation and die in it.
// In scripts: "cs_custom_animation_death".
//   The script gives: {a set of animations, +4 a name, +8 yes or no}
H3_REPLACE_INT(822CDE88, hs_cs_custom_animation_death, {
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
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            Store8(frame.Address(7), 1);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 1u, 0u, animations, name, flag, kNone);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: play an animation and die in it.
// In scripts: "vs_custom_animation_death".
//   The script gives: {characters, +4 yes or no, +8 a set of animations, +12 a name, +16 yes or no}
H3_REPLACE_INT(822CDF58, hs_vs_custom_animation_death, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(16));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t actor = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t option = Load8(arguments + 16);
            const uint32_t name = Load32(arguments + 12);
            const uint32_t animations = Load32(arguments + 8);
            Store8(frame.Address(7), 1);
            Call(ctx, base, command_script_play_animation, actor, commandScript, flag, 0u, animations, name, option, kNone);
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

// Command to the character that runs this script: play an animation and die in it.
// In scripts: "cs_custom_animation_death".
//   The script gives: {a set of animations, +4 a name, +8 yes or no, +12 a point}
H3_REPLACE_INT(822CE078, hs_cs_custom_animation_death_2, {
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
            const uint32_t point = Load32(arguments + 12);
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            Store8(frame.Address(7), 1);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 1u, 0u, animations, name, flag, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: play an animation and die in it.
// In scripts: "vs_custom_animation_death".
//   The script gives: {characters, +4 yes or no, +8 a set of animations, +12 a name, +16 yes or no, +20 a point}
H3_REPLACE_INT(822CE148, hs_vs_custom_animation_death_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, characters, frame.Address(16));
    uint32_t yes = 0;
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t actor = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, actor, thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments + 20);
            const uint32_t option = Load8(arguments + 16);
            const uint32_t name = Load32(arguments + 12);
            const uint32_t animations = Load32(arguments + 8);
            Store8(frame.Address(7), 1);
            Call(ctx, base, command_script_play_animation, actor, commandScript, flag, 0u, animations, name, option, point);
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

// Command to the character that runs this script: play an animation again and again.
// In scripts: "cs_custom_animation_loop".
//   The script gives: {a set of animations, +4 a name, +8 yes or no}
H3_REPLACE_INT(822CE268, hs_cs_custom_animation_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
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
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            // No point is given (NONE): it plays where the character stands
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 0u, 1u, animations, name, flag, kNone);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: play an animation again and again.
// In scripts: "vs_custom_animation_loop".
//   The script gives: {characters, +4 a set of animations, +8 a name, +12 yes or no}
H3_REPLACE_INT(822CE330, hs_vs_custom_animation_loop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(16));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t value = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t flag = Load8(arguments + 12);
            const uint32_t name = Load32(arguments + 8);
            const uint32_t animations = Load32(arguments + 4);
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, value, commandScript, 0u, 1u, animations, name, flag, kNone);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: play an animation again and again.
// In scripts: "cs_custom_animation_loop".
//   The script gives: {a set of animations, +4 a name, +8 yes or no, +12 a point}
H3_REPLACE_INT(822CE400, hs_cs_custom_animation_loop_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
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
            const uint32_t point = Load32(arguments + 12);
            const uint32_t flag = Load8(arguments + 8);
            const uint32_t name = Load32(arguments + 4);
            const uint32_t animations = Load32(arguments);
            // Here with the point at which it plays
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, actor, commandScript, 0u, 1u, animations, name, flag, point);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: play an animation again and again.
// In scripts: "vs_custom_animation_loop".
//   The script gives: {characters, +4 a set of animations, +8 a name, +12 yes or no, +16 a point}
H3_REPLACE_INT(822CE4C8, hs_vs_custom_animation_loop_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(16));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(16)))
    {
        const uint32_t value = Load32(frame.Address(16));
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, value, thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments + 16);
            const uint32_t flag = Load8(arguments + 12);
            const uint32_t name = Load32(arguments + 8);
            const uint32_t animations = Load32(arguments + 4);
            Store8(frame.Address(7), 0);
            Call(ctx, base, command_script_play_animation, value, commandScript, 0u, 1u, animations, name, flag, point);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: say a line.
// In scripts: "cs_play_line".
//   The script gives: {a line to say}
H3_REPLACE_INT(822CE598, hs_cs_play_line, {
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
            Call(ctx, base, actor_say_prepared_line, actor, commandScript, 1u, Load32(arguments), 0u);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: die.
// In scripts: "cs_die".
//   The script gives: {a number}
H3_REPLACE_INT(822CE768, hs_cs_die, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            const uint32_t number = Load16(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 15u, 1u);
            Store16(command + 2, number);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: die.
// In scripts: "vs_die".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822CE820, hs_vs_die, {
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t number = Load16(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 15u, flag);
            Store16(command + 2, number);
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

// Command to the character that runs this script: set up a gun at a point.
// In scripts: "cs_deploy_turret".
//   The script gives: {a point}
H3_REPLACE_INT(822CE920, hs_cs_deploy_turret, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 22u, 1u);
            Store32(command + 36, point);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: set up a gun at a point.
// In scripts: "vs_deploy_turret".
//   The script gives: {characters, +4 yes or no, +8 a point}
H3_REPLACE_INT(822CE9D8, hs_vs_deploy_turret, {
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
        // The state of its script; without one it doesn't belong to this scene any more
        const uint32_t commandScript = Call(ctx, base, actor_find_command_script, Load32(frame.Address(0)), thread, 1u);
        if (commandScript != kNone)
        {
            const uint32_t point = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 22u, flag);
            Store32(command + 36, point);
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

// Command to the character that runs this script: go near to an object.
// In scripts: "cs_approach".
//   The script gives: {an object, +4 a fraction, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822CEAD8, hs_cs_approach, {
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
            ctx.f1.f64 = Real(arguments + 4);
            ctx.f2.f64 = Real(arguments + 8);
            ctx.f3.f64 = Real(arguments + 12);
            Call(ctx, base, cs_approach, actor, commandScript, 1u, Load32(arguments));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go near to an object.
// In scripts: "vs_approach".
//   The script gives: {characters, +4 yes or no, +8 an object, +12 a fraction, +16 a fraction, +20 a fraction}
H3_REPLACE_INT(822CEBA0, hs_vs_approach, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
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
            ctx.f1.f64 = Real(arguments + 12);
            ctx.f2.f64 = Real(arguments + 16);
            ctx.f3.f64 = Real(arguments + 20);
            Call(ctx, base, cs_approach, value, commandScript, flag, Load32(arguments + 8));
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

// Command to the character that runs this script: go near to the player.
// In scripts: "cs_approach_player".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822CECB0, hs_cs_approach_player, {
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
            ctx.f1.f64 = Real(arguments);
            ctx.f2.f64 = Real(arguments + 4);
            ctx.f3.f64 = Real(arguments + 8);
            Call(ctx, base, cs_approach, actor, commandScript, 1u, kNone);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go near to the player.
// In scripts: "vs_approach_player".
//   The script gives: {characters, +4 yes or no, +8 a fraction, +12 a fraction, +16 a fraction}
H3_REPLACE_INT(822CED78, hs_vs_approach_player, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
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
        const double third = Real(arguments + 16);
        const double second = Real(arguments + 12);
        const double first = Real(arguments + 8);
        Call(ctx, base, command_script_order_begin, commandScript, 21u, flag);
        const uint32_t script = CommandScript(ctx, commandScript);
        // An earlier order of this kind ends first, with what it had switched on (looking and turning)
        if (Load8(script + 372) != 0 || Load32(script + 376) != kNone)
        {
            Store8(script + 372, 0);
            Store32(script + 376, kNone);
            Store8(script + 373, 0);
            Store8(script + 302, 0);
            Store8(script + 288, 0);
        }
        const uint32_t script2 = CommandScript(ctx, commandScript);
        // {+372 (byte) on, +376 whom, +380 to +388 three distances}. Squares, so that nobody has to work out a root later
        Store8(script2 + 372, 1);
        StoreFloat(script2 + 380, Single(first * first));
        StoreFloat(script2 + 384, Single(second * second));
        StoreFloat(script2 + 388, Single(third * third));
        Store32(script2 + 376, kNone);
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

// Command to the character that runs this script: go to a vehicle and get in.
// In scripts: "cs_go_to_vehicle".
//   The script gives: {a vehicle}
H3_REPLACE_INT(822CEF10, hs_cs_go_to_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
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
            const uint32_t vehicle = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 9u, 1u);
            Store32(command + 36, vehicle);
            Store32(command + 40, kNone);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to a vehicle and get in.
// In scripts: "vs_go_to_vehicle".
//   The script gives: {characters, +4 yes or no, +8 a vehicle}
H3_REPLACE_INT(822CEFD0, hs_vs_go_to_vehicle, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t vehicle = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 9u, flag);
            Store32(command + 36, vehicle);
            Store32(command + 40, kNone);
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

// Command to the character that runs this script: go to a vehicle and get in.
// In scripts: "cs_go_to_vehicle".
//   The script gives: {a vehicle, +4 a seat}
H3_REPLACE_INT(822CF0D8, hs_cs_go_to_vehicle_2, {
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
            const uint32_t seat = Load32(arguments + 4);
            const uint32_t vehicle = Load32(arguments);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 9u, 1u);
            Store32(command + 36, vehicle);
            Store32(command + 40, seat);
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: go to a vehicle and get in.
// In scripts: "vs_go_to_vehicle".
//   The script gives: {characters, +4 yes or no, +8 a vehicle, +12 a seat}
H3_REPLACE_INT(822CF198, hs_vs_go_to_vehicle_2, {
    const uint32_t thread = ctx.r4.u32;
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
            const uint32_t seat = Load32(arguments + 12);
            const uint32_t vehicle = Load32(arguments + 8);
            // Give it one more thing to do
            const uint32_t command = Call(ctx, base, command_script_order_begin, commandScript, 9u, flag);
            Store32(command + 36, vehicle);
            Store32(command + 40, seat);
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

// Command to the character that runs this script: move in this way, such as on guard or in a fight.
// In scripts: "cs_movement_mode".
//   The script gives: {a number}
H3_REPLACE_INT(822D2060, hs_cs_movement_mode, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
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
            const uint32_t mode = SignedShort(arguments);
            // There are nine ways to move, each with a name; any other number means none
            const uint32_t modeName = int32_t(mode) >= 0 && int32_t(mode) < 9 ? Load32(kMovementModeNames + (mode << 2)) : kNone;
            Store32(CommandScript(ctx, commandScript) + 348, modeName);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to the character that runs this script: strike at the player.
// In scripts: "cs_player_melee".
//   The script gives: {a number}
H3_REPLACE_INT(822D30F0, hs_cs_player_melee, {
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
            Call(ctx, base, cs_player_melee, actor, 0u, Load32(arguments));
            // The script goes on when it has done that
            Store32(threadData + 8, kWaitsForCharacters);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Command to these characters: strike at the player.
// In scripts: "vs_player_melee".
//   The script gives: {characters, +4 yes or no, +8 a number}
H3_REPLACE_INT(822D31A8, hs_vs_player_melee, {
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
            Call(ctx, base, cs_player_melee, value, 0u, Load32(arguments + 8));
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
