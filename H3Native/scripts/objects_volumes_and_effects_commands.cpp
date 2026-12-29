// Commands of the level scripts for objects, areas, effects and damage.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "game/game_state_layout.h"
#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820DC770, animation_state_keyframes_enabled);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);  // object_wake_physics
H3_GAME_FUNCTION(820E3620, object_set_always_active);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4EE8, object_vitality_pinned);
H3_GAME_FUNCTION(820F5930, object_damage_damage_section);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FC7C8, object_set_persistent);
H3_GAME_FUNCTION(820FC838, object_refresh_clusters);  // object_cinematic_collision
H3_GAME_FUNCTION(820FC8C8, object_add_to_clusters);  // object_set_shadowless
H3_GAME_FUNCTION(820FCCF8, object_scripting_forget);  // object_clear_all_function_variables
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82112918, objects_collect_garbage_now);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821C17D0, volume_test_players_all);
H3_GAME_FUNCTION(821C18A0, trigger_volume_get_objects);
H3_GAME_FUNCTION(82207BF0, garbage_collect_multiplayer);
H3_GAME_FUNCTION(82226228, physics_constants_reset);
H3_GAME_FUNCTION(8222B590, breakable_surfaces_reset);
H3_GAME_FUNCTION(8224DD40, script_thread_find_by_name);
H3_GAME_FUNCTION(8224E988, kill_thread);
H3_GAME_FUNCTION(8224E9F8, scripts_end_all_others);  // kill_active_scripts
H3_GAME_FUNCTION(82262F60, model_find_region);
H3_GAME_FUNCTION(82263D40, list_count_not_dead);
H3_GAME_FUNCTION(822860B0, memory_pool_compact);
H3_GAME_FUNCTION(8228EF98, animation_channel_set_speed);
H3_GAME_FUNCTION(822BA1D8, volume_teleport_players_not_inside);
H3_GAME_FUNCTION(822BA2C8, volume_contains_objects_of_list);
H3_GAME_FUNCTION(822BA5B0, objects_can_see_flag);
H3_GAME_FUNCTION(822BA9F8, object_create_anew);
H3_GAME_FUNCTION(822BAB68, object_create_folder);
H3_GAME_FUNCTION(822BAD20, objects_delete_all_of_kinds);
H3_GAME_FUNCTION(822BB050, object_destroy_folder);
H3_GAME_FUNCTION(822BB190, named_objects_do_for_all_containing);
H3_GAME_FUNCTION(822BB210, object_teleport);
H3_GAME_FUNCTION(822BB498, object_teleport_to_flag);  // object_teleport
H3_GAME_FUNCTION(822BB5C8, effect_new);
H3_GAME_FUNCTION(822BB750, effect_new_at_ai_point);
H3_GAME_FUNCTION(822BB8F8, effect_new_on_object_marker);
H3_GAME_FUNCTION(822BB998, effect_new_on_ground);
H3_GAME_FUNCTION(822BBAB0, damage_new);
H3_GAME_FUNCTION(822BBBC0, damage_objects_effect);
H3_GAME_FUNCTION(822BBC98, damage_object_effect);
H3_GAME_FUNCTION(822BBDA0, damage_objects);
H3_GAME_FUNCTION(822BBE88, damage_object);
H3_GAME_FUNCTION(822BBFF8, damage_players);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);  // object_hide
H3_GAME_FUNCTION(8231BC10, object_set_permutation);
H3_GAME_FUNCTION(8231C1B0, object_change_regions);
H3_GAME_FUNCTION(8231C860, named_object_make);
H3_GAME_FUNCTION(823201B0, objects_collect_children);
H3_GAME_FUNCTION(82330028, object_set_function_variable);
H3_GAME_FUNCTION(823301B0, unit_get_health_share);
H3_GAME_FUNCTION(82330210, object_get_shield);
H3_GAME_FUNCTION(82330270, object_set_shield_effect);
H3_GAME_FUNCTION(82330378, object_at_marker);
H3_GAME_FUNCTION(82330458, object_set_scale_with_children);  // object_set_scale
H3_GAME_FUNCTION(82330508, object_set_velocity);
H3_GAME_FUNCTION(82337520, object_count_missing_markers);
H3_GAME_FUNCTION(82337638, object_cannot_die);
H3_GAME_FUNCTION(82338D48, object_set_hidden_with_children);
H3_GAME_FUNCTION(824FD490, cs_point_get_place);  // player_control_lock_gaze_helper

namespace
{
    using namespace h3::native::scripts;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;

    // Where the addresses of some of the game's tables are

    // Volumes that kill whoever enters them: the game's state has one bit for each, 32 in a word, that says "switched off".
    // This does what a script wants for the volume at `volumeAt` (2 bytes), if it is such a volume.
    void SwitchKillVolume(const PPCContext& ctx, uint32_t volumeAt, bool isOff)
    {
        constexpr uint32_t kVolumeBytes = 68;
        // The level's volumes {.., +64 (2 bytes) which of those that kill it is, or NONE}
        const uint32_t volume = SignedShort(volumeAt);
        if (volume == kNone)
            return;
        const uint32_t killer = SignedShort(Load32(Load32(kScenario) + 612) + volume * kVolumeBytes + 64);
        if (killer == kNone)
            return;
        const uint32_t word = TlsSlot(ctx, tls::kKillVolumes) + uint32_t(int32_t(killer) >> 5) * 4, bit = ShiftBit(killer & 31);
        Store32(word, isOff ? Load32(word) | bit : Load32(word) & ~bit);
    }
}

// What some commands do that have no use in the finished game: nothing. The answer is 0.
// In scripts: "achievements_enable" and "achievements_skip_validation_checks".
//   The script gives: {a text, +4 a text, +8 a number, +12 a number, +16 a number, +20 a fraction, +24 a fraction, +28 a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822D78B0, hs_unimplemented_debug_function, {
    const uint32_t thread = ctx.r4.u32;
    return Answer(ctx, base, thread, 0);
})

// Turns a list of the script variables on the screen on or off, for the developers.
// In scripts: "debug_scripting_globals".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822BC2E8, hs_debug_scripting_globals, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    Store8(kScriptsShowAllVariablesToo, flag);
    if (flag != 0)
        Store8(kScriptsShowAllVariables, 0);
    return Answer(ctx, base, thread, 0);
})

// Shows all script variables on the screen, or none, for the developers.
// In scripts: "debug_scripting_variable_all".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822BC370, hs_debug_scripting_variable_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments);
    Store8(kScriptsShowAllVariables, flag);
    if (flag != 0)
        Store8(kScriptsShowAllVariablesToo, 0);
    return Answer(ctx, base, thread, 0);
})

// Ends all scripts that run at the moment.
// In scripts: "kill_active_scripts".
H3_REPLACE_INT(822BC3F8, hs_kill_active_scripts, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, scripts_end_all_others);
    return Answer(ctx, base, thread, 0);
})

// Gives the number of the thread that runs this script.
// In scripts: "get_executing_running_thread".
//   The script gets: a number
H3_REPLACE_INT(822BC430, hs_get_executing_running_thread, {
    const uint32_t thread = ctx.r4.u32;
    return Answer(ctx, base, thread, Load32(TlsSlot(ctx, tls::kScriptRuntime) + 4));
})

// Ends a script's thread by its number.
// In scripts: "kill_thread".
//   The script gives: {a number}
H3_REPLACE_INT(822BC448, hs_kill_thread, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, kill_thread, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Has the script with this name begun?
// In scripts: "script_started".
//   The script gives: {a text}
//   The script gets: yes or no
H3_REPLACE_INT(822BC4B8, hs_script_started, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t scriptThread = Call(ctx, base, script_thread_find_by_name, Load32(arguments));
    uint32_t yes = 0;
    if (scriptThread != kNone)
    {
        const uint32_t threadData = ThreadData(ctx, scriptThread);
        // +8 is when it goes on; -2 means that it waits for ever, until another script wakes it. The bit 0x20 at +29 counts as begun, too
        if (Load32(threadData + 8) != 0xFFFFFFFE || (uint32_t(Load8(threadData + 29)) & 0x20) != 0)
            yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Turns on a volume that kills whoever enters it.
// In scripts: "kill_volume_enable".
//   The script gives: {a trigger volume}
H3_REPLACE_INT(822BC668, hs_kill_volume_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    SwitchKillVolume(ctx, arguments, false);
    return Answer(ctx, base, thread, 0);
})

// Turns off a volume that kills whoever enters it.
// In scripts: "kill_volume_disable".
//   The script gives: {a trigger volume}
H3_REPLACE_INT(822BC740, hs_kill_volume_disable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    SwitchKillVolume(ctx, arguments, true);
    return Answer(ctx, base, thread, 0);
})

// Brings the players who aren't in a trigger volume to a marked place, so that nobody stays behind.
// In scripts: "volume_teleport_players_not_inside".
//   The script gives: {a trigger volume, +4 a marked place}
H3_REPLACE_INT(822BC818, hs_volume_teleport_players_not_inside, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, volume_teleport_players_not_inside, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Are all these objects inside a trigger volume?
// In scripts: "volume_test_objects_all".
//   The script gives: {a trigger volume, +4 a list of objects}
//   The script gets: yes or no
H3_REPLACE_INT(822BC988, hs_volume_test_objects_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, volume_contains_objects_of_list, uint32_t(Load16(arguments)), Load32(arguments + 4), 1u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Are all players inside a trigger volume?
// In scripts: "volume_test_players_all".
//   The script gives: {a trigger volume}
//   The script gets: yes or no
H3_REPLACE_INT(822BCAF8, hs_volume_test_players_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, volume_test_players_all, SignedShort(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Gives a list of all objects in a trigger volume.
// In scripts: "volume_return_objects".
//   The script gives: {a trigger volume}
//   The script gets: a list of objects
H3_REPLACE_INT(822BCB78, hs_volume_return_objects, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, trigger_volume_get_objects, SignedShort(arguments), kNone);
    return Answer(ctx, base, thread, result);
})

// Gives a list of the objects in a trigger volume that are of certain types; each type is one bit.
// In scripts: "volume_return_objects_by_type".
//   The script gives: {a trigger volume, +4 a number}
//   The script gets: a list of objects
H3_REPLACE_INT(822BCBF0, hs_volume_return_objects_by_type, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, trigger_volume_get_objects, SignedShort(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, result);
})

// How many objects are in a list?
// In scripts: "list_count".
//   The script gives: {a list of objects}
//   The script gets: a number
H3_REPLACE_INT(822BCDF0, hs_list_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t list = Load32(arguments);
    const uint32_t chosen = list != kNone ? uint32_t(Load16(TlsElement(ctx, tls::kObjectLists, list, 12) + 6)) : 0;
    return Answer(ctx, base, thread, ShortAsWord(chosen));
})

// How many objects in a list are still alive?
// In scripts: "list_count_not_dead".
//   The script gives: {a list of objects}
//   The script gets: a number
H3_REPLACE_INT(822BCE98, hs_list_count_not_dead, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t notDead = Call(ctx, base, list_count_not_dead, Load32(arguments));
    return Answer(ctx, base, thread, ShortAsWord(notDead));
})

// Plays an effect at a marked place.
// In scripts: "effect_new".
//   The script gives: {an effect, +4 a marked place}
H3_REPLACE_INT(822BCF10, hs_effect_new, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, effect_new, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Plays an effect at one of several points, by chance.
// In scripts: "effect_new_random".
//   The script gives: {an effect, +4 a point}
H3_REPLACE_INT(822BCF80, hs_effect_new_random, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t effect = Load32(arguments);
    if (effect != kNone && Load32(kScenarioTagNumber) != kNone)
    {
        const uint32_t point = SignedShort(arguments + 4);
        if (int32_t(point) >= 0)
        {
            // The level's sets of points {how many, +4 where, 52 bytes each}; +32 is how many points a set has
            const uint32_t sets = Load32(Load32(kScenario) + 1064);
            if (int32_t(point) < int32_t(Load32(sets)))
            {
                const uint32_t count = Load32(Load32(sets + 4) + point * 52 + 32);
                if (int32_t(count) > 0)
                {
                    // The game's own next random number; its upper half says which of the points (0 to how many - 1)
                    const uint32_t oldSeed = Load32(TlsSlot(ctx, tls::kRandomState));
                    const uint32_t scaledSeed = oldSeed * 0x19660D;
                    const uint32_t newSeed = scaledSeed + 0x3C6EF35F;
                    Store32(TlsSlot(ctx, tls::kRandomState), newSeed);
                    // The set in the upper half, the point in the lower one
                    Call(ctx, base, effect_new_at_ai_point, effect, (((newSeed >> 16) * Signed16(count)) >> 16) | (point << 16));
                }
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Plays an effect at a point.
// In scripts: "effect_new_at_ai_point".
//   The script gives: {an effect, +4 a point}
H3_REPLACE_INT(822BD088, hs_effect_new_at_ai_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, effect_new_at_ai_point, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Plays an effect at a marked place on an object.
// In scripts: "effect_new_on_object_marker".
//   The script gives: {an effect, +4 an object, +8 a name}
H3_REPLACE_INT(822BD0F8, hs_effect_new_on_object_marker, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, effect_new_on_object_marker, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Plays an effect on the ground below an object.
// In scripts: "effect_new_on_ground".
//   The script gives: {an effect, +4 an object}
H3_REPLACE_INT(822BD170, hs_effect_new_on_ground, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, effect_new_on_ground, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Does damage at a marked place.
// In scripts: "damage_new".
//   The script gives: {a kind of damage, +4 a marked place}
H3_REPLACE_INT(822BD1E0, hs_damage_new, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, damage_new, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Does a certain kind of damage to an object.
// In scripts: "damage_object_effect".
//   The script gives: {a kind of damage, +4 an object}
H3_REPLACE_INT(822BD250, hs_damage_object_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, damage_object_effect, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Does a certain kind of damage to all objects of a list.
// In scripts: "damage_objects_effect".
//   The script gives: {a kind of damage, +4 a list of objects}
H3_REPLACE_INT(822BD2C0, hs_damage_objects_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, damage_objects_effect, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Does this much damage to a part of an object.
// In scripts: "damage_object".
//   The script gives: {an object, +4 a name, +8 a fraction}
H3_REPLACE_INT(822BD330, hs_damage_object, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, damage_object, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Does this much damage to a part of each object of a list.
// In scripts: "damage_objects".
//   The script gives: {a list of objects, +4 a name, +8 a fraction}
H3_REPLACE_INT(822BD3A8, hs_damage_objects, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, damage_objects, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Does a certain kind of damage to all players.
// In scripts: "damage_players".
//   The script gives: {a kind of damage}
H3_REPLACE_INT(822BD420, hs_damage_players, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, damage_players, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Makes an object that the level's makers have placed, unless it is there already.
// In scripts: "object_create".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822BD588, hs_object_create, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = Load16(arguments);
    if (placed != 0xFFFF)
        Call(ctx, base, named_object_make, placed, 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Makes one more of an object that the level's makers have placed.
// In scripts: "object_create_clone".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822BD608, hs_object_create_clone, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = Load16(arguments);
    if (placed != 0xFFFF)
        Call(ctx, base, named_object_make, placed, 1u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Makes an object that the level's makers have placed, new: one that is there goes away first.
// In scripts: "object_create_anew".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822BD688, hs_object_create_anew, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_create_anew, uint32_t(Load16(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Makes an object that the level's makers have placed, only if it isn't there.
// In scripts: "object_create_if_necessary".
//   The script gives: {an object of the level}
H3_REPLACE_INT(822BD6F8, hs_object_create_if_necessary, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t placed = SignedShort(arguments);
    if (placed != kNone && (int32_t(placed) < 0 || int32_t(placed) >= 2048 || Load32((placed << 2) + TlsSlot(ctx, tls::kNamedObjects)) == kNone))
        Call(ctx, base, named_object_make, uint32_t(Load16(arguments)), 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Makes all placed objects whose names contain this text.
// In scripts: "object_create_containing".
//   The script gives: {a text}
H3_REPLACE_INT(822BD7A8, hs_object_create_containing, {
    constexpr uint32_t kPlace = 0x822BA9B8;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, named_objects_do_for_all_containing, Load32(arguments), kPlace);
    return Answer(ctx, base, thread, 0);
})

// Makes one more of all placed objects whose names contain this text.
// In scripts: "object_create_clone_containing".
//   The script gives: {a text}
H3_REPLACE_INT(822BD820, hs_object_create_clone_containing, {
    constexpr uint32_t kPlace = 0x822BA9D8;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, named_objects_do_for_all_containing, Load32(arguments), kPlace);
    return Answer(ctx, base, thread, 0);
})

// Makes all placed objects whose names contain this text new.
// In scripts: "object_create_anew_containing".
//   The script gives: {a text}
H3_REPLACE_INT(822BD898, hs_object_create_anew_containing, {
    constexpr uint32_t kObjectCreateAnew = 0x822BA9F8;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, named_objects_do_for_all_containing, Load32(arguments), kObjectCreateAnew);
    return Answer(ctx, base, thread, 0);
})

// Makes all placed objects of a folder new.
// In scripts: "object_create_folder_anew".
//   The script gives: {a folder}
// (name unconfirmed)
H3_REPLACE_INT(822BD910, hs_object_create_folder_anew, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_create_folder, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Takes away an object.
// In scripts: "mp_object_destroy" and "object_destroy".
//   The script gives: {an object}
H3_REPLACE_INT(822DC670, hs_object_destroy_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t result = Call(ctx, base, object_involves_player, object);
        if (!True(result))
            Call(ctx, base, object_delete, object);
    }
    return Answer(ctx, base, thread, 0);
})

// Takes away all objects whose names contain this text.
// In scripts: "object_destroy_containing".
//   The script gives: {a text}
H3_REPLACE_INT(822BD980, hs_object_destroy_containing, {
    constexpr uint32_t kPlace = 0x822BACA8;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, named_objects_do_for_all_containing, Load32(arguments), kPlace);
    return Answer(ctx, base, thread, 0);
})

// Takes away all objects of the level.
// In scripts: "object_destroy_all".
H3_REPLACE_INT(822BD9F8, hs_object_destroy_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, objects_delete_all_of_kinds, kNone);
    return Answer(ctx, base, thread, 0);
})

// Takes away all objects of certain types; each type is one bit.
// In scripts: "object_destroy_type_mask".
//   The script gives: {a number}
H3_REPLACE_INT(822BDA38, hs_object_destroy_type_mask, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, objects_delete_all_of_kinds, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Takes away all objects that are made from this definition.
// In scripts: "objects_delete_by_definition".
//   The script gives: {an object definition}
H3_REPLACE_INT(822BDAA8, hs_objects_delete_by_definition, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t definition = Load32(arguments);
    Store32(frame.Address(0), 0);
    // Prepares the way through all objects: every kind (NONE), without other conditions
    Store32(frame.Address(24), 0x86868686);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(4), kNone);
    Store32(frame.Address(20), kNone);
    // +0 is the object's data, which begins with its definition, +20 its number
    while (True(Call(ctx, base, object_iterator_next, frame.Address(0))))
    {
        if (Load32(Load32(frame.Address(0))) == definition)
            Call(ctx, base, object_delete, Load32(frame.Address(20)));
    }
    // Deletes at once what is only marked until now, and tidies up the memory for objects
    Call(ctx, base, objects_collect_garbage_now);
    Call(ctx, base, memory_pool_compact, TlsSlot(ctx, tls::kObjectPool));
    return Answer(ctx, base, thread, 0);
})

// Takes away all objects of a folder.
// In scripts: "object_destroy_folder".
//   The script gives: {a folder}
H3_REPLACE_INT(822BDBA0, hs_object_destroy_folder, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_destroy_folder, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Hides an object, or shows it again.
// In scripts: "object_hide".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BDC10, hs_object_hide, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
        Call(ctx, base, object_set_hidden, object, uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// An object doesn't throw a shadow, or does again.
// In scripts: "object_set_shadowless".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BDC90, hs_object_set_shadowless, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    constexpr uint32_t kNoShadow = 0x10000;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        // What hangs on something else has no shadow of its own: goes up (+16) to the outermost object
        uint32_t outermost = object;
        for (uint32_t above = object; above != kNone; above = Load32(Data(ctx, above) + 16))
            outermost = above;
        // +4 has its bits. Then the object is entered anew, because what is drawn depends on it
        const uint32_t data = Data(ctx, outermost), oldBits = Load32(data + 4);
        Store32(data + 4, Load8(arguments + 4) != 0 ? oldBits | kNoShadow : oldBits & ~kNoShadow);
        Call(ctx, base, object_add_to_clusters, outermost);
    }
    return Answer(ctx, base, thread, 0);
})

// Sets one of the numbers with which scripts can steer how objects look.
// In scripts: "object_function_set".
//   The script gives: {a number, +4 a fraction}
H3_REPLACE_INT(822BDE10, hs_object_function_set, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t which = Load32(arguments);
    const double wanted = Real(arguments + 4);
    // There are four of them; keeps the number between 0 and 1
    if (int32_t(which) >= 0 && which < 4)
    {
        const double zero = Real(kZero);
        double pinned = zero;
        if (wanted > zero)
        {
            const double one = Real(kOne);
            pinned = one;
            if (wanted < one)
                pinned = wanted;
        }
        // They lie from +568 on (142 words)
        StoreFloat(((which + 142) << 2) + TlsSlot(ctx, tls::kObjectGlobals), pinned);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets one of the numbers with which an object steers its looks go to a value over some time.
// In scripts: "object_set_function_variable".
//   The script gives: {an object, +4 a name, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822BDEC8, hs_object_set_function_variable, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    ctx.f2.f64 = Real(arguments + 12);
    Call(ctx, base, object_set_function_variable, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Gives one of the numbers with which an object steers its looks back to the object.
// In scripts: "object_clear_function_variable".
//   The script gives: {an object, +4 a name}
H3_REPLACE_INT(822BDF40, hs_object_clear_function_variable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments), name = Load32(arguments + 4);
    if (object != kNone && name != 0 && name != kNone)
    {
        // 32 places: first their descriptions (20 bytes each, beginning with the name), from +640 on the objects. kNone makes a place free
        constexpr uint32_t kPlaces = 32, kDescriptionBytes = 20;
        const uint32_t descriptions = TlsSlot(ctx, tls::kObjectScripting), owners = descriptions + 640;
        for (uint32_t i = 0; i < kPlaces; i++)
            if (Load32(owners + i * 4) == object && Load32(descriptions + i * kDescriptionBytes) == name)
                Store32(owners + i * 4, kNone);
    }
    return Answer(ctx, base, thread, 0);
})

// Gives all the numbers with which an object steers its looks back to the object.
// In scripts: "object_clear_all_function_variables".
//   The script gives: {an object}
H3_REPLACE_INT(822BE010, hs_object_clear_all_function_variables, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_scripting_forget, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// An object doesn't move by itself in the physics, or does again.
// In scripts: "object_dynamic_simulation_disable".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BE080, hs_object_dynamic_simulation_disable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments), isWished = Load8(arguments + 4);
    if (object != kNone)
    {
        constexpr uint32_t kStaysStill = 64;
        const uint32_t data = Data(ctx, object), bits = Load32(data + 172), was = (bits & kStaysStill) != 0 ? 1 : 0;
        Store32(data + 172, isWished != 0 ? bits | kStaysStill : bits & ~kStaysStill);
        // Only if it changes, the object's body is made anew in the physics
        if (was != isWished)
            Call(ctx, base, object_restart_body, object, 0u);
    }
    return Answer(ctx, base, thread, 0);
})

// Turns the fields of an object on or off, such as one that lifts others up.
// In scripts: "object_set_phantom_power".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BE150, hs_object_set_phantom_power, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t oldBits = Load32(data + 172);
        // Bit 4096 at +172: on
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 172, oldBits | 4096);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 172, oldBits & 0xFFFFEFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Wakes an object up in the physics, so that it can move and fall.
// In scripts: "object_wake_physics".
//   The script gives: {an object}
H3_REPLACE_INT(822BE200, hs_object_wake_physics, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
        Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    return Answer(ctx, base, thread, 0);
})

// Somebody can't shoot, or can again.
// In scripts: "object_set_ranged_attack_inhibited".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BE278, hs_object_set_ranged_attack_inhibited, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    constexpr uint32_t kInhibited = 2;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        // +21 has bits that stop somebody from doing things; this one is for shooting
        const uint32_t data = Data(ctx, object), oldBits = Load8(data + 21);
        Store8(data + 21, Load8(arguments + 4) != 0 ? oldBits | kInhibited : oldBits & ~kInhibited);
    }
    return Answer(ctx, base, thread, 0);
})

// Somebody can't strike, or can again.
// In scripts: "object_set_melee_attack_inhibited".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BE328, hs_object_set_melee_attack_inhibited, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    constexpr uint32_t kInhibited = 1;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        // +21 has bits that stop somebody from doing things; this one is for striking
        const uint32_t data = Data(ctx, object), oldBits = Load8(data + 21);
        Store8(data + 21, Load8(arguments + 4) != 0 ? oldBits | kInhibited : oldBits & ~kInhibited);
    }
    return Answer(ctx, base, thread, 0);
})

// How much health does an object have, 0 to 1?
// In scripts: "object_get_health" and "unit_get_health".
//   The script gives: {an object}
//   The script gets: a fraction
H3_REPLACE_INT(822BE3D8, hs_object_get_health_etc, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, unit_get_health_share, Load32(arguments));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// How strong is an object's shield, 0 to 1?
// In scripts: "object_get_shield" and "unit_get_shield".
//   The script gives: {an object}
//   The script gets: a fraction
H3_REPLACE_INT(822BE448, hs_object_get_shield_etc, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_get_shield, Load32(arguments));
    const double number = ctx.f1.f64;
    return Answer(ctx, base, thread, RealAsWord(number));
})

// Shows the effect of a hit shield on an object, this strongly and for this long.
// In scripts: "object_set_shield_effect".
//   The script gives: {an object, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822BE4B8, hs_object_set_shield_effect, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    Call(ctx, base, object_set_shield_effect, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Takes an object out of the physics, or puts it back.
// In scripts: "object_set_physics".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BE530, hs_object_set_physics, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t oldBits = Load32(data + 172);
        // Bit 256 at +172 means "not in the physics", so it is set when the script says no
        if (Load8(arguments + 4) == 0)
        {
            Store32(data + 172, oldBits | 256);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 172, oldBits & 0xFFFFFEFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Gives the object on which another one hangs or in which it sits.
// In scripts: "object_get_parent".
//   The script gives: {an object}
//   The script gets: an object
H3_REPLACE_INT(822BE5E0, hs_object_get_parent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const uint32_t chosen = object != kNone ? Load32(Data(ctx, object) + 16) : kNone;
    return Answer(ctx, base, thread, chosen);
})

// Fastens an object to another one, each at one of its named places.
// In scripts: "objects_attach".
//   The script gives: {an object, +4 a name, +8 an object, +12 a name}
H3_REPLACE_INT(822BE670, hs_objects_attach, {
    constexpr uint32_t kWeaponsAndEquipment = 1 << 2 | 1 << 3;  // kinds of objects, one bit each
    constexpr uint32_t kWasMovedByScript = 2048;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments), hung = Load32(arguments + 8);
    // Only if it doesn't hang on something already (+16)
    if (object != kNone && hung != kNone && Load32(Data(ctx, hung) + 16) == kNone)
    {
        // Nothing may hang on itself, not even over others: goes up from the first object to the outermost one
        uint32_t outermost = object;
        for (uint32_t above = object; above != kNone; above = Load32(Data(ctx, above) + 16))
            outermost = above;
        // Weapons and equipment only as long as nobody carries them (+353)
        const uint32_t data = Data(ctx, hung);
        const bool isCarried = (ShiftBit(Signed8(Load8(data + 154))) & kWeaponsAndEquipment) != 0 && Load8(data + 353) != 0;
        if (outermost != hung && !isCarried)
        {
            Call(ctx, base, object_attach_to_marker, object, Load32(arguments + 4), hung, Load32(arguments + 12));
            // It worked: note that a script did it
            if (Load32(data + 16) == object)
                Call(ctx, base, object_changed, hung, kWasMovedByScript);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Gives the object that hangs at a marked place of another one.
// In scripts: "object_at_marker".
//   The script gives: {an object, +4 a name}
//   The script gets: an object
H3_REPLACE_INT(822BE780, hs_object_at_marker, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, object_at_marker, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, result);
})

// Takes one object off another.
// In scripts: "objects_detach".
//   The script gives: {an object, +4 an object}
H3_REPLACE_INT(822BE7F0, hs_objects_detach, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const uint32_t hung = Load32(arguments + 4);
    if (object != kNone && hung != kNone && Load32(Data(ctx, hung) + 16) == object)
        Call(ctx, base, objects_detach, hung);
    return Answer(ctx, base, thread, 0);
})

// Makes an object larger or smaller, over some ticks.
// In scripts: "object_set_scale".
//   The script gives: {an object, +4 a fraction, +8 a number}
H3_REPLACE_INT(822BE898, hs_object_set_scale, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, object_set_scale_with_children, Load32(arguments), 0u, uint32_t(Load16(arguments + 8)));
    return Answer(ctx, base, thread, 0);
})

// Lets an object move with this speed.
// In scripts: "object_set_velocity".
//   The script gives: {an object, +4 a fraction}
H3_REPLACE_INT(822BE910, hs_object_set_velocity, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Only forward, as the object is turned now: the speeds to the left and up are 0
    const double zero = Real(kZero);
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = zero;
    ctx.f3.f64 = zero;
    Call(ctx, base, object_set_velocity, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Sets how hard it is to make an object turn, in the physics.
// In scripts: "object_set_inertia_tensor_scale".
//   The script gives: {an object, +4 a fraction}
H3_REPLACE_INT(822BE990, hs_object_set_inertia_tensor_scale, {
    constexpr uint32_t kStepsPerOne = 0x82032900;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const double scale = Real(arguments + 4);
    if (object != kNone)
    {
        const double steps = Real(kStepsPerOne);
        const uint32_t data = Data(ctx, object);
        // Stored in one byte, in steps of 1/20. 0 means "as usual", therefore a very small number becomes 1
        const double exact = Single(scale * steps);
        const uint32_t wanted = uint32_t(ppc::Fctiwz(exact));
        if (wanted == 0)
        {
            if (!(scale > Real(kZero)))
            {
                Store8(data + 182, wanted);
                // .. and the body is made anew in the physics
                Call(ctx, base, object_restart_body, object, 0u);
                return Answer(ctx, base, thread, 0);
            }
            Store8(data + 182, 1);
            Call(ctx, base, object_restart_body, object, 0u);
            return Answer(ctx, base, thread, 0);
        }
        if (int32_t(wanted) < 0)
        {
            Store8(data + 182, 0);
            Call(ctx, base, object_restart_body, object, 0u);
            return Answer(ctx, base, thread, 0);
        }
        // What is negative counts as 0, what is too large as 255
        const uint32_t atMost = int32_t(wanted) > 255 ? 255 : wanted;
        Store8(data + 182, atMost);
        Call(ctx, base, object_restart_body, object, 0u);
    }
    return Answer(ctx, base, thread, 0);
})

// Sets how much an object is hurt when it bumps into something.
// In scripts: "object_set_collision_damage_armor_scale".
//   The script gives: {an object, +4 a fraction}
H3_REPLACE_INT(822BEA88, hs_object_set_collision_damage_armor_scale, {
    constexpr uint32_t kStepsPerOne = 0x82032900;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const double scale = Real(arguments + 4);
    if (object != kNone)
    {
        const double steps = Real(kStepsPerOne);
        const uint32_t data = Data(ctx, object);
        // Stored in one byte, in steps of 1/20. 0 means "as usual", therefore a very small number becomes 1
        const double exact = Single(scale * steps);
        const uint32_t wanted = uint32_t(ppc::Fctiwz(exact));
        if (wanted == 0)
        {
            if (!(scale > Real(kZero)))
            {
                Store8(data + 183, wanted);
                return Answer(ctx, base, thread, 0);
            }
            Store8(data + 183, 1);
            return Answer(ctx, base, thread, 0);
        }
        if (int32_t(wanted) < 0)
        {
            Store8(data + 183, 0);
            return Answer(ctx, base, thread, 0);
        }
        // What is negative counts as 0, what is too large as 255
        const uint32_t atMost = int32_t(wanted) > 255 ? 255 : wanted;
        Store8(data + 183, atMost);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets an object move with this speed.
// In scripts: "object_set_velocity".
//   The script gives: {an object, +4 a fraction, +8 a fraction, +12 a fraction}
H3_REPLACE_INT(822BEB70, hs_object_set_velocity_2, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    ctx.f3.f64 = Real(arguments + 12);
    Call(ctx, base, object_set_velocity, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets an object go away as soon as its part of the level isn't active any more.
// In scripts: "object_set_deleted_when_deactivated".
//   The script gives: {an object}
H3_REPLACE_INT(822BEBF0, hs_object_set_deleted_when_deactivated, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        Store32(data + 4, Load32(data + 4) | 0x20000);
    }
    return Answer(ctx, base, thread, 0);
})

// How many of an object's parts that one can aim at are destroyed?
// In scripts: "object_model_targets_destroyed".
//   The script gives: {an object, +4 a name}
//   The script gets: a number
H3_REPLACE_INT(822BED18, hs_object_model_targets_destroyed, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, object_count_missing_markers, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Damages one part of an object.
// In scripts: "object_damage_damage_section".
//   The script gives: {an object, +4 a name, +8 a fraction}
H3_REPLACE_INT(822BED98, hs_object_damage_damage_section, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, object_damage_damage_section, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// An object can't die, or can again.
// In scripts: "object_cannot_die".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BEE10, hs_object_cannot_die, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_cannot_die, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Has an object that can't die lost as much health as it can lose?
// In scripts: "object_vitality_pinned".
//   The script gives: {an object}
//   The script gets: yes or no
H3_REPLACE_INT(822BEE80, hs_object_vitality_pinned, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, object_vitality_pinned, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Takes away bodies and things that nobody needs, when that is possible.
// In scripts: "garbage_collect_now".
H3_REPLACE_INT(822BEEF8, hs_garbage_collect_now, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 1, 1);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 2, 0);
    return Answer(ctx, base, thread, 0);
})

// Takes away bodies and things that nobody needs at once, even if a player sees it.
// In scripts: "garbage_collect_unsafe".
H3_REPLACE_INT(822BEF20, hs_garbage_collect_unsafe, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 1, 1);
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 2, 1);
    return Answer(ctx, base, thread, 0);
})

// Takes away things that nobody needs, by the rules of multiplayer.
// In scripts: "garbage_collect_multiplayer".
H3_REPLACE_INT(822BEF48, hs_garbage_collect_multiplayer, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, garbage_collect_multiplayer);
    return Answer(ctx, base, thread, 0);
})

// The objects of a list can't be damaged any more.
// In scripts: "object_cannot_take_damage".
//   The script gives: {a list of objects}
H3_REPLACE_INT(822BEF80, hs_object_cannot_take_damage, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_set_hidden_with_children, Load32(arguments), 0u);
    return Answer(ctx, base, thread, 0);
})

// The objects of a list can be damaged again.
// In scripts: "object_can_take_damage".
//   The script gives: {a list of objects}
H3_REPLACE_INT(822BEFF0, hs_object_can_take_damage, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_set_hidden_with_children, Load32(arguments), 1u);
    return Answer(ctx, base, thread, 0);
})

// Draws an object with all its details during a cinematic, or not.
// In scripts: "object_cinematic_lod".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BF060, hs_object_cinematic_lod, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t oldBits = Load32(data + 4);
        // Bit 0x80000 at +4: with all details
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 4, oldBits | 0x80000);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 4, oldBits & 0xFFF7FFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets others bump into an object during a cinematic, or not.
// In scripts: "object_cinematic_collision".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BF110, hs_object_cinematic_collision, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t oldBits = Load32(data + 4);
        // Bit 0x100000 at +4: others can bump into it. Then the object is entered anew with the bodies that can be hit
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 4, oldBits | 0x100000);
            Call(ctx, base, object_refresh_clusters, object);
            return Answer(ctx, base, thread, 0);
        }
        // No: the bit goes away, and the object is entered anew as well
        Store32(data + 4, oldBits & 0xFFEFFFFF);
        Call(ctx, base, object_refresh_clusters, object);
    }
    return Answer(ctx, base, thread, 0);
})

// Draws an object during a cinematic even if the game thinks that nobody sees it, or not.
// In scripts: "object_cinematic_visibility".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822BF1C8, hs_object_cinematic_visibility, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t oldBits = Load32(data + 4);
        // Bit 0x200000 at +4: always drawn
        if (Load8(arguments + 4) != 0)
        {
            Store32(data + 4, oldBits | 0x200000);
            return Answer(ctx, base, thread, 0);
        }
        Store32(data + 4, oldBits & 0xFFDFFFFF);
    }
    return Answer(ctx, base, thread, 0);
})

// Puts an object at a marked place.
// In scripts: "object_teleport".
//   The script gives: {an object, +4 a marked place}
H3_REPLACE_INT(822BF358, hs_object_teleport, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_teleport_to_flag, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Puts an object at a point.
// In scripts: "object_teleport_to_ai_point".
//   The script gives: {an object, +4 a point}
H3_REPLACE_INT(822BF3C8, hs_object_teleport_to_ai_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const uint32_t result = Call(ctx, base, cs_point_get_place, Load32(arguments + 4), frame.Address(32), frame.Address(16),
        frame.Address(0));
    if (True(result))
        Call(ctx, base, object_teleport, object, frame.Address(32), frame.Address(16), frame.Address(0), 1u);
    return Answer(ctx, base, thread, 0);
})

// Turns an object the way in which a marked place looks.
// In scripts: "object_set_facing".
//   The script gives: {an object, +4 a marked place}
H3_REPLACE_INT(822BF478, hs_object_set_facing, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flagPlace = SignedShort(arguments + 4);
    const uint32_t object = Load32(arguments);
    // The level's marked places: 28 bytes each {.., +8 the place, +20 two angles}
    const uint32_t flags = Load32(Load32(kScenario) + 1076);
    const uint32_t offset = flagPlace * 28;
    const uint32_t flagData = offset + flags;
    // The angles become a direction, and to that one the direction "up" is worked out; then the object is put there
    Call(ctx, base, vector3d_from_angles, frame.Address(0), flagData + 20);
    Call(ctx, base, vector3d_up_perpendicular, frame.Address(0), frame.Address(16));
    Call(ctx, base, object_teleport, object, flagData + 8, frame.Address(0), frame.Address(16), 0u);
    return Answer(ctx, base, thread, 0);
})

// Sets how full an object's shield is, 0 to 1.
// In scripts: "object_set_shield_normalized".
//   The script gives: {an object, +4 a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822BF528, hs_object_set_shield_normalized, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // +244 is how strong the full shield is, +252 how strong it is now, against the full one
    if (const uint32_t object = Load32(arguments); object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        StoreFloat(data + 252, Single(Real(data + 244) * ClampToUnit(Real(arguments + 4))));
    }
    return Answer(ctx, base, thread, 0);
})

// An object's shield begins to fill up again only after this many seconds.
// In scripts: "object_set_shield_stun".
//   The script gives: {an object, +4 a fraction}
// (name unconfirmed)
H3_REPLACE_INT(822BF5F8, hs_object_set_shield_stun, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const double seconds = Real(arguments + 4);
        // Seconds into ticks (the clock has the ticks per second at +4), rounded
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        const uint32_t data = Data(ctx, object);
        const double half = Real(kHalf);
        uint32_t ticks = 0;
        const double ticksPerSecondWide = double(int32_t(ticksPerSecond));
        const double rate = Single(ticksPerSecondWide);
        const double exactTicks = rate * seconds;
        const double roundedTicks = Single(exactTicks + half);
        const uint32_t wantedTicks = uint32_t(ppc::Fctiwz(roundedTicks));
        // The number is stored in 2 bytes: 0 to 32766
        if (int32_t(wantedTicks) > 0)
            ticks = int32_t(wantedTicks) >= 32766 ? 0x7FFE : wantedTicks;
        Store16(data + 272, ticks);
    }
    return Answer(ctx, base, thread, 0);
})

// An object's shield never fills again by itself.
// In scripts: "object_set_shield_stun_infinite".
//   The script gives: {an object}
H3_REPLACE_INT(822BF6E8, hs_object_set_shield_stun_infinite, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
        Store16(Data(ctx, object) + 272, 0x7FFF);
    return Answer(ctx, base, thread, 0);
})

// Chooses how a part of an object looks, by name.
// In scripts: "object_set_permutation".
//   The script gives: {an object, +4 a name, +8 a name}
H3_REPLACE_INT(822BF780, hs_object_set_permutation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
        Call(ctx, base, object_set_permutation, object, Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Sets how one part of an object looks, such as whole or broken.
// In scripts: "object_set_region_state".
//   The script gives: {an object, +4 a name, +8 a state of its parts}
H3_REPLACE_INT(822BF800, hs_object_set_region_state, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        // The object's model; it knows which part has this name
        const uint32_t model = Load32(TagData(Load32(Data(ctx, object))) + 64);
        if (model != kNone)
        {
            const uint32_t state = SignedShort(arguments + 8);
            const uint32_t region = Call(ctx, base, model_find_region, model, Load32(arguments + 4));
            Call(ctx, base, object_change_regions, object, region, state, 1u);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Can one of these objects see a marked place within this angle?
// In scripts: "objects_can_see_flag".
//   The script gives: {a list of objects, +4 a marked place, +8 a fraction}
//   The script gets: yes or no
H3_REPLACE_INT(822BF958, hs_objects_can_see_flag, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    const uint32_t canSeeFlag = Call(ctx, base, objects_can_see_flag, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, FlagAsWord(canSeeFlag));
})

// Sets the physics' numbers back to what is usual.
// In scripts: "physics_constants_reset".
H3_REPLACE_INT(822BFD08, hs_physics_constants_reset, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, physics_constants_reset);
    return Answer(ctx, base, thread, 0);
})

// Sets how strongly everything falls, compared with what is usual.
// In scripts: "physics_set_gravity".
//   The script gives: {a fraction}
H3_REPLACE_INT(822BFD40, hs_physics_set_gravity, {
    constexpr uint32_t kPlace = 0x82035894;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants), Single(Real(arguments) * Real(kPlace)));
    return Answer(ctx, base, thread, 0);
})

// Lets the whole physics move with this speed, as inside a ship.
// In scripts: "physics_set_velocity_frame".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822BFDC8, hs_physics_set_velocity_frame, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The speed along x, y and z; from +12 on
    const double z = Real(arguments + 8);
    const double y = Real(arguments + 4);
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 12, Real(arguments));
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 16, y);
    StoreFloat(TlsSlot(ctx, tls::kPhysicsConstants) + 20, z);
    return Answer(ctx, base, thread, 0);
})

// For this many seconds nothing holds characters to the ground when they run over a hill's top.
// In scripts: "physics_disable_character_ground_adhesion_forces".
//   The script gives: {a fraction}
H3_REPLACE_INT(822BFE58, hs_physics_disable_character_ground_adhesion_forces, {
    constexpr uint32_t kLongest = 0x82024264;  // 5.0
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double wanted = Real(arguments);
    const double zero = Real(kZero);
    // At least 0, at most 5 seconds
    double seconds = zero;
    if (wanted > zero)
    {
        const double longest = Real(kLongest);
        seconds = longest;
        if (wanted < longest)
            seconds = wanted;
    }
    // Seconds into ticks (rounded), and from now on: the tick at which it ends is at +24
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const double half = Real(kHalf);
    // Round it to the nearest whole number
    Store32(TlsSlot(ctx, tls::kPhysicsConstants) + 24,
        (uint32_t(ppc::Fctiwz(Single(Single(double(int32_t(ticksPerSecond))) * seconds + half)))) + now);
    return Answer(ctx, base, thread, 0);
})

// Lets glass and the like break, or not.
// In scripts: "breakable_surfaces_enable".
//   The script gives: {yes or no}
H3_REPLACE_INT(822BFF38, hs_breakable_surfaces_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kBreakableSurfaces), Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Makes all broken glass whole again.
// In scripts: "breakable_surfaces_reset".
H3_REPLACE_INT(822BFFB0, hs_breakable_surfaces_reset, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, breakable_surfaces_reset);
    return Answer(ctx, base, thread, 0);
})

// Lets objects stay in the last frame of an animation that a script has begun.
// In scripts: "object_set_custom_animations_hold_on_last_frame".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C1A20, hs_object_set_custom_animations_hold_on_last_frame, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 584, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets the head keep still while a character speaks in an animation.
// In scripts: "object_set_custom_animations_prevent_lipsync_head_movement".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C1A98, hs_object_set_custom_animations_prevent_lipsync_head_movement, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kObjectGlobals) + 585, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Gives the character that a body belongs to.
// In scripts: "object_get_ai".
//   The script gives: {an object}
//   The script gets: characters
H3_REPLACE_INT(822C6BA8, hs_object_get_ai, {
    const uint32_t thread = ctx.r4.u32;
    constexpr uint32_t kCanHaveActors = 1 << 0 | 1 << 1 | 1 << 12;  // kinds of objects: characters, vehicles and giants
    constexpr uint32_t kIsOneCharacter = 3u << 29;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // For a script, characters are a number whose three highest bits say what it is. 0: nobody
    const uint32_t object = Load32(arguments);
    uint32_t characters = 0;
    if (object != kNone)
        if (const uint32_t data = Data(ctx, object); (ShiftBit(Signed8(Load8(data + 154))) & kCanHaveActors) != 0)
            if (const uint32_t actor = Load32(data + 364); actor != kNone)
                characters = (actor & 0x1FFFFFFF) | kIsOneCharacter;
    return Answer(ctx, base, thread, characters);
})

// Forgets all objectives.
// In scripts: "objectives_clear".
H3_REPLACE_INT(822D9EA0, hs_objectives_clear, {
    constexpr uint32_t kObjectives = 10;
    const uint32_t thread = ctx.r4.u32;
    // {for each objective (byte) how far it is, then for each (byte) whether it was shown}
    const uint32_t objectives = TlsSlot(ctx, tls::kCampaignObjectives);
    for (uint32_t i = 0; i < kObjectives * 2; ++i)
        Store8(objectives + i, 0);
    return Answer(ctx, base, thread, 0);
})

// All objectives up to this one are done.
// In scripts: "objectives_finish_up_to".
//   The script gives: {a number}
H3_REPLACE_INT(822D9F98, hs_objectives_finish_up_to, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Ten objectives, one byte each. Nothing happens if the script gives a number that there isn't
    constexpr uint32_t kObjectives = 10, kDone = 3;
    const uint32_t last = Load32(arguments);
    if (last < kObjectives)
    {
        const uint32_t objectives = TlsSlot(ctx, tls::kCampaignObjectives);
        for (uint32_t i = 0; i <= last; i++)
            Store8(objectives + i, kDone);
    }
    return Answer(ctx, base, thread, 0);
})

// Shows an objective that isn't necessary.
// In scripts: "objectives_secondary_show".
//   The script gives: {a number}
H3_REPLACE_INT(822DA040, hs_objectives_secondary_show, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments);
    if (number <= 9)
        Store8(TlsSlot(ctx, tls::kCampaignObjectives) + number + 10, 2);
    return Answer(ctx, base, thread, 0);
})

// An objective that isn't necessary is done.
// In scripts: "objectives_secondary_finish".
//   The script gives: {a number}
H3_REPLACE_INT(822DA0C8, hs_objectives_secondary_finish, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments);
    if (number <= 9)
        Store8(TlsSlot(ctx, tls::kCampaignObjectives) + number + 10, 3);
    return Answer(ctx, base, thread, 0);
})

// An objective that isn't necessary can't be done any more.
// In scripts: "objectives_secondary_unavailable".
//   The script gives: {a number}
H3_REPLACE_INT(822DA150, hs_objectives_secondary_unavailable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments);
    if (number <= 9)
        Store8(TlsSlot(ctx, tls::kCampaignObjectives) + number + 10, 1);
    return Answer(ctx, base, thread, 0);
})

// Gives a list of the things of one definition that hang on an object.
// In scripts: "object_list_children".
//   The script gives: {an object, +4 an object definition}
//   The script gets: a list of objects
H3_REPLACE_INT(822DA490, hs_object_list_children, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const uint32_t definition = Load32(arguments + 4);
    uint32_t answerList = kNone;
    if (object != kNone)
    {
        // The answer is a new list; NONE when there is no room for one more
        const uint32_t list = Call(ctx, base, object_list_new);
        if (list != kNone)
        {
            const uint32_t firstPart = Load32(Data(ctx, object) + 12);
            // +12 is the first thing that hangs on it; the function goes on from there by itself
            if (firstPart != kNone)
                Call(ctx, base, objects_collect_children, firstPart, definition, list);
        }
        answerList = list;
    }
    return Answer(ctx, base, thread, answerList);
})

// Lets an object always be active, however far away the players are.
// In scripts: "object_set_always_active".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822DCF78, hs_object_set_always_active, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_set_always_active, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Lets an object stay when the level's parts change.
// In scripts: "object_set_persistent".
//   The script gives: {an object, +4 yes or no}
H3_REPLACE_INT(822DD060, hs_object_set_persistent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_set_persistent, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Sets how fast an object plays the animations that a script begins.
// In scripts: "object_set_custom_animation_speed".
//   The script gives: {an object, +4 a fraction}
H3_REPLACE_INT(822DDB38, hs_object_set_custom_animation_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        const uint32_t data = Data(ctx, object);
        const uint32_t offset = Load16(data + 336);
        // +336 says where the object's player of animations is; without one there is nothing to do
        if (offset != 0xFFFF)
        {
            const uint32_t animations = Signed16(offset) + data;
            const uint32_t isPlaying = Call(ctx, base, animation_state_keyframes_enabled, animations);
            // 182 is the state "plays what a script has begun"
            if (True(isPlaying) && Load32(animations + 144) == 182)
            {
                ctx.f1.f64 = Real(arguments + 4);
                Call(ctx, base, animation_channel_set_speed, animations);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})
