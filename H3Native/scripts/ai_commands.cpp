// Commands of the level scripts for the AI: making characters, giving them tasks, and asking how they are.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "game/game_state_layout.h"
#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/variables_levels.h"

H3_GAME_FUNCTION(820A1AD0, object_is_upended);  // vehicle_overturned
H3_GAME_FUNCTION(820AA500, ai_set_objective_and_task);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);  // ai_vehicle_get
H3_GAME_FUNCTION(820D3370, flock_delete);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(82217770, campaign_metagame_award_points);
H3_GAME_FUNCTION(82217890, campaign_metagame_award_primary_skull);
H3_GAME_FUNCTION(82217AD0, campaign_metagame_award_secondary_skull);
H3_GAME_FUNCTION(822232F0, teams_are_allied_now);  // ai_allegiance_broken
H3_GAME_FUNCTION(822234F0, ai_allegiance_remove);
H3_GAME_FUNCTION(82223638, ai_allegiance_break);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82483E80, local_users_describe);
H3_GAME_FUNCTION(824F80C0, ai_erase_all);
H3_GAME_FUNCTION(824FF018, ai_bring_forward_to_unit);  // ai_bring_forward
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);  // ai_erase_inactive
H3_GAME_FUNCTION(82502D80, actor_stand_still);  // ai_braindead
H3_GAME_FUNCTION(82502F20, actor_set_active_camouflage);  // ai_set_active_camo
H3_GAME_FUNCTION(82505FD0, player_in_vehicle);
H3_GAME_FUNCTION(82506100, ai_vehicle_count);
H3_GAME_FUNCTION(825061D8, ai_reference_iterator_new);
H3_GAME_FUNCTION(825063C0, squad_iterator_next_filtered);
H3_GAME_FUNCTION(82506978, ai_cannot_die);
H3_GAME_FUNCTION(82506AE8, ai_vitality_pinned);
H3_GAME_FUNCTION(82506BF8, ai_reference_get_first_body);
H3_GAME_FUNCTION(82506C60, ai_get_turret_ai);
H3_GAME_FUNCTION(82506D90, ai_random_smart_point);
H3_GAME_FUNCTION(82507178, ai_nearest_point);
H3_GAME_FUNCTION(82507260, ai_erase);
H3_GAME_FUNCTION(825073D0, ai_flood_disperse);
H3_GAME_FUNCTION(82507798, ai_set_deaf);
H3_GAME_FUNCTION(82507890, ai_set_blind);
H3_GAME_FUNCTION(82507988, ai_magically_see);
H3_GAME_FUNCTION(82507B18, ai_magically_see_object);
H3_GAME_FUNCTION(82507CB8, ai_reference_count);
H3_GAME_FUNCTION(82507F98, ai_fighting_count);
H3_GAME_FUNCTION(825080B8, ai_migrate_infanty);
H3_GAME_FUNCTION(82508220, ai_migrate_persistent);
H3_GAME_FUNCTION(825083B8, ai_make_allegiance);
H3_GAME_FUNCTION(82508510, ai_enter_squad_vehicles);
H3_GAME_FUNCTION(825090E0, ai_vehicle_enter);
H3_GAME_FUNCTION(825091D0, ai_vehicle_exit);
H3_GAME_FUNCTION(825092F0, ai_braindead_by_unit);
H3_GAME_FUNCTION(82509510, object_list_set_ai_disregard);  // ai_disregard
H3_GAME_FUNCTION(82509680, ai_prefer_target);
H3_GAME_FUNCTION(825097F0, ai_set_targeting_group);
H3_GAME_FUNCTION(82509868, ai_teleport_to_starting_location_if_outside_bsp);
H3_GAME_FUNCTION(82509C90, ai_teleport);
H3_GAME_FUNCTION(82509FE8, ai_renew);
H3_GAME_FUNCTION(8250A1E8, ai_force_active);
H3_GAME_FUNCTION(8250A360, ai_set_team);
H3_GAME_FUNCTION(8250A460, vehicle_reserve_seats);  // ai_vehicle_reserve_seat
H3_GAME_FUNCTION(8250A540, ai_vehicle_reserve);
H3_GAME_FUNCTION(8250A6C8, ai_group_say_line);  // ai_play_line
H3_GAME_FUNCTION(8250A858, ai_play_line_at_player);
H3_GAME_FUNCTION(8250AA60, object_say_line);  // ai_play_line_on_object
H3_GAME_FUNCTION(8250AC68, ai_play_line_on_point_set);
H3_GAME_FUNCTION(8250AE30, flock_create);
H3_GAME_FUNCTION(8250AFA8, script_place_characters);
H3_GAME_FUNCTION(8250B100, ai_place_squad);
H3_GAME_FUNCTION(8250B180, ai_kill);
H3_GAME_FUNCTION(8250C7A8, ai_morph);
H3_GAME_FUNCTION(8250C888, biped_morph);
H3_GAME_FUNCTION(82511C50, ai_set_task_condition);
H3_GAME_FUNCTION(82511D50, ai_leadership);
H3_GAME_FUNCTION(82511E60, ai_leadership_all);
H3_GAME_FUNCTION(82518B90, group_key_find);
H3_GAME_FUNCTION(82518CA8, actor_set_emotion);
H3_GAME_FUNCTION(8254AFF0, squad_place_members);
H3_GAME_FUNCTION(8254DD40, ai_place_in_vehicle);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);  // ai_berserk
H3_GAME_FUNCTION(8255E0E8, flock_find_by_name);
H3_GAME_FUNCTION(8255E1B8, flock_unperch);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::scripts;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;

    // Where the addresses of some of the game's tables are
}

// Turns the whole AI on or off.
// In scripts: "ai_enable".
//   The script gives: {yes or no}
H3_REPLACE_INT(822C45E0, hs_ai_enable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kAiGlobals), Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Is the AI on?
// In scripts: "ai_enabled".
//   The script gets: yes or no
H3_REPLACE_INT(822C4658, hs_ai_enabled, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t value = Load8(TlsSlot(ctx, tls::kAiGlobals));
    return Answer(ctx, base, thread, FlagAsWord(value));
})

// Infection forms don't turn bodies into flood creatures for this many seconds.
// In scripts: "ai_infection_suppress".
//   The script gives: {a number}
H3_REPLACE_INT(822C4790, hs_ai_infection_suppress, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments);
    if (number == kNone)
    {
        Store32(TlsSlot(ctx, tls::kAiGlobals) + 964, kNone);
        return Answer(ctx, base, thread, 0);
    }
    Store32(TlsSlot(ctx, tls::kAiGlobals) + 964, Load32(TlsSlot(ctx, kGameTime) + 12) + number);
    return Answer(ctx, base, thread, 0);
})

// Gives the body of a character.
// In scripts: "ai_get_object" and "ai_get_unit".
//   The script gives: {characters}
//   The script gets: an object
H3_REPLACE_INT(822C4838, hs_ai_get_object_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_reference_get_first_body, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// Gives the squad of a character.
// In scripts: "ai_get_squad".
//   The script gives: {characters}
//   The script gets: characters
H3_REPLACE_INT(822C48A8, hs_ai_get_squad, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    uint32_t squadAsCharacters = 0;
    // The three upper bits of such a number say what it means: 1 a squad, 3 and 4 single characters. Only those have one squad
    if (characters != kNone && ((characters >> 29) - 3) <= 1)
    {
        const uint32_t actor = Call(ctx, base, ai_handle_get_actor, characters);
        if (actor != kNone)
        {
            const uint32_t squad = Load32(Actor(ctx, actor) + 48);
            if (squad != kNone)
                // Its squad (+48), marked as "a squad"
                squadAsCharacters = uint32_t(uint16_t(squad)) | 0x20000000;
        }
    }
    return Answer(ctx, base, thread, squadAsCharacters);
})

// Gives the character that uses a squad's gun.
// In scripts: "ai_get_turret_ai".
//   The script gives: {characters, +4 a number}
//   The script gets: characters
H3_REPLACE_INT(822C4970, hs_ai_get_turret_ai, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t turretAi = Call(ctx, base, ai_get_turret_ai, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, turretAi);
})

// Chooses a point by chance that is not too near to the players.
// In scripts: "ai_random_smart_point".
//   The script gives: {a point, +4 a fraction, +8 a fraction, +12 a fraction}
//   The script gets: a point
H3_REPLACE_INT(822C49E0, hs_ai_random_smart_point, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    ctx.f2.f64 = Real(arguments + 8);
    ctx.f3.f64 = Real(arguments + 12);
    const uint32_t result = Call(ctx, base, ai_random_smart_point, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// Gives the point that is nearest to somebody.
// In scripts: "ai_nearest_point".
//   The script gives: {an object, +4 a point}
//   The script gets: a point
H3_REPLACE_INT(822C4A60, hs_ai_nearest_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_nearest_point, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, result);
})

// How many points are in a set?
// In scripts: "ai_get_point_count".
//   The script gives: {a point}
//   The script gets: a number
H3_REPLACE_INT(822C4AD0, hs_ai_get_point_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t scenario = Load32(kScenario);
    uint32_t count = 0;
    // The level's sets of points hang on its first entry for scripts {how many, +4 where, 52 bytes each}
    if (int32_t(Load32(scenario + 1060)) > 0)
    {
        const uint32_t point = SignedShort(arguments);
        if (int32_t(point) >= 0 && int32_t(point) < int32_t(Load32(Load32(scenario + 1064))))
            // +32 is how many points the set has
            count = Load32(Load32(Load32(scenario + 1064) + 4) + point * 52 + 32);
    }
    return Answer(ctx, base, thread, count);
})

// Gives one point of a set, by its number.
// In scripts: "ai_point_set_get_point".
//   The script gives: {a point, +4 a number}
//   The script gets: a point
H3_REPLACE_INT(822C4B80, hs_ai_point_set_get_point, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t index = Load16(arguments + 4);
    const uint32_t scenario = Load32(kScenario);
    uint32_t found = kNone;
    // The level's sets of points hang on its first entry for scripts {how many, +4 where, 52 bytes each}
    if (int32_t(Load32(scenario + 1060)) > 0)
    {
        const uint32_t point = SignedShort(arguments);
        // Is there such a set, and does it have so many points (+32)?
        if (int32_t(point) >= 0 && int32_t(point) < int32_t(Load32(Load32(scenario + 1064))) && int16_t(index) >= 0
            && int16_t(index) < int32_t(Load32(Load32(Load32(scenario + 1064) + 4) + point * 52 + 32)))
            // A point for scripts: the set in the upper half, the number in the lower one
            found = index | ((point << 16) & 0xFFFF0000);
    }
    return Answer(ctx, base, thread, found);
})

// Makes the characters of a squad.
// In scripts: "ai_place".
//   The script gives: {characters}
H3_REPLACE_INT(822C4E40, hs_ai_place, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    if (characters != kNone)
        Call(ctx, base, script_place_characters, characters, 0u);
    return Answer(ctx, base, thread, 0);
})

// Makes the characters of a squad.
// In scripts: "ai_place".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822C4EB8, hs_ai_place_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    if (characters != kNone)
        Call(ctx, base, ai_place_squad, characters, uint32_t(Load16(arguments + 4)), 0u);
    return Answer(ctx, base, thread, 0);
})

// Makes the characters of a squad in the vehicles of another.
// In scripts: "ai_place_in_vehicle".
//   The script gives: {characters, +4 characters}
H3_REPLACE_INT(822C4F38, hs_ai_place_in_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t vehicleSquad = Load32(arguments + 4);
    // The second one has to be a whole squad (1 in the three upper bits)
    if (characters != kNone && vehicleSquad != kNone && (vehicleSquad & 0xE0000000) == 0x20000000)
    {
        Call(ctx, base, ai_reference_iterator_new, characters, frame.Address(0));
        // For each place in the first squad where somebody can begin: makes the character there, then puts it into a vehicle
        while (Call(ctx, base, squad_iterator_next_filtered, frame.Address(0)))
        {
            Call(ctx, base, squad_place_members, Load32(frame.Address(24)), kNone, kNone, kNone, 0u, 1u, 0u);
            Call(ctx, base, ai_place_in_vehicle, Load32(frame.Address(24)), uint32_t(uint16_t(vehicleSquad)));
        }
        // Remembers who was made last, for the scripts that ask for it
        Store32(TlsSlot(ctx, tls::kAiGlobals) + 1004, characters);
    }
    return Answer(ctx, base, thread, 0);
})

// Characters can't die, or can again.
// In scripts: "ai_cannot_die".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C5020, hs_ai_cannot_die, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_cannot_die, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Has a character that can't die lost as much health as it can lose?
// In scripts: "ai_vitality_pinned".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822C5090, hs_ai_vitality_pinned, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_vitality_pinned, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Brings a dead character back to life.
// In scripts: "ai_resurrect".
//   The script gives: {an object}
H3_REPLACE_INT(822C5108, hs_ai_resurrect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
        // Looks through the list of the dead: 8 places, 16 bytes each {the object, .., +8 bits}
        for (uint32_t i = 0; i < 8; ++i)
        {
            const uint32_t place = TlsSlot(ctx, tls::kAiGlobals) + 1020 + i * 16;
            if (Load32(place) != object)
                continue;
            // It has to be dead (bit 2 at +276), and an actor has to have been noted for it (+1708). Then note that this one shall come back.
            // The rest happens later
            const uint32_t data = Data(ctx, object);
            if (((Load32(data + 276) >> 2) & 1) != 0 && Load32(data + 1708) != kNone)
                Store16(place + 8, uint32_t(Load16(place + 8)) | 1);
            break;
        }
    return Answer(ctx, base, thread, 0);
})

// Kills characters.
// In scripts: "ai_kill".
//   The script gives: {characters}
H3_REPLACE_INT(822C5208, hs_ai_kill, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_kill, Load32(arguments), 0u);
    return Answer(ctx, base, thread, 0);
})

// Kills characters without a sound.
// In scripts: "ai_kill_silent".
//   The script gives: {characters}
H3_REPLACE_INT(822C5280, hs_ai_kill_silent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_kill, Load32(arguments), 1u);
    return Answer(ctx, base, thread, 0);
})

// Takes characters away.
// In scripts: "ai_erase".
//   The script gives: {characters}
H3_REPLACE_INT(822C52F8, hs_ai_erase, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_erase, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Takes all characters away.
// In scripts: "ai_erase_all".
H3_REPLACE_INT(822C5368, hs_ai_erase_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, ai_erase_all, kNone, 0u);
    return Answer(ctx, base, thread, 0);
})

// Characters may be taken away when the game needs the room.
// In scripts: "ai_disposable".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C53A8, hs_ai_disposable, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments), flag = Load8(arguments + 4), search = frame.Address(0);
    if (characters != kNone)
    {
        // For each of these characters: the mark at +12. If they are disposable, their squad (+108) notes that too
        Call(ctx, base, ai_reference_search_begin, characters, search);
        while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, search))
        {
            Store8(actor + 12, flag);
            if (const uint32_t squad = Load32(actor + 108); flag != 0 && squad != kNone)
                Store8(TlsElement(ctx, kActorSquads, squad, 264) + 80, 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Characters don't hear anything, or do again.
// In scripts: "ai_set_deaf".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C5478, hs_ai_set_deaf, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_set_deaf, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Characters don't see anything, or do again.
// In scripts: "ai_set_blind".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C54E8, hs_ai_set_blind, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_set_blind, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Lets flood creatures spread to the tasks of another objective.
// In scripts: "ai_flood_disperse".
//   The script gives: {characters, +4 characters}
H3_REPLACE_INT(822C5610, hs_ai_flood_disperse, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_flood_disperse, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Lets characters know where other characters are, without seeing them.
// In scripts: "ai_magically_see".
//   The script gives: {characters, +4 characters}
H3_REPLACE_INT(822C5680, hs_ai_magically_see, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_magically_see, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Lets characters know where an object is, without seeing it.
// In scripts: "ai_magically_see_object".
//   The script gives: {characters, +4 an object}
H3_REPLACE_INT(822C56F0, hs_ai_magically_see_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_magically_see_object, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Makes characters nearly invisible, or visible again.
// In scripts: "ai_set_active_camo".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C5760, hs_ai_set_active_camo, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters
    while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Call(ctx, base, actor_set_active_camouflage, Load32(frame.Address(0)), flag);
    return Answer(ctx, base, thread, 0);
})

// Characters don't fight, or do again.
// In scripts: "ai_suppress_combat".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C57F8, hs_ai_suppress_combat, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t isSuppressed = Load8(arguments + 4);
    // What the script calls "characters" can be a squad or a single one; this goes through all of them
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // Those with the mark at +832 don't fight
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Store8(actor + 832, isSuppressed);
    return Answer(ctx, base, thread, 0);
})

// Moves characters into another squad, for as long as the level lasts.
// In scripts: "ai_migrate_persistent".
//   The script gives: {characters, +4 characters}
// (name unconfirmed)
H3_REPLACE_INT(822C58A0, hs_ai_migrate_persistent, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments + 4);
    if ((characters & 0xE0000000) == 0x20000000 && Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        Call(ctx, base, ai_migrate_persistent, Load32(arguments), uint32_t(uint16_t(characters)));
    return Answer(ctx, base, thread, 0);
})

// Makes two teams friends.
// In scripts: "ai_allegiance".
//   The script gives: {a team, +4 a team}
H3_REPLACE_INT(822C5940, hs_ai_allegiance, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_make_allegiance, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Two teams aren't friends any more.
// In scripts: "ai_allegiance_remove".
//   The script gives: {a team, +4 a team}
H3_REPLACE_INT(822C59B0, hs_ai_allegiance_remove, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = SignedShort(arguments);
    const uint32_t team2 = Load16(arguments + 4);
    if (team != kNone && int16_t(team2) != -1)
        Call(ctx, base, ai_allegiance_remove, team, Signed16(team2));
    return Answer(ctx, base, thread, 0);
})

// Breaks the friendship of two teams, as if one had betrayed the other.
// In scripts: "ai_allegiance_break".
//   The script gives: {a team, +4 a team}
H3_REPLACE_INT(822C5A38, hs_ai_allegiance_break, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = SignedShort(arguments);
    const uint32_t team2 = Load16(arguments + 4);
    if (team != kNone && int16_t(team2) != -1)
        Call(ctx, base, ai_allegiance_break, team, Signed16(team2), 3u);
    return Answer(ctx, base, thread, 0);
})

// These characters do nothing at all, or think again.
// In scripts: "ai_braindead".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C5AC8, hs_ai_braindead, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    if (characters != kNone)
    {
        Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        {
            const uint32_t handle = Load32(frame.Address(0));
            // How much it thinks is at +768 (2 bytes): 0 not at all, 3 as usual. Whoever stops thinking also forgets what it was doing
            if (flag != 0)
            {
                const uint32_t actor = Actor(ctx, handle);
                Store16(actor + 768, 0);
                Call(ctx, base, actor_stand_still, handle);
            }
            else
            {
                const uint32_t actor2 = Actor(ctx, handle);
                if (Load16(actor2 + 768) == 0)
                    Store16(actor2 + 768, 3);
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Those of a list do nothing at all, or do again.
// In scripts: "ai_braindead_by_unit".
//   The script gives: {a list of objects, +4 yes or no}
H3_REPLACE_INT(822C5BA8, hs_ai_braindead_by_unit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_braindead_by_unit, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// The AI doesn't care about these objects, or does again.
// In scripts: "ai_disregard".
//   The script gives: {a list of objects, +4 yes or no}
H3_REPLACE_INT(822C5C18, hs_ai_disregard, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, object_list_set_ai_disregard, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Characters attack these objects rather than others.
// In scripts: "ai_prefer_target".
//   The script gives: {a list of objects, +4 yes or no}
H3_REPLACE_INT(822C5C88, hs_ai_prefer_target, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_prefer_target, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Characters attack this team rather than others.
// In scripts: "ai_prefer_target_team".
//   The script gives: {characters, +4 a team}
H3_REPLACE_INT(822C5CF8, hs_ai_prefer_target_team, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t team = Load16(arguments + 4);
    // What the script calls "characters" can be a squad or a single one; this goes through all of them
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // The team that a character likes to shoot at is at +1190
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
        Store16(actor + 1190, team);
    return Answer(ctx, base, thread, 0);
})

// These characters rather shoot at those others, or not.
// In scripts: "ai_prefer_target_ai".
//   The script gives: {characters, +4 characters, +8 yes or no}
H3_REPLACE_INT(822C5DA0, hs_ai_prefer_target_ai, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t flag = Load8(arguments + 8);
    const uint32_t targets = Load32(arguments + 4);
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // For each of these characters: whom it likes to shoot at is at +1192, or NONE
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        if (flag != 0)
            Store32(actor + 1192, targets);
        else
            Store32(actor + 1192, kNone);
    }
    return Answer(ctx, base, thread, 0);
})

// Puts characters into a group: those only fight others of the same group.
// In scripts: "ai_set_targeting_group".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822C5E48, hs_ai_set_targeting_group, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_set_targeting_group, Load32(arguments), uint32_t(Load16(arguments + 4)), 0u);
    return Answer(ctx, base, thread, 0);
})

// Puts characters into a group: those only fight others of the same group.
// In scripts: "ai_set_targeting_group".
//   The script gives: {characters, +4 a number, +8 yes or no}
H3_REPLACE_INT(822C5EC0, hs_ai_set_targeting_group_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_set_targeting_group, Load32(arguments), uint32_t(Load16(arguments + 4)), uint32_t(Load8(arguments + 8)));
    return Answer(ctx, base, thread, 0);
})

// Puts characters where they began, if they have got out of the level.
// In scripts: "ai_teleport_to_starting_location_if_outside_bsp".
//   The script gives: {characters}
H3_REPLACE_INT(822C5F38, hs_ai_teleport_to_starting_location_if_outside_bsp, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_teleport_to_starting_location_if_outside_bsp, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Puts characters at a point.
// In scripts: "ai_teleport".
//   The script gives: {characters, +4 a point}
H3_REPLACE_INT(822C5FA8, hs_ai_teleport, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_teleport, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Brings characters that have stayed behind near to the players.
// In scripts: "ai_bring_forward".
//   The script gives: {an object, +4 a fraction}
H3_REPLACE_INT(822C6018, hs_ai_bring_forward, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    if (object != kNone)
    {
        // How near they shall come, and for how many seconds (0: for ever)
        ctx.f1.f64 = Real(arguments + 4);
        ctx.f2.f64 = Real(kZero);
        Call(ctx, base, ai_bring_forward_to_unit, object, 1u);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets flood creatures change their form.
// In scripts: "ai_morph".
//   The script gives: {characters, +4 a number}
//   The script gets: yes or no
H3_REPLACE_INT(822C61A0, hs_ai_morph, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_morph, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Lets a body turn into a flood creature.
// In scripts: "biped_morph".
//   The script gives: {an object}
//   The script gets: yes or no
H3_REPLACE_INT(822C6220, hs_biped_morph, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, biped_morph, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Gives characters their full health and shield again.
// In scripts: "ai_renew".
//   The script gives: {characters}
H3_REPLACE_INT(822C6298, hs_ai_renew, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_renew, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Lets characters think even far away from the players.
// In scripts: "ai_force_active".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C6308, hs_ai_force_active, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_force_active, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Lets somebody think even far away from the players.
// In scripts: "ai_force_active_by_unit".
//   The script gives: {a character or vehicle, +4 yes or no}
H3_REPLACE_INT(822C6378, hs_ai_force_active_by_unit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        const uint32_t handle = Load32(Data(ctx, unit) + 364);
        // Only characters that the game itself plays have an actor (+364)
        if (handle != kNone)
        {
            const uint32_t actor = Actor(ctx, handle);
            // +10: it is there and lives. +11: it thinks however far away the players are
            if (Load8(actor + 10) != 0)
                Store8(actor + 11, Load8(arguments + 4));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Makes characters furious.
// In scripts: "ai_berserk".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822C6440, hs_ai_berserk, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    if (characters != kNone)
    {
        Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
            Call(ctx, base, actor_switch_berserk_weapon, Load32(frame.Address(0)), flag, 0u);
    }
    return Answer(ctx, base, thread, 0);
})

// Puts characters into another team.
// In scripts: "ai_set_team".
//   The script gives: {characters, +4 a team}
H3_REPLACE_INT(822C64F8, hs_ai_set_team, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_set_team, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// How many of these characters are fighting?
// In scripts: "ai_fighting_count".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C6568, hs_ai_fighting_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_fighting_count, Load32(arguments));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// How many of these characters sit in vehicles?
// In scripts: "ai_in_vehicle_count".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C6728, hs_ai_in_vehicle_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_reference_count, Load32(arguments), 3u, 0u, 0u);
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// How many of these characters are left, compared with the beginning (1 to 0)?
// In scripts: "ai_strength".
//   The script gives: {characters}
//   The script gets: a fraction
H3_REPLACE_INT(822C6830, hs_ai_strength, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    StoreFloat(frame.Address(0), Real(kZero));
    Call(ctx, base, ai_reference_count, characters, 0u, 0u, frame.Address(0));
    StoreFloat(frame.Address(0), Real(frame.Address(0)));
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// How many of these characters are small creatures that move as a swarm?
// In scripts: "ai_swarm_count".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C68C0, hs_ai_swarm_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_reference_count, Load32(arguments), 1u, 0u, 0u);
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// How many of these characters aren't small creatures?
// In scripts: "ai_nonswarm_count".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C6948, hs_ai_nonswarm_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_reference_count, Load32(arguments), 2u, 0u, 0u);
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Have the players angered a team that was their friend?
// In scripts: "ai_allegiance_broken".
//   The script gives: {a team, +4 a team}
//   The script gets: yes or no
H3_REPLACE_INT(822C6A40, hs_ai_allegiance_broken, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t second = SignedShort(arguments + 4);
    const uint32_t first = SignedShort(arguments);
    // Asks in both directions, because each team notes for itself who has angered it
    const uint32_t isBroken = Call(ctx, base, teams_are_allied_now, first, second);
    if (!True(isBroken))
    {
        const uint32_t isBrokenToo = Call(ctx, base, teams_are_allied_now, second, first);
        if (!True(isBrokenToo))
            return Answer(ctx, base, thread, FlagAsWord(0));
    }
    return Answer(ctx, base, thread, FlagAsWord(1));
})

// Gives characters a task of an objective.
// In scripts: "ai_set_task".
//   The script gives: {characters, +4 a name, +8 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C6C80, hs_ai_set_task, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_set_objective_and_task, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Gives characters an objective.
// In scripts: "ai_set_objective".
//   The script gives: {characters, +4 a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C6D00, hs_ai_set_objective, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_set_objective_and_task, Load32(arguments), Load32(arguments + 4), 0u);
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Turns a task of an objective on or off.
// In scripts: "ai_set_task_condition".
//   The script gives: {characters, +4 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C6DF8, hs_ai_set_task_condition, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_set_task_condition, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Do these characters still have a leader?
// In scripts: "ai_leadership".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822C6E78, hs_ai_leadership, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_leadership, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Do all these characters have a leader?
// In scripts: "ai_leadership_all".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822C6EF0, hs_ai_leadership_all, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_leadership_all, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Works out the map of ways; a tool of the level's makers that does nothing here.
// In scripts: "generate_pathfinding".
//   The script gets: yes or no
H3_REPLACE_INT(822C6FE0, hs_generate_pathfinding, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    return Answer(ctx, base, thread, FlagAsWord(0));
})

// Lets these characters pass their time with something, such as sleeping.
// In scripts: "ai_activity_set".
//   The script gives: {characters, +4 a name}
H3_REPLACE_INT(822C7018, hs_ai_activity_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments + 4);
    Store16(frame.Address(0), kNone);
    Store16(frame.Address(2), kNone);
    // What does this name mean? The answer has two parts: the kind and which one of that kind
    const uint32_t isKnown = Call(ctx, base, group_key_find, name, frame.Address(0), frame.Address(2));
    if (True(isKnown))
    {
        Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(16));
        const uint32_t first = Call(ctx, base, squad_actors_iterator_next, frame.Address(16));
        // Then the same for each of these characters
        if (first != 0)
        {
            const uint32_t kind = Load16(frame.Address(0));
            const uint32_t variant = Load16(frame.Address(2));
            while (true)
            {
                Call(ctx, base, actor_set_emotion, Load32(frame.Address(16)), kind, variant, kNone, 0u);
                const uint32_t next = Call(ctx, base, squad_actors_iterator_next, frame.Address(16));
                if (next == 0)
                    break;
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Gives the vehicle in which a character sits.
// In scripts: "ai_vehicle_get".
//   The script gives: {characters}
//   The script gets: a vehicle
H3_REPLACE_INT(822C7198, hs_ai_vehicle_get, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    uint32_t vehicle = kNone;
    const uint32_t kindOfNumber = characters >> 29;
    // Only single characters (3 and 4 in the three upper bits) can sit somewhere
    if (kindOfNumber == 3 || kindOfNumber == 4)
    {
        const uint32_t actor = Call(ctx, base, ai_handle_get_actor, characters);
        if (actor != kNone)
        {
            const uint32_t actorData = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kActors), actor);
            if (actorData != 0)
            {
                // The body (+20 of the actor) hangs on something (+16). It is a vehicle if its kind is 1
                const uint32_t parent = Load32(Data(ctx, Load32(actorData + 20)) + 16);
                if (parent != kNone && Load8(Data(ctx, parent) + 154) == 1)
                    vehicle = parent;
            }
        }
    }
    return Answer(ctx, base, thread, vehicle);
})

// Keeps the AI out of a seat, or not any more.
// In scripts: "ai_vehicle_reserve_seat".
//   The script gives: {a vehicle, +4 a seat, +8 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C7318, hs_ai_vehicle_reserve_seat, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, vehicle_reserve_seats, Load32(arguments), Load32(arguments + 4),
        uint32_t(Load8(arguments + 8)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Keeps the AI out of a vehicle, or not any more.
// In scripts: "ai_vehicle_reserve".
//   The script gives: {a vehicle, +4 yes or no}
//   The script gets: yes or no
H3_REPLACE_INT(822C7398, hs_ai_vehicle_reserve, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_vehicle_reserve, Load32(arguments), uint32_t(Load8(arguments + 4)));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// How many vehicles belong to these characters?
// In scripts: "ai_vehicle_count".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C7500, hs_ai_vehicle_count, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_vehicle_count, Load32(arguments));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Does a player sit in this vehicle?
// In scripts: "player_in_vehicle".
//   The script gives: {a vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C7638, hs_player_in_vehicle, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, player_in_vehicle, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Lets characters get into a vehicle.
// In scripts: "ai_vehicle_enter".
//   The script gives: {characters, +4 a character or vehicle, +8 a seat}
H3_REPLACE_INT(822C7840, hs_ai_vehicle_enter, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_enter, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets characters get into a vehicle.
// In scripts: "ai_vehicle_enter".
//   The script gives: {characters, +4 a character or vehicle}
H3_REPLACE_INT(822C78B8, hs_ai_vehicle_enter_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_enter, Load32(arguments), Load32(arguments + 4), kNone, 0u);
    return Answer(ctx, base, thread, 0);
})

// Puts characters into a vehicle at once.
// In scripts: "ai_vehicle_enter_immediate".
//   The script gives: {characters, +4 a character or vehicle, +8 a seat}
H3_REPLACE_INT(822C7930, hs_ai_vehicle_enter_immediate, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_enter, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), 1u);
    return Answer(ctx, base, thread, 0);
})

// Puts characters into a vehicle at once.
// In scripts: "ai_vehicle_enter_immediate".
//   The script gives: {characters, +4 a character or vehicle}
H3_REPLACE_INT(822C79A8, hs_ai_vehicle_enter_immediate_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_enter, Load32(arguments), Load32(arguments + 4), kNone, 1u);
    return Answer(ctx, base, thread, 0);
})

// Lets characters get into the vehicles of their squad.
// In scripts: "ai_enter_squad_vehicles".
//   The script gives: {characters}
//   The script gets: a number
H3_REPLACE_INT(822C7A20, hs_ai_enter_squad_vehicles, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_enter_squad_vehicles, Load32(arguments));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Lets characters get out of their vehicles.
// In scripts: "ai_vehicle_exit".
//   The script gives: {characters, +4 a seat}
H3_REPLACE_INT(822C7A98, hs_ai_vehicle_exit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_exit, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Lets characters get out of their vehicles.
// In scripts: "ai_vehicle_exit".
//   The script gives: {characters}
H3_REPLACE_INT(822C7B08, hs_ai_vehicle_exit_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_vehicle_exit, Load32(arguments), kNone);
    return Answer(ctx, base, thread, 0);
})

// Has a vehicle fallen over?
// In scripts: "vehicle_overturned".
//   The script gives: {a vehicle}
//   The script gets: yes or no
H3_REPLACE_INT(822C7B78, hs_vehicle_overturned, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t vehicle = Load32(arguments);
    uint32_t chosen = 0;
    if (vehicle != kNone)
        chosen = Call(ctx, base, object_is_upended, vehicle);
    return Answer(ctx, base, thread, FlagAsWord(chosen));
})

// Lets a flock, such as birds, come out.
// In scripts: "flock_start".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C7D60, hs_flock_start, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, flock_find_by_name, Load32(arguments));
    uint32_t yes = 0;
    if (result != kNone)
    {
        Store8(TlsElement(ctx, tls::kFlocks, result, 76) + 17, 1);
        yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// No more creatures of a flock come out.
// In scripts: "flock_stop".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C7E10, hs_flock_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, flock_find_by_name, Load32(arguments));
    uint32_t yes = 0;
    if (result != kNone)
    {
        Store8(TlsElement(ctx, tls::kFlocks, result, 76) + 17, 0);
        yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Makes a flock.
// In scripts: "flock_create".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C7EA8, hs_flock_create, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, flock_create, Load32(arguments));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Takes a flock away.
// In scripts: "flock_delete".
//   The script gives: {a name}
//   The script gets: yes or no
H3_REPLACE_INT(822C7F20, hs_flock_delete, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, flock_find_by_name, Load32(arguments));
    uint32_t yes = 0;
    if (result != kNone)
    {
        Call(ctx, base, flock_delete, result);
        yes = 1;
    }
    return Answer(ctx, base, thread, FlagAsWord(yes));
})

// Chooses of which creatures a flock is made.
// In scripts: "flock_definition_set".
//   The script gives: {a name, +4 a tag}
//   The script gets: yes or no
H3_REPLACE_INT(822C7FB0, hs_flock_definition_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    const uint32_t tag = Load32(arguments + 4);
    if (name != kNone && tag != kNone)
    {
        // Is there a flock with this name now? The answer for the script is "no" in any case
        const uint32_t flock = Call(ctx, base, flock_find_by_name, name);
        if (flock != kNone)
            Store32(TlsElement(ctx, tls::kFlocks, flock, 76) + 4, tag);
    }
    return Answer(ctx, base, thread, FlagAsWord(0));
})

// Lets the creatures of a flock that sit somewhere fly up.
// In scripts: "flock_unperch".
//   The script gives: {a name}
H3_REPLACE_INT(822C8058, hs_flock_unperch, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t name = Load32(arguments);
    if (name != kNone)
    {
        const uint32_t result = Call(ctx, base, flock_find_by_name, name);
        if (result != kNone)
            Call(ctx, base, flock_unperch, result);
    }
    return Answer(ctx, base, thread, 0);
})

// Lets characters lean against a wall.
// In scripts: "ai_wall_lean".
//   The script gives: {characters}
//   The script gets: yes or no
H3_REPLACE_INT(822C80D8, hs_ai_wall_lean, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t actor = Call(ctx, base, ai_handle_get_actor, Load32(arguments));
    uint32_t chosen = 0;
    if (actor != kNone)
        chosen = Call(ctx, base, unit_begin_plain_task, Load32(Actor(ctx, actor) + 20), 24u);
    return Answer(ctx, base, thread, FlagAsWord(chosen));
})

// Lets a character say a line. The answer is how long it takes.
// In scripts: "ai_play_line".
//   The script gives: {characters, +4 a line to say}
//   The script gets: a fraction
H3_REPLACE_INT(822C8190, hs_ai_play_line, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_group_say_line, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, RealAsWord(Single(double(int16_t(result)))));
})

// Lets a character say a line to a player. The answer is how long it takes.
// In scripts: "ai_play_line_at_player".
//   The script gives: {characters, +4 a line to say}
//   The script gets: a fraction
H3_REPLACE_INT(822C8220, hs_ai_play_line_at_player, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_play_line_at_player, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, RealAsWord(Single(double(int16_t(result)))));
})

// Plays a line at an object. The answer is how long it takes.
// In scripts: "ai_play_line_on_object".
//   The script gives: {an object, +4 a line to say}
//   The script gets: a fraction
H3_REPLACE_INT(822C82B0, hs_ai_play_line_on_object, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, object_say_line, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, RealAsWord(Single(double(int16_t(result)))));
})

// Would play a line on an object that only one team hears. In the finished game nothing is heard: the answer is always 0 seconds.
// In scripts: "ai_play_line_on_object_for_team".
//   The script gives: {an object, +4 a line to say, +8 a multiplayer team}
//   The script gets: a fraction
H3_REPLACE_INT(822C8340, hs_ai_play_line_on_object_for_team, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4800);
    if (ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32) == 0)
        return 0;
    // Room for 16 players who could hear it {.., +24 and +224 what is known about them, .., +256 the team, +260}: nobody yet
    constexpr uint32_t kPlayers = 16, kPlayerBytes = 296;
    const uint32_t players = frame.Address(16);
    for (uint32_t i = 0; i < kPlayers; i++)
    {
        const uint32_t player = players + i * kPlayerBytes;
        Call(ctx, base, memory_fill, player + 24, 0u, 200u);
        Call(ctx, base, memory_fill, player + 224, 0u, 72u);
        Store32(player + 260, kNone);
        Store32(player + 256, kNone);
    }
    Call(ctx, base, local_users_describe, frame.Address(4), frame.Address(0), players);
    // The original looks now for a player of the script's team, but gives the same answer whether there is one or not: 0 seconds
    StoreFloat(frame.Address(0), Real(kZero));
    return Answer(ctx, base, thread, Load32(frame.Address(0)));
})

// Plays a line that is spoken from the points of a set.
// In scripts: "ai_play_line_on_point_set".
//   The script gives: {a name, +4 a point, +8 a number}
//   The script gets: a number
H3_REPLACE_INT(822C8430, hs_ai_play_line_on_point_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_play_line_on_point_set, Load32(arguments), Load32(arguments + 4),
        uint32_t(Load16(arguments + 8)), 0u);
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Plays a line that is spoken from the points of a set.
// In scripts: "ai_play_line_on_point_set".
//   The script gives: {a name, +4 a point, +8 a number, +12 a name}
//   The script gets: a number
H3_REPLACE_INT(822C84B8, hs_ai_play_line_on_point_set_2, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, ai_play_line_on_point_set, Load32(arguments), Load32(arguments + 4),
        uint32_t(Load16(arguments + 8)), Load32(arguments + 12));
    return Answer(ctx, base, thread, ShortAsWord(result));
})

// Gives a player points in the campaign's scoring.
// In scripts: "campaign_metagame_award_points".
//   The script gives: {an object, +4 a number}
H3_REPLACE_INT(822C85D0, hs_campaign_metagame_award_points, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, campaign_metagame_award_points, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Gives a player one of the gold skulls.
// In scripts: "campaign_metagame_award_primary_skull".
//   The script gives: {an object, +4 a number}
H3_REPLACE_INT(822C8640, hs_campaign_metagame_award_primary_skull, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, campaign_metagame_award_primary_skull, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Gives a player one of the silver skulls.
// In scripts: "campaign_metagame_award_secondary_skull".
//   The script gives: {an object, +4 a number}
H3_REPLACE_INT(822C86B0, hs_campaign_metagame_award_secondary_skull, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, campaign_metagame_award_secondary_skull, Load32(arguments), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Moves the characters on foot into another squad.
// In scripts: "ai_migrate_infanty".
//   The script gives: {characters, +4 characters}
H3_REPLACE_INT(822DE3F8, hs_ai_migrate_infanty, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, ai_migrate_infanty, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Characters don't step out of each other's way, or do again.
// In scripts: "ai_dont_do_avoidance".
//   The script gives: {characters, +4 yes or no}
H3_REPLACE_INT(822DE4E0, hs_ai_dont_do_avoidance, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t characters = Load32(arguments);
    const uint32_t flag = Load8(arguments + 4);
    if (characters != kNone)
    {
        Call(ctx, base, ai_reference_search_begin, characters, frame.Address(0));
        // For each of these characters
        while (Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
            Store8(Actor(ctx, Load32(frame.Address(0))) + 830, flag);
    }
    return Answer(ctx, base, thread, 0);
})

// Takes away those of these characters that have done nothing for this many ticks.
// In scripts: "ai_erase_inactive".
//   The script gives: {characters, +4 a number}
H3_REPLACE_INT(822DE598, hs_ai_erase_inactive, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 96);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t ticks = SignedShort(arguments + 4);
    // The tick at which they go. Without a time: NONE
    const uint32_t lastTick = int32_t(ticks) > 0 ? Load32(TlsSlot(ctx, kGameTime) + 12) + ticks : kNone;
    Call(ctx, base, ai_reference_search_begin, Load32(arguments), frame.Address(0));
    // Those that think (+9) get the time noted (only its lower half, as in the original), the others go at once
    while (const uint32_t actor = Call(ctx, base, squad_actors_iterator_next, frame.Address(0)))
    {
        if (Load8(actor + 9) != 0)
            Store32(actor + 84, Signed16(lastTick));
        else
            Call(ctx, base, actor_delete_with_unit, Load32(frame.Address(0)), 0u);
    }
    return Answer(ctx, base, thread, 0);
})
