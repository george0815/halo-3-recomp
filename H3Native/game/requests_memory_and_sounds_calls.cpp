// Functions around what the game's main loop is asked to do, the objects in the physics, players and scores, big pieces of memory, file
// names, and sounds.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82081F88, path_is_absolute_outside_maps);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82117F70, scenario_zone_set_fully_loaded);
H3_GAME_FUNCTION(8213AFB8, playing_sound_may_go_on);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218EA38, font_lock_release);  // gives the lock back
H3_GAME_FUNCTION(82199260, zone_set_choose);
H3_GAME_FUNCTION(821999E8, zone_set_add_and_remove);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219CA28, basis_from_forward_and_up_axis);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);  // holds the shared state
H3_GAME_FUNCTION(8219F408, stored_settings_release);  // lets go of it
H3_GAME_FUNCTION(8219F488, noted_events_close);
H3_GAME_FUNCTION(8219F5D8, game_state_write_at_40);
H3_GAME_FUNCTION(8219F660, game_state_read_at_40);
H3_GAME_FUNCTION(821A0498, kept_files_check);
H3_GAME_FUNCTION(821A07C8, fonts_choose_language);
H3_GAME_FUNCTION(821A0940, fonts_load);
H3_GAME_FUNCTION(821A09A0, font_file_close);
H3_GAME_FUNCTION(821AA2E8, main_pending_flags_clear);
H3_GAME_FUNCTION(821B9100, game_note_finished);
H3_GAME_FUNCTION(821BB730, object_physics_body_create);
H3_GAME_FUNCTION(821BB9C8, objects_create_physics_bodies);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821BBC08, object_delete_physics_bodies);
H3_GAME_FUNCTION(821BBC80, objects_delete_physics_bodies);
H3_GAME_FUNCTION(821BBD00, object_reconnect_physics);
H3_GAME_FUNCTION(821BD218, physics_remove_one_object);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821C2DB0, game_rules_begin);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D6118, saved_game_write_step);
H3_GAME_FUNCTION(821E0EF0, film_file_open);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E2E00, film_state_clear);
H3_GAME_FUNCTION(821E3358, main_do_level_begin_again);
H3_GAME_FUNCTION(821E3508, main_request_next_game);
H3_GAME_FUNCTION(821E4320, main_begin_menu);
H3_GAME_FUNCTION(821E45B0, game_options_make_for_menu);
H3_GAME_FUNCTION(821F10E0, font_cache_clear);
H3_GAME_FUNCTION(821F1F00, font_files_close);
H3_GAME_FUNCTION(821F56E0, map_file_find);
H3_GAME_FUNCTION(821F5C40, string_copy_base_name_lowercase);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821F74F0, user_set_unit);
H3_GAME_FUNCTION(821F7BB0, counted_datum_release);
H3_GAME_FUNCTION(821FC710, long_sound_add);
H3_GAME_FUNCTION(821FCFF8, object_play_sound_from_marker);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220A238, rules_find_object);
H3_GAME_FUNCTION(8220CB18, report_note_teams);
H3_GAME_FUNCTION(8220CC50, report_note_places);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(822210E8, bitstream_reset);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(8227ED00, film_file_finish);
H3_GAME_FUNCTION(8229E4A8, leaders_get);  // works out the scores
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8247A860, chud_show_saving_text);
H3_GAME_FUNCTION(82491C10, message_choose);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825901D0, game_strrchr);  // strrchr
H3_GAME_FUNCTION(8259E430, SwitchToThread);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are


    // Runs `Work` with the address of what the threads share, but not when nothing is shared yet, and not for the game's own thread: that has a
    // copy of its own
    template <class Function>
    void WithSharedState(PPCContext& ctx, uint8_t* base, Function Work)
    {
        constexpr uint32_t kGameThread = 3;
        if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kGameThread)
            return;
        GuestFrame frame(ctx, base, 32);
        const uint32_t guard = frame.Address(0);
        Call(ctx, base, shared_state_begin_reading, guard);
        Work(TlsSlot(ctx, tls::kPreferences));
        Call(ctx, base, stored_settings_release, guard);
    }

    // Writes a number there, and notes in byte 1 whether it is a new one
    void ChangeSharedState(PPCContext& ctx, uint8_t* base, uint32_t at, uint32_t value)
    {
        WithSharedState(ctx, base, [&](uint32_t state) {
            Store8(state + 1, Load32(state + at) != value ? 1 : 0);
            Store32(state + at, value);
        });
    }

    // Is a level loaded and running now?
    bool GameIsRunning(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 0xF820) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // Is this the number of one of the level's zone sets (the parts of it that are loaded together)?
    bool IsZoneSet(uint32_t number)
    {
        const uint32_t scenario = Load32(kScenario);
        return scenario != 0 && int32_t(number) >= 0 && int32_t(number) < int32_t(Load32(scenario + 84));
    }
}

// Tells the other threads a number of the game's state, at place 40.
//   In:  r3 the number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219F5D8, game_state_write_at_40, {
    const uint32_t value = ctx.r3.u32;
    WithSharedState(ctx, base, [&](uint32_t state) {
        Store32(state + 40, value);
        Store8(state + 1, 1);
    });
    return value;
})

// Gives that number.
//   Out: r3 = the number, or -1 when the game's own thread asks
// (name unconfirmed)
H3_REPLACE_INT(8219F660, game_state_read_at_40, {
    uint32_t value = kNone;
    WithSharedState(ctx, base, [&](uint32_t state) { value = Load32(state + 40); });
    return value;
})

// Tells the other threads the number at place 56, and whether it has changed.
//   In:  r3 the number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219F6E8, game_state_write_at_56, {
    const uint32_t value = ctx.r3.u32;
    ChangeSharedState(ctx, base, 56, value);
    return value;
})

// The same for place 60.
//   In:  r3 the number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219F780, game_state_write_at_60, {
    const uint32_t value = ctx.r3.u32;
    ChangeSharedState(ctx, base, 60, value);
    return value;
})

// Loads the fonts and pictures of the menus again, when another thread has asked for it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A0320, interface_files_load_again, {
    constexpr uint32_t kEndedHolder = 0x820010B0;  // the functions of a lock's holder that has nothing more to do
    GuestFrame frame(ctx, base, 16);
    const uint32_t holder = frame.Address(0);
    Call(ctx, base, font_lock_holder_create, holder);
    // The wish is done
    if (Call(ctx, base, game_state_read_at_40) != kNone)
    {
        Call(ctx, base, game_state_write_at_40, kNone);
        Call(ctx, base, noted_events_close);
    }
    Call(ctx, base, font_cache_clear);
    Call(ctx, base, font_files_close);
    Call(ctx, base, font_file_close);
    Call(ctx, base, fonts_choose_language);
    Call(ctx, base, kept_files_check);
    Call(ctx, base, fonts_load, 1u);
    Store32(holder, kEndedHolder);
    return Call(ctx, base, font_lock_release, holder + 4);
})

// Is a sound that plays still wanted? One that belongs to nobody always is; else its owner is asked, but not before the sound has really begun.
//   In:  r3 the sound
//   Out: r3 = 1 if so, or what playing_sound_may_go_on answers
// (name unconfirmed)
H3_REPLACE_INT(821A47F0, playing_sound_is_wanted, {
    // The table of all sounds that play {.., +4 (short) bits, .., +20 the owner's function, .., +148 when it began}, and the state of the
    // sound system {.., +155 (byte) ask in any case, .., +168 the time now}
    constexpr uint32_t kPlayingBytes = 192;
    enum { kIsNew = 1 << 0, kOwnerSaidNo = 1 << 5 };
    const uint32_t handle = ctx.r3.u32, sound = Element(Load32(kPlayedSounds), handle, kPlayingBytes);
    // There is nobody to ask, or it was asked already
    const uint32_t bits = Load16(sound + 4), owner = Load32(sound + 20);
    if ((bits & kIsNew) != 0 || (bits & kOwnerSaidNo) != 0 || owner == 0 || Load32(owner) == 0)
        return 1;
    // It begins later than now
    const uint32_t state = Load32(kSoundSystem);
    if (int32_t(Load32(sound + 148)) > int32_t(Load32(state + 168)) && Load8(state + 155) == 0)
        return 1;
    return Call(ctx, base, playing_sound_may_go_on, handle, owner, sound + 4);
})

// Asks the main loop to load a zone set, if it isn't loaded.
//   In:  r3 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821A9F50, main_request_zone_set_load, {
    const uint32_t zoneSet = ctx.r3.u32;
    if (!IsZoneSet(zoneSet))
        return zoneSet;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isLoaded = Call(ctx, base, scenario_zone_set_fully_loaded, zoneSet);
    // Nothing was asked for, and nothing is needed
    if (True(isLoaded) && Load8(kMainRequests + 78) == 0)
        return isLoaded;
    const uint32_t mustLoad = True(isLoaded) ? 0 : 1;
    Store8(kMainRequests + 78, mustLoad);
    Store32(kMainRequests + 96, zoneSet);
    return Call(ctx, base, chud_show_saving_text, mustLoad);
})

// Asks the main loop to change to a zone set.
//   In:  r3 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821A9FD8, main_request_zone_set_change, {
    const uint32_t zoneSet = ctx.r3.u32;
    if (!IsZoneSet(zoneSet))
        return zoneSet;
    const bool isNew = zoneSet != Load32(kZoneSet);
    // The same as now: only a request that is still there must be taken back
    if (isNew || Load8(kMainRequests + 77) != 0)
    {
        Store8(kMainRequests + 77, isNew ? 1 : 0);
        Store32(kMainRequests + 92, zoneSet);
    }
    return zoneSet;
})

// Saves the game when the main loop was asked to.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821AA040, main_do_save, {
    const uint32_t before = ctx.r3.u32;
    if (!GameIsRunning(ctx))
        return before;
    GuestFrame frame(ctx, base, 16);
    // Not while the game stands still: then it waits for later
    if (const uint32_t isPaused = Call(ctx, base, game_time_paused); True(isPaused))
        return isPaused;
    Call(ctx, base, main_pending_flags_clear);
    // +72 of the requests: which way of saving. After that both requests are done
    const uint32_t result = Call(ctx, base, main_do_level_begin_again, uint32_t(Load8(kMainRequests + 72)));
    Store8(kMainRequests + 71, 0);
    Store8(kMainRequests + 72, 0);
    return result;
})

// Loads the zone set that the main loop was asked for.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821AA1D0, main_do_zone_set_load, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t isGood = Call(ctx, base, zone_set_choose, Load32(kMainRequests + 96));
    uint32_t result = Call(ctx, base, chud_show_saving_text, 0u);
    // The parts of the level can't be loaded: back to the main menu
    if (!True(isGood))
        result = Call(ctx, base, main_begin_menu);
    Store8(kMainRequests + 78, 0);
    Store32(kMainRequests + 96, kNone);
    return result;
})

// Changes which pieces of the level are loaded, when the main loop was asked to.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821AA240, main_do_change_of_pieces, {
    uint32_t result = ctx.r3.u32;
    Store8(kMainRequests + 82, 0);
    if (GameIsRunning(ctx))
    {
        GuestFrame frame(ctx, base, 16);
        result = Call(ctx, base, zone_set_add_and_remove, kMainRequests + 100);
    }
    // +100 to +112: four words with the pieces that were wanted. The request is done
    for (uint32_t i = 100; i <= 112; i += 4)
        Store32(kMainRequests + i, 0);
    return result;
})

// Is there still room for one more of something? (The number is at 0xF830 of the game's state: five at most, and only four for something
// unimportant. Limp bodies ask this, so it probably counts them.)
//   In:  r3 isUnimportant: 1 if it isn't important
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821B9B38, game_has_room_for_more, {
    constexpr int32_t kMost = 5, kMostUnimportant = 4;
    const uint32_t isUnimportant = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t cursor = frame.Address(0);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, kPlayers));
    // Walks through all players, but does nothing with them: something was here once
    while (True(Call(ctx, base, players_iterator_next_active, cursor)))
    {
    }
    const int32_t count = int32_t(Load32(TlsSlot(ctx, kGame) + 0xF830));
    if (count >= kMost)
        return 0;
    return isUnimportant == 0 || count < kMostUnimportant ? 1 : 0;
})

// Gives an object and all that is attached to it a body in the physics, where one is missing.
//   In:  r3 stop when this object comes; r4 the object {.., +8 the next one on the same parent, +12 the first one attached to it, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BB9C8, objects_create_physics_bodies, {
    const uint32_t stop = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object);
    uint32_t result = stop, attached = Load32(data + 12);
    GuestFrame frame(ctx, base, 48);
    // +160 is the body
    if (Load32(data + 160) == kNone)
        result = Call(ctx, base, object_physics_body_create, object);
    // Then all that is attached to it, and what is attached to that
    while (attached != kNone && attached != stop)
    {
        const uint32_t attachedData = Data(ctx, attached);
        result = Call(ctx, base, objects_create_physics_bodies, stop, attached);
        attached = Load32(attachedData + 8);
    }
    return result;
})

// Deletes the bodies that an object, and all that is attached to it, have in the physics simulation.
//   In:  r3 stop when this object comes; r4 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BBC80, objects_delete_physics_bodies, {
    const uint32_t stop = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t attached = Load32(Data(ctx, object) + 12);
    GuestFrame frame(ctx, base, 48);
    uint32_t result = Call(ctx, base, object_delete_physics_bodies, object);
    // Then all that is attached to it, and what is attached to that
    while (attached != kNone && attached != stop)
    {
        const uint32_t attachedData = Data(ctx, attached);
        result = Call(ctx, base, objects_delete_physics_bodies, stop, attached);
        attached = Load32(attachedData + 8);
    }
    return result;
})

// Puts an object back into the physics, unless it is attached to another one.
//   In:  r3 object {.., +16 its parent, .., +160 its body}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BBE88, object_put_into_physics, {
    constexpr uint32_t kSize = 144, kIsFixed = 1u << 12;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if (Load32(data + 16) != kNone)
        return object;
    const uint32_t body = Load32(data + 160);
    // It has no body: make one
    if (body == kNone)
        return Call(ctx, base, object_reconnect_physics, object, 1u, 0u);
    // A body that is held in its place needn't move
    if ((Load32(Element(Load32(kPhysicsBodies), body, kSize) + 4) & kIsFixed) != 0)
        return object;
    return Call(ctx, base, object_restart_body, object, 0u);
})

// Makes room in the physics for another object: takes others out, first those that matter least.
//   In:  r3 the object that needs the room
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BE128, physics_make_room, {
    constexpr int32_t kMost = 1696;
    constexpr uint32_t kLastStep = 6;
    const uint32_t object = ctx.r3.u32;
    uint32_t result = object, isUrgent = 0, step = 1;
    GuestFrame frame(ctx, base, 48);
    // Too much memory is used, or all places in the table of bodies are taken
    while (int32_t(Load32(kPhysicsMemoryUsed)) > kMost || Load32(Load32(kPhysicsBodies) + 60) == Load32(Load32(kPhysicsBodies) + 32))
    {
        result = Call(ctx, base, physics_remove_one_object, step, isUrgent, 1u, object);
        if (True(result))
            continue;
        // Nothing found that matters so little: ask for more important ones, and at last for any
        if (step < kLastStep)
            ++step;
        else if (isUrgent == 0)
        {
            isUrgent = 1;
            step = 1;
        }
    }
    return result;
})

// Ends an object of the physics that holds on to another one: lets go of that, and deletes it when nobody else needs it.
//   In:  r3 the object {its functions, +4 the other one {its functions, +4 (short) size, +6 (short) how many hold it}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821C1520, physics_holder_end, {
    constexpr uint32_t kOwnFunctions = 0x820150F8, kBaseFunctions = 0x820150C8;
    const uint32_t holder = ctx.r3.u32, held = Load32(holder + 4);
    uint32_t result = holder;
    GuestFrame frame(ctx, base, 16);
    Store32(holder, kOwnFunctions);
    // An object without a size isn't counted
    if (Load16(held + 4) != 0)
    {
        const uint32_t count = Load16(held + 6) - 1u;
        Store16(held + 6, count);
        if (uint16_t(count) == 0)
        {
            result = Call(ctx, base, memory_region_contains, held);
            // Things in this part of the memory are never deleted
            if (True(result))
                Store16(held + 6, 1);
            else
                result = CallMethod(ctx, base, held, 0, 1u);
        }
    }
    Store32(holder, kBaseFunctions);
    return result;
})

// Reads the rules of a game type from a stream of bits.
//   In:  r3 where to put them {which kind, 0 = none, +4 the rules}; r4 the stream
//   Out: r3 = 1, or 0 when there is no such kind
// (name unconfirmed)
H3_REPLACE_INT(821C28D8, game_variant_read, {
    constexpr uint32_t kReadFunction = 20;
    const uint32_t variant = ctx.r3.u32, stream = ctx.r4.u32, rules = variant + 4;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 4u);
    Call(ctx, base, game_rules_begin, variant, kind);
    if (Load32(variant) == 0)
        return 0;
    Store16(rules + 424, Load16(rules + 424) & ~1u);
    CallMethod(ctx, base, rules, kReadFunction, stream);
    return 1;
})

// Prepares a stream of bits.
//   In:  r3 the stream; r4 its memory; r5 how large that is
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821CE428, bitstream_initialize, {
    const uint32_t stream = ctx.r3.u32, memory = ctx.r4.u32, size = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(stream, memory);
    Store32(stream + 4, memory + size);
    Store32(stream + 8, size);
    // {where the memory begins, +4 where it ends, +8 its size, +12 the smallest step, ..}
    Store32(stream + 12, 1);
    Call(ctx, base, bitstream_reset, stream, 0u);
    return stream;
})

// Gives a saved thing a name.
//   In:  r3 the thing {.., +8 its name, 16 letters of 16 bits, .., +297 (byte) finished}; r4 the name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821CEB10, saved_thing_set_name, {
    constexpr uint32_t kLetters = 16;
    const uint32_t thing = ctx.r3.u32, name = thing + 8, from = ctx.r4.u32;
    // Take the old name away
    for (uint32_t i = 0; i < kLetters * 2; i += 8)
        Store64(name + i, 0);
    // Letter after letter, until the 0 at the end; at most 15 letters
    for (uint32_t i = 0; i < kLetters; ++i)
    {
        const uint32_t letter = Load16(from + i * 2);
        Store16(name + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(name + (kLetters - 1) * 2, 0);
    Store8(thing + 297, 0);
    return thing;
})

// Calls all functions of a list that want to know about something.
//   In:  r3 {.., +116 how many, then for each 24 bytes: +124 where its data is, .., +132 the function, or 0}; r4 is added to the data's
//        address
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D5CF0, listeners_call_all, {
    const uint32_t list = ctx.r3.u32, toAdd = ctx.r4.u32;
    uint32_t result = list;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t i = 0; i < Load32(list + 116); ++i)
        if (const uint32_t entry = list + 124 + i * 24, function = Load32(entry + 8); function != 0)
            result = CallIndirect(ctx, base, function, Load32(entry) + toAdd);
    return result;
})

// Waits until a piece of work has been done, and does it itself as far as it can.
//   In:  r3 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D62A0, work_finish, {
    constexpr uint32_t kIsBusy = kStateMemoryIsThere + 56;
    const uint32_t how = ctx.r3.u32;
    uint32_t result = how;
    GuestFrame frame(ctx, base, 32);
    // Do one step after the other. Between them other threads have their turn
    while (Load32(kIsBusy) != 0)
    {
        result = Call(ctx, base, saved_game_write_step);
        if (Load32(kIsBusy) == 0)
            break;
        result = Call(ctx, base, SwitchToThread);
    }
    return result;
})

// Tells how much shield a player has, by the abilities ("traits") from the settings.
//   In:  r3 traits: the abilities {.., +4 (byte) 1 none, 2 the usual one, 3 twice, 4 three times, 5 four times as much; 0 unchanged}
//   Out: f1 = 0 to 4 times the usual shield
// (name unconfirmed)
H3_REPLACE_FLOAT(821D74D8, player_traits_get_shield_multiplier, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The settings of a match name five amounts, 0 means unchanged
    switch (Load8(ctx.r3.u32 + 4))
    {
    case 1:
        return 0.0;
    case 3:
        return 2.0;
    case 4:
        return 3.0;
    case 5:
        return 4.0;
    // 0 and 2, and all numbers that don't exist
    default:
        return 1.0;
    }
})

// Does a player play on the console that leads the game?
//   In:  r3 player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821E0818, player_belongs_to_this_console, {
    constexpr uint32_t kPlayerSize = 880;  // slot: {.., +108 (byte) known, +109 the console's name, 6 bytes}
    const uint32_t leader = TlsSlot(ctx, tls::kPlayersGlobals);
    if (Load8(leader + 108) == 0)
        return 0;
    const uint32_t player = TlsElement(ctx, kPlayers, ctx.r3.u32, kPlayerSize);
    for (uint32_t i = 0; i < 6; ++i)
        if (Load8(player + 20 + i) != Load8(leader + 109 + i))
            return 0;
    return 1;
})

// Closes the file of a film.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E1160, film_file_close, {
    constexpr uint32_t kIsClosing = kFilm + 0x101F8;
    uint32_t result = ctx.r3.u32;
    // It is being closed just now
    if (Load8(kIsClosing) != 0)
        return result;
    GuestFrame frame(ctx, base, 16);
    Store8(kIsClosing, 1);
    Call(ctx, base, film_file_finish, kFilm + 64);
    result = Call(ctx, base, film_state_clear);
    // No film is open, and there is no file
    Store8(kFilm + 0x101F0, 0);
    Store32(kFilm + 0x101F4, kNone);
    Store8(kIsClosing, 0);
    return result;
})

// Looks whether a film can be played: opens its file, and closes it again.
//   In:  r3, r4 passed on: which film
//   Out: r3 = what opening it gave, or 0 when another film is open
// (name unconfirmed)
H3_REPLACE_INT(821E1450, film_file_test, {
    const uint32_t film = ctx.r3.u32, path = ctx.r4.u32;
    if (Load32(kFilm + 64) != kNone)
        return 0;
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, film_file_open, film, path);
    Call(ctx, base, film_file_close);
    return result;
})

// Sets how fast a film is played.
//   In:  f1 the speed, 0 to the highest; r4 (byte) is kept with it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821E2DA0, film_set_speed, {
    constexpr uint32_t kFastest = 0x820242D4;  // 3.0
    ppc::FlushModeOff flushModeOff(ctx);
    double speed = ctx.f1.f64;
    if (!(speed > Real(kZero)))
        speed = Real(kZero);
    else if (!(speed < Real(kFastest)))
        speed = Real(kFastest);
    StoreFloat(kFilm + 0x101FC, speed);
    Store8(kFilm + 0x10200, ctx.r4.u32);
    return ctx.r3.u32;
})

// Prepares the game that is to be started next from what is known about it, with the saved map if there is one.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E4708, next_game_prepare, {
    GuestFrame frame(ctx, base, 63520);
    // {552 bytes what kind of game and which level, +552 the rules, .., +1168 the changed map {.., +256 the number of its level,
    // ..}, ..}
    const uint32_t description = frame.Address(0), variant = frame.Address(552), map = frame.Address(1168);
    Call(ctx, base, game_description_clear, description);
    Call(ctx, base, game_options_make_for_menu, description);
    Call(ctx, base, rules_make_valid, variant);
    if (!True(Call(ctx, base, map_variant_is_valid, map)))
        Call(ctx, base, map_variant_begin, map, Load32(map + 256));
    return Call(ctx, base, main_request_next_game, description);
})

// How long is a text with letters of 16 bits?
//   In:  r3 the text
//   Out: r3 = how many letters, 1024 at most
// (name unconfirmed)
H3_REPLACE_INT(821EBB00, wide_text_get_length, {
    uint32_t length = 0;
    while (length < 1024 && Load16(ctx.r3.u32 + length * 2) != 0)
        ++length;
    return length;
})

// Gets a big piece of memory for one of a few special purposes.
//   In:  r3 for what; r4 passed on; r5 how large; r6 a text: who wants it
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821EBD10, big_memory_get, {
    constexpr uint32_t kGet = 8;
    const uint32_t purpose = ctx.r3.u32, a = ctx.r4.u32, size = ctx.r5.u32, owner = ctx.r6.u32, store = Load32(kMainStore + 8);
    if (store == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t memory = CallMethod(ctx, base, store, kGet, purpose, a, size, owner);
    if (memory == 0)
        return 0;
    // Note who has it: 8 bytes for each purpose, and one bit that says that it is given out
    Store32(kMainStore + 12 + purpose * 8 + 4, memory);
    Store32(kMainStore + 12 + purpose * 8, owner);
    const uint32_t bits = kMainStore + 60 + uint32_t(int32_t(purpose) >> 5) * 4;
    Store32(bits, Load32(bits) | 1u << (purpose & 31));
    return memory;
})

// Gives such a piece back.
//   In:  r3 for what it was; r4 the memory
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EBDA8, big_memory_release, {
    constexpr uint32_t kRelease = 12;
    const uint32_t purpose = ctx.r3.u32, memory = ctx.r4.u32, store = Load32(kMainStore + 8);
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = CallMethod(ctx, base, store, kRelease, purpose, memory);
    const uint32_t bits = kMainStore + 60 + uint32_t(int32_t(purpose) >> 5) * 4;
    Store32(bits, Load32(bits) & ~(1u << (purpose & 31)));
    return result;
})

// Makes a matrix from a place and two directions.
//   In:  r3 the matrix {scale, +4 forward, +16 left, +28 up, +40 place}; r4 the place; r5 forward; r6 up
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821ECCD0, matrix4x3_from_point_and_axes, {
    const uint32_t matrix = ctx.r3.u32, place = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // Size 1, at the zero point for now
    StoreFloat(matrix, Real(kOne));
    for (uint32_t i = 40; i <= 48; i += 4)
        StoreFloat(matrix + i, Real(kZero));
    const uint32_t result = Call(ctx, base, basis_from_forward_and_up_axis, forward, up, matrix + 4, matrix + 16, matrix + 28);
    Copy(matrix + 40, place, 12);
    return result;
})

// Lets another thread do a piece of work with files.
//   In:  r3, r4, r5, r6, r9 what the work needs; r7, r8, r10 passed on
//   Out: r3 = the number of the work
// (name unconfirmed)
H3_REPLACE_INT(821ED558, file_work_begin, {
    constexpr uint32_t kDoWork = 0x821EF0F8;  // the function that does it
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, d = ctx.r6.u32, size = ctx.r7.u32;
    const uint32_t kind = ctx.r8.u32, e = ctx.r9.u32, done = ctx.r10.u32;
    GuestFrame frame(ctx, base, 368);
    const uint32_t work = frame.Address(0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, work, 0u, 288u);
    Store32(work, a);
    Store32(work + 4, b);
    Store32(work + 8, c);
    Store32(work + 12, d);
    Store32(work + 16, e);
    return Call(ctx, base, file_work_add, kind, work, size, kDoWork, done, 1u);
})

// Puts a text behind another one.
//   In:  r3 the first text, in a space of 256 bytes; r4 the text to add
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821EFCA8, text_append_256, {
    constexpr uint32_t kSpace = 256;
    const uint32_t text = ctx.r3.u32, toAdd = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    uint32_t length = 0;
    // Where does the first text end?
    while (length < kSpace && Load8(text + length) != 0)
        ++length;
    Call(ctx, base, csstrncpy, text + length, toAdd, kSpace - length);
    Store8(text + kSpace - 1, 0);
    return text;
})

// Is a map already on the hard disk?
//   In:  r3 the map's name
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821F36D8, map_is_on_hard_disk, {
    constexpr uint32_t kFiles = 15;
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, map_file_find) < kFiles ? 1 : 0;
})

// Makes the path of a map's file from its name.
//   In:  r3 the name, or a path; r4 where to put the path, 256 bytes
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(821F5CA8, map_name_make_path, {
    constexpr uint32_t kOutsideFormat = 0x8203D558, kUsualFormat = 0x82000E94;
    const uint32_t name = ctx.r3.u32, path = ctx.r4.u32;
    GuestFrame frame(ctx, base, 544);
    // A path to somewhere else: only its name counts, without a folder in front
    if (True(Call(ctx, base, path_is_absolute_outside_maps, name)))
    {
        const uint32_t plain = frame.Address(0);
        Store8(plain, 0);
        Call(ctx, base, string_copy_base_name_lowercase, name, plain);
        return Call(ctx, base, text_print_256, path, kOutsideFormat, plain);
    }
    // Only what is behind the last folder
    const uint32_t lastFolder = Call(ctx, base, game_strrchr, name, uint32_t('\\')), plain = frame.Address(256);
    Store8(plain, 0);
    Call(ctx, base, string_copy_base_name_lowercase, lastFolder == 0 ? name : lastFolder + 1, plain);
    return Call(ctx, base, text_print_256, path, kUsualFormat, plain);
})

// Do two names mean the same map?
//   In:  r3, r4 the names, or paths
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821F5D50, map_names_are_same, {
    const uint32_t name = ctx.r3.u32, other = ctx.r4.u32;
    GuestFrame frame(ctx, base, 544);
    const uint32_t path = frame.Address(256), otherPath = frame.Address(0);
    // Two different ways of writing a name can give the same path
    Store8(path, 0);
    Store8(otherPath, 0);
    Call(ctx, base, map_name_make_path, name, path);
    Call(ctx, base, map_name_make_path, other, otherPath);
    // Compare the two paths letter by letter, until the end
    for (uint32_t i = 0;; ++i)
    {
        const uint32_t letter = Load8(path + i);
        if (letter != Load8(otherPath + i))
            return 0;
        if (letter == 0)
            return 1;
    }
})

// Notes a number for one kind of thing, unless that kind may not have one.
//   In:  r3 {.., +5 (byte) the number}; r4 {.., +2 (byte) the kind}; r5 the number
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(821F6820, kind_set_number_if_allowed, {
    constexpr uint32_t kSize = 152, kMayNot = 0x20;
    const uint32_t globals = Load32(kGameGlobalsTag), list = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    const uint32_t kinds = Load32(TagData(Load32(list + 12)) + 4), to = ctx.r3.u32;
    if ((Load16(kinds + uint32_t(Byte(ctx.r4.u32 + 2)) * kSize + 10) & kMayNot) == 0)
        Store8(to + 5, ctx.r5.u32);
    return to;
})

// Gives one of the console's users another character to control, and lets go of the old one.
//   In:  r3 user; r4 the character, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F74F0, user_set_unit, {
    const uint32_t user = ctx.r3.u32, wanted = ctx.r4.u32, now = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 20 + user * 4;
    if (wanted == Load32(now))
        return user;
    GuestFrame frame(ctx, base, 48);
    // Only let go of the old one
    if (wanted == kNone)
    {
        const uint32_t result = Call(ctx, base, player_control_begin, user, kNone);
        Store32(now, kNone);
        return result;
    }
    // First let go of the old one, then take the new one
    Call(ctx, base, user_set_unit, user, kNone);
    Store32(now, wanted);
    return Call(ctx, base, player_control_begin, user, wanted);
})

// Deletes a sound that is being played, and lets go of what it was made from.
//   In:  r3 the sound
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F85C0, playing_sound_delete, {
    constexpr uint32_t kSize = 292;
    const uint32_t sound = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, counted_datum_release, Load32(Element(Load32(kLoopingSoundTable), sound, kSize) + 96));
    return Call(ctx, base, datum_delete, Load32(kLoopingSoundTable), sound);
})

// The same for a sound that goes on until it is stopped.
//   In:  r3 the sound
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FAA70, looping_sound_delete, {
    constexpr uint32_t kSize = 20;
    const uint32_t sound = ctx.r3.u32, entry = Element(Load32(kPendingSounds), sound, kSize);
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t source = Load32(entry + 8); source != kNone)
    {
        Call(ctx, base, counted_datum_release, source);
        Store32(entry + 8, kNone);
    }
    return Call(ctx, base, datum_delete, Load32(kPendingSounds), sound);
})

// Turns a number into 16 bits, to send it to other consoles.
//   In:  f1 the number, kept between 0 and the highest
//   Out: r3 = 0 to 65535
// (name unconfirmed)
H3_REPLACE_INT(821FBE50, scale_to_16_bits, {
    constexpr uint32_t kHighest = 0x82024F00;  // 3.1415927
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    double value = ctx.f1.f64;
    if (!(value > Real(kZero)))
        value = Real(kZero);
    else if (!(value < Real(kHighest)))
        value = Real(kHighest);
    ctx.f1.f64 = value;
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = Real(kHighest);
    return Call(ctx, base, real_quantize, 0u, 0u, 0u, 16u, 0u, 0u) & 0xFFFF;
})

// Plays a sound at the head of a character (a marker, which is a named place on its model).
//   In:  r3 {.., +4 the sound, +8 how strong}; r4 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821FC968, object_play_sound_at_marker, {
    constexpr uint32_t kMarkerName = 157;  // "head"
    const uint32_t what = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t marker = frame.Address(48);  // {.., +60 how it is turned, +96 its place}
    // {place, +12 how it is turned, +28 speed, +40 part of the level}
    const uint32_t source = frame.Address(0);
    Call(ctx, base, object_markers_get, object, kMarkerName, marker, 1u, 0u);
    Copy(source, marker + 96, 12);
    Call(ctx, base, matrix3x3_to_quaternion, marker + 60, source + 12);
    Copy(source + 28, kZeroVector, 12);
    Call(ctx, base, object_get_root_location, object, source + 40);
    ctx.f1.f64 = Real(what + 8);
    return Call(ctx, base, object_play_sound_from_marker, object, Load32(what + 4), kMarkerName, source);
})

// Plays a sound that comes from nowhere in the level, such as those of the menus.
//   In:  r3 the sound's tag; f1 how strong
//   Out: r3 = the playing sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821FD070, sound_play_without_place, {
    const uint32_t sound = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t how = frame.Address(0);
    // How it shall sound {(short) no place, +4 the strength, .., +76 and +80 which object and which part it belongs to: none,
    // ..}
    Store16(how, 0);
    Store8(how + 2, 0);
    Store8(how + 3, 0);
    StoreFloat(how + 4, ctx.f1.f64);
    Store32(how + 8, 0);
    Store32(how + 76, kNone);
    Store32(how + 80, kNone);
    for (uint32_t i = 84; i <= 96; i += 4)
        Store32(how + i, 0);
    return Call(ctx, base, sound_begin, sound, how);
})

// Starts a sound that goes on until it is stopped, with a given strength.
//   In:  r3 the sound's tag, or NONE; r4 what it belongs to; f1 how strong
//   Out: r3 = the playing sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821FE310, looping_sound_start, {
    constexpr uint32_t kSize = 28, kIsOn = 1;  // slot
    const uint32_t tag = ctx.r3.u32, owner = ctx.r4.u32;
    const double strength = ctx.f1.f64;
    if (tag == kNone)
        return kNone;
    GuestFrame frame(ctx, base, 16);
    // Is there a place in the table for it?
    const uint32_t sound = Call(ctx, base, long_sound_add, owner, tag, kNone, 0u);
    if (sound == kNone)
        return kNone;
    const uint32_t entry = TlsElement(ctx, tls::kLoopingSounds, sound, kSize);
    Store16(entry + 4, Load16(entry + 4) | kIsOn);
    StoreFloat(entry + 8, strength);
    return sound;
})

// What can a user's camera not look through? For the search from its place into the level.
//   In:  r3 user
//   Out: r3 = the bits for that search (64)
// (name unconfirmed)
H3_REPLACE_INT64(822058B8, camera_get_collision_bits, {
    constexpr uint32_t kSize = 352;  // slot
    constexpr uint32_t kFree = 4;  // a camera that flies around, as in films
    // {.., +4 the camera}. Before a level is there, there is none
    const uint32_t director = TlsSlot(ctx, tls::kDirectors) + ctx.r3.u32 * kSize;
    GuestFrame frame(ctx, base, 32);
    const uint32_t kind = director != 0 ? CallMethod(ctx, base, director + 4, 0) : kNone;
    return Load64(kLineTestSolid) | uint64_t(0x00100000) << 32 | (kind == kFree ? 8576u : 10628u) | 1u;
})

// Does a player take part in the round now, or can still come back?
//   In:  r3 player
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(822072B0, player_is_in_round, {
    constexpr uint32_t kIsThere = 1, kWaits = 2, kIsOut = 1u << 12;
    const uint32_t player = ctx.r3.u32, data = TlsElement(ctx, kPlayers, player, 880), bits = Load32(data + 4);
    if ((bits & (kIsThere | kWaits)) != kIsThere || Load32(data + 312) == kNone)
        return 0;
    if (Load32(data + 40) != kNone)  // a living character
        return 1;
    if ((bits & kIsOut) != 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    return True(Call(ctx, base, player_has_no_lives, player)) ? 0 : 1;
})

// Who leads a multiplayer game now?
//   Out: r3 = the team, or the player in games without teams; NONE when several are equal, or nobody plays
// (name unconfirmed)
H3_REPLACE_INT(822086C8, game_engine_get_leader, {
    GuestFrame frame(ctx, base, 144);
    // {player in the first place, .., +64 team in the first place, .., +96 (bytes) for each player place whether it is shared, .., +112 the
    // same for teams, .., +120 (short) how many players, +122 (short) how many teams}
    const uint32_t scores = frame.Address(0);
    Call(ctx, base, leaders_get, scores, 0u);
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const int32_t count = Short(scores + (hasTeams ? 122 : 120));
    const uint32_t isShared = Load8(scores + (hasTeams ? 112 : 96));
    if (count <= 0 || isShared != 0)
        return kNone;
    return Load32(scores + (hasTeams ? 64 : 0));
})

// Writes down the results at the end of a game, once.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82208E80, game_results_write, {
    const uint32_t game = TlsSlot(ctx, kGame);
    if (Load8(game + 0xF828) != 0 || Load8(game + 20) == simulation::kClient)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, report_note_teams);
    Call(ctx, base, report_note_places);
    return Call(ctx, base, game_note_finished);
})

// Finds what the rules of a multiplayer game know about an object, such as a flag or a ball.
//   In:  r3 object
//   Out: r3 = its entry {object, ..}, 16 bytes, or 0
// (name unconfirmed)
H3_REPLACE_INT(8220A238, rules_find_object, {
    constexpr uint32_t kCount = 0x13D50, kEntries = 0x13D54, kSize = 16;
    const uint32_t rules = TlsSlot(ctx, tls::kGameEngineGlobals), object = ctx.r3.u32;
    uint32_t found = 0;
    // The last one counts if there are several
    for (int32_t i = 0; i < int32_t(Load32(rules + kCount)); ++i)
        if (const uint32_t entry = rules + kEntries + uint32_t(i) * kSize; Load32(entry) == object)
            found = entry;
    return found;
})

// Somebody has taken such an object, or put it down: nobody waits for it any more, and the kind of game is told.
//   In:  r3 object; r4 passed on to the kind of game
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220A338, rules_object_was_touched, {
    constexpr uint32_t kTouched = 160, kWaits = 0x80;
    const uint32_t object = ctx.r3.u32, by = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = Call(ctx, base, rules_find_object, object), data = Data(ctx, object);
    Store16(data + 372, Load16(data + 372) & 0xFFFF & ~kWaits);
    // When it goes back by itself: never
    Store32(entry + 8, kNone);
    Store32(entry + 12, kNone);
    const uint32_t engine = EngineOfMatch(ctx);
    // (If no kind of game is played, this calls through the address 0. That never happens)
    return CallMethod(ctx, base, engine, kTouched, object, by);
})

// Looks up one of the texts that a multiplayer game shows.
//   In:  r3 which one; r4 where to put it (letters of 16 bits)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220C140, multiplayer_text_get, {
    const uint32_t which = ctx.r3.u32, to = ctx.r4.u32, globals = Load32(kGameGlobalsTag);
    // Without a text it stays empty
    Store16(to, 0);
    if (globals == 0 || Load32(globals + 416) == kNone)
        return which;
    const uint32_t multiplayer = TagData(Load32(globals + 416));
    if (int32_t(Load32(multiplayer)) <= 0)
        return which;
    // The first entry of the tag for multiplayer has the list of texts at +68
    const uint32_t texts = Load32(Load32(multiplayer + 4) + 68);
    return texts == kNone ? which : Call(ctx, base, text_list_find, texts, which, to);
})

// Changes a state that the rules keep for a player, and tells the others when it is a new one.
//   In:  r3 player; r4 the state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220C4A0, rules_player_set_state, {
    constexpr uint32_t kStates = 0x102B4, kSize = 24, kStateHasChanged = 64;
    const uint32_t player = ctx.r3.u32, state = ctx.r4.u32;
    const uint32_t entry = TlsSlot(ctx, tls::kGameEngineGlobals) + (player & 0xFFFF) * kSize + kStates;
    // Another console decides
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return entry;
    GuestFrame frame(ctx, base, 16);
    const int32_t before = Byte(entry + 20);
    const uint32_t result = Call(ctx, base, message_choose, entry, state);
    // It has stayed the same
    if (Byte(entry + 20) == before)
        return result;
    return Call(ctx, base, player_rules_changed, uint32_t(int32_t(int16_t(player))), kStateHasChanged);
})

// How much of a map or a film has arrived from another console?
//   Out: f1 = how many percent; 0 when nothing is sent
// (name unconfirmed)
H3_REPLACE_FLOAT(8220F028, transfer_get_progress, {
    // {(byte) known, (byte) running, .., +356 {.., +12 per piece, .., +20 how many pieces, +24 done}}
    if (Load8(kMovieRuns + 1) == 0 || Load8(kMovieRuns) == 0)
        return Real(kZero);
    const uint32_t transfer = Load32(kMovieRuns + 356), all = Load32(transfer + 20);
    if (all == 0)
        return Real(kZero);
    ppc::FlushModeOff flushModeOff(ctx);
    const double done = Single(Single(double(Load32(transfer + 24))) * Single(double(Load32(transfer + 12))));
    return Single(done / Single(double(all)));
})
