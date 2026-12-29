// Functions for the objects of film scenes, for the scripts' tables, for recorded movements, for numbers that change slowly, and for the
// kinds of games that come with the game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820ABB28, script_datum_delete_clearing_references);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820D4560, hs_thread_cursor_reset);
H3_GAME_FUNCTION(820D45D0, hs_thread_array_cursor_next);
H3_GAME_FUNCTION(8219D360, angles_to_directions);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BF968, string_list_get_text);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C29C8, game_rules_copy);
H3_GAME_FUNCTION(821C2AC0, game_rules_are_same);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC3F8, data_connect);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8220CDF8, game_kind_get_text);
H3_GAME_FUNCTION(822408E0, cinematic_object_new);
H3_GAME_FUNCTION(82240B88, cinematic_object_find);
H3_GAME_FUNCTION(82240C08, cinematic_object_get);
H3_GAME_FUNCTION(822411E8, cinematic_clips_destroy);
H3_GAME_FUNCTION(822415E8, cinematic_globals_take_state);
H3_GAME_FUNCTION(822416C0, cinematic_scene_take_state);
H3_GAME_FUNCTION(82241798, cinematic_lights_take_state);
H3_GAME_FUNCTION(82241950, hs_connect_scripts_of_level);
H3_GAME_FUNCTION(82241AD0, hs_free_steps_of_threads);
H3_GAME_FUNCTION(82241E68, recorded_animation_is_playing);
H3_GAME_FUNCTION(82241F08, recorded_animation_find);
H3_GAME_FUNCTION(82242978, arc_cosine_safe);
H3_GAME_FUNCTION(82242A50, curve_cosine);
H3_GAME_FUNCTION(82242BA8, interpolator_find);
H3_GAME_FUNCTION(82242D10, interpolator_shape_fraction);
H3_GAME_FUNCTION(82243218, scenario_interpolators_take_state);
H3_GAME_FUNCTION(822436A8, game_save_take_state);
H3_GAME_FUNCTION(82243788, crash_text_set_begin);
H3_GAME_FUNCTION(822437C8, crash_text_clear);
H3_GAME_FUNCTION(82243820, rules_are_valid);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(82243A08, game_rules_make_default);
H3_GAME_FUNCTION(82244198, wide_string_copy_48);
H3_GAME_FUNCTION(82244238, rules_forge_from_set);
H3_GAME_FUNCTION(8224CE10, hs_runtime_initialize_for_new_map);
H3_GAME_FUNCTION(8224CFE8, script_forget_level_values);
H3_GAME_FUNCTION(82265748, rules_read_general_part);
H3_GAME_FUNCTION(82266B48, player_traits_from_set);
H3_GAME_FUNCTION(82267C98, slayer_rules_from_set);
H3_GAME_FUNCTION(82268758, oddball_rules_from_set);
H3_GAME_FUNCTION(82268F38, ctf_rules_from_set);
H3_GAME_FUNCTION(822698A8, infection_rules_from_set);
H3_GAME_FUNCTION(8226A158, king_rules_from_set);
H3_GAME_FUNCTION(8226A928, territories_rules_from_menu);
H3_GAME_FUNCTION(8226B240, vip_rules_from_set);
H3_GAME_FUNCTION(8226BDF8, juggernaut_rules_from_set);
H3_GAME_FUNCTION(8226C6D0, assault_rules_from_set);
H3_GAME_FUNCTION(822B96A0, script_texts_connect);
H3_GAME_FUNCTION(822BC0E8, multiplayer_globals_get_game_engine_settings);
H3_GAME_FUNCTION(822BC148, game_engine_settings_find);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(82506518, hs_scripts_forget_threads);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // the film scene that runs: {tag, scene, .., +16 how many objects, +20 the objects, 40 bytes each, +4020 how many clips, +4024 the
    // clips}

    // Places in the game's memory
    constexpr uint32_t kZeroY = 0x8203AA94;  // the second part of the point 0, 0, 0
    constexpr uint32_t kZeroZ = 0x8203AA98;  // the third part of it
    constexpr uint32_t kRespawnTimes = 0x82040710;  // how long a player waits before they come back in Forge: 0, 3 to 10, 15, 30 or 60 seconds
    constexpr uint32_t kPlaybackBegins = 0x82745B40;  // the functions that begin each kind of recording
    constexpr uint32_t kCrashText = 0x828C4050;  // 512 letters about what the program did last
    constexpr uint32_t kCrashTextNow = 0x828C4250;  // where the next one goes

    enum KindOfGame : uint32_t { kCaptureTheFlag = 1, kSlayer, kOddball, kKingOfTheHill, kForge, kVip, kJuggernaut, kTerritories, kAssault,
        kInfection };
    // Where the settings of the games have the list of each kind of game {how many sets of rules, +4 the sets}, and how large one set is. The place
    // in this table is the number of the kind
    struct SetList { uint32_t at, bytes; };
    constexpr SetList kSetLists[] = {
        {}, {40, 80}, {16, 80}, {28, 80}, {76, 76}, {124, 68}, {112, 92}, {100, 84}, {88, 76}, {52, 88}, {64, 92}};
    // Finds a set of rules that comes with the game. Says whether there is one with this number
    bool FindBuiltInSet(uint32_t settings, uint32_t kind, uint32_t index, uint32_t& set)
    {
        const uint32_t list = settings + kSetLists[kind].at;
        if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(list)))
            return false;
        set = Load32(list + 4) + index * kSetLists[kind].bytes;
        return true;
    }
}

// Shows a text at the bottom of the picture during a film scene, if the level has it in the player's language.
//   In:  r3 text_: the name of the text
//        f1 seconds: for how long
//   Out: r3 = a leftover
H3_REPLACE_INT(82240830, cinematic_subtitle, {
    const double seconds = ctx.f1.f64;
    const uint32_t text_ = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    constexpr uint32_t kLonger = 0x82026484;  // 1.5
    const uint32_t text = frame.Address(0), scenario = Load32(kScenario);
    if (scenario == 0)
        return text_;
    // The level names a list with its texts for film scenes
    const uint32_t texts = Load32(scenario + 1572);
    Store16(text, 0);
    // The language isn't known yet: ask the console once
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    // The first letter is 0 if there is no such text
    const uint32_t isFound = Call(ctx, base, string_list_get_text, texts, text_, language, text);
    if (Load16(text) == 0)
        return isFound;
    // It stays 1.5 seconds longer than what is said
    const uint32_t scene = TlsSlot(ctx, tls::kCinematics);
    const double time = Single(seconds + Real(kLonger));
    Store32(scene + 32, text_);
    StoreFloat(scene + 36, time);
    StoreFloat(scene + 40, time);
    return isFound;
})

// Makes an object for a film scene and notes it under a name. The list is in the state of the scene (kSceneNow): +16 how many, +20 the entries
// with 40 bytes each {the name, +32 the object, +36 what kind of thing}. There is room for 100.
//   In:  r3 name: its name
//        r4 variant: which look it has
//        r5 tag: the tag of the thing
//        r6 kind: the kind of thing
//   Out: r3 = its place in the list, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822408E0, cinematic_object_new, {
    const uint32_t name = ctx.r3.u32, variant = ctx.r4.u32, tag = ctx.r5.u32, kind = ctx.r6.u32;
    GuestFrame frame(ctx, base, 480);
    constexpr uint32_t kMost = 100, kNameBytes = 32;
    if (name == 0 || Call(ctx, base, cinematic_object_find, name) != kNone)
        return kNone;
    const uint32_t countAt = TlsSlot(ctx, tls::kCinematicNow) + 16;
    const auto Entry = [&](uint32_t which) { return TlsSlot(ctx, tls::kCinematicNow) + 20 + which * 40; };
    // The first free place, or a new one at the end
    uint32_t index = 0;
    while (int32_t(index) < int32_t(Load32(countAt)) && Load32(Entry(index) + 32) != kNone)
        ++index;
    if (int32_t(index) >= int32_t(Load32(countAt)))
    {
        Store32(countAt, index + 1);
        if (index + 1 > kMost)
            return kNone;
    }
    // The description of the new object {.., +12 how it looks, .., +28 where, ..}
    const uint32_t description = frame.Address(0);
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
    Store32(description + 12, variant);
    Store32(description + 28, Load32(kZeroVector));
    Store32(description + 32, Load32(kZeroY));
    Store32(description + 36, Load32(kZeroZ));
    const uint32_t object = Call(ctx, base, object_new, description);
    // Note the object, its name and what kind of thing it is
    Store32(Entry(index) + 32, object);
    Call(ctx, base, csstrncpy, Entry(index), name, kNameBytes);
    Store8(Entry(index) + kNameBytes - 1, 0);
    Store32(Entry(index) + 36, kind);
    return Load32(Entry(index) + 32) != kNone ? index : kNone;
})

// Makes an object of the scene that runs, by its name, and hangs all things at it that belong to it.
//   In:  r3 name: its name
//   Out: r3 = a leftover
H3_REPLACE_INT(82240A28, cinematic_object_create, {
    const uint32_t name = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kObjectBytes = 116, kThingBytes = 56, kUnit = 0x756E6974;  // the letters "unit"
    const uint32_t tag = Load32(TlsSlot(ctx, tls::kCinematicNow) + 4);
    if (tag == kNone)
        return name;
    // Look for it by its name in the scene's tag {.., +60 how many objects, +64 the objects, ..}
    const uint32_t scene = TagData(tag), count = Load32(scene + 60), objects = Load32(scene + 64);
    uint32_t found = kNone;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        if (CompareTexts(objects + i * kObjectBytes, name) == 0)
            found = i;
    if (found == kNone)
        return name;
    // Make it: {its name, .., +36 its variant, .., +56 what kind of thing, .., +68 its tag, .., +104 how many things it has, +108 them}
    const uint32_t entry = objects + found * kObjectBytes;
    const uint32_t made = Call(ctx, base, cinematic_object_new, name, Load32(entry + 36), Load32(entry + 68), Load32(entry + 56));
    if (made == kNone)
        return made;
    // The things that it carries or wears {marker of the object, +4 name, +36 marker of the thing, .., +52 its tag}
    const auto ObjectOf = [&](uint32_t place) { return Load32(TlsSlot(ctx, tls::kCinematicNow) + 52 + place * 40); };
    uint32_t last = made;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(entry + 104)); ++i)
    {
        const uint32_t thing = Load32(entry + 108) + i * kThingBytes;
        last = Call(ctx, base, cinematic_object_new, thing + 4, 0u, Load32(thing + 52), kUnit);
        if (last != kNone)
            last = Call(ctx, base, object_attach_to_marker, ObjectOf(made), Load32(thing), ObjectOf(last), Load32(thing + 36));
    }
    return last;
})

// Prepares the clipping of a shot: planes at which some objects of the scene are cut off, each for a certain time.
//   In:  r3 shot: the number of the shot
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241058, cinematic_clips_initialize_for_shot, {
    const uint32_t shot = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kShotBytes = 164, kTagClipBytes = 44, kClipBytes = 132, kIsCut = 0x8000;
    // Forget those of the shot before
    uint32_t last = Call(ctx, base, cinematic_clips_destroy);
    const uint32_t tag = Load32(TlsSlot(ctx, tls::kCinematicNow) + 4), scene = tag != kNone ? TagData(tag) : 0;
    if (scene == 0 || int32_t(shot) < 0 || int32_t(shot) >= int32_t(Load32(scene + 72)))
        return last;
    // The shot in the tag {.., +44 how many clips, +48 the clips, ..}, and what is made of the clips: {the plane's middle, +12 its direction,
    // +24 from when, +28 until when, +32 how many objects, +36 the objects}
    const uint32_t shotAt = Load32(scene + 76) + shot * kShotBytes, now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const uint32_t clips = TlsSlot(ctx, tls::kCinematicNow) + 4024;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(shotAt + 44)); ++i)
    {
        const uint32_t from = Load32(shotAt + 48) + i * kTagClipBytes, clip = clips + i * kClipBytes;
        Copy(clip, from, 24);
        // The tag counts from the start of the shot, here it is the time of the game
        Store32(clip + 24, Load32(from + 24) + now);
        Store32(clip + 28, Load32(from + 28) + now);
        Store32(clip + 32, Load32(from + 32));
        // Which objects are cut: the tag has their names, look for those that the scene has made
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(from + 32)); ++j)
        {
            last = Load32(Load32(from + 36) + j * 4);
            if (last != kNone)
                last = Call(ctx, base, cinematic_object_get, last);
            if (last == kNone)
                continue;
            Store32(clip + 36 + j * 4, last);
            // A mark for the drawing
            const uint32_t data = Data(ctx, last);
            Store32(data + 4, Load32(data + 4) | kIsCut);
        }
    }
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 4020, Load32(shotAt + 44));
    return last;
})

// Makes an anchor: an object that nobody sees, at one of the level's points for film scenes. Other objects can be placed relative to it.
//   In:  r3 name: its name
//        r4 point: which point
//   Out: r3 = a leftover
H3_REPLACE_INT(822412C0, cinematic_object_create_cinematic_anchor, {
    const uint32_t name = ctx.r3.u32, point = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t out = name;
    if (point != kNone)
    {
        const uint32_t scenario = Load32(kScenario);
        // The level's cutscene flags, 28 bytes each {.., +8 the place, +20 where it looks, as two angles}
        const uint32_t points = Load32(scenario + 1076);
        const uint32_t globals = TagData(Load32(kGameGlobalsTagNumber));
        // The game's globals say which object is used as an anchor (+12). 0x7363656E are the letters "scen", for scenery
        const uint32_t anchorSettings = Load32(globals + 420) != 0 ? Load32(globals + 424) : 0;
        const uint32_t index = Call(ctx, base, cinematic_object_new, name, 0u, Load32(anchorSettings + 12), 0x7363656Eu);
        out = index;
        const uint32_t offset = index * 40;
        // It was made: bring it to the point
        if (index != kNone && Load32(offset + TlsSlot(ctx, tls::kCinematicNow) + 52) != kNone)
        {
            const uint32_t pointOffset = point * 28;
            const uint32_t pointAt = points + pointOffset;
            Call(ctx, base, angles_to_directions, frame.Address(16), frame.Address(0), pointAt + 20);
            return Call(ctx, base, object_move_and_tell, Load32(offset + TlsSlot(ctx, tls::kCinematicNow) + 52), pointAt + 8,
                frame.Address(16), frame.Address(0), 0u, 0u);
        }
    }
    return out;
})

// Takes a piece of the game state for the state of film scenes.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822415E8, cinematic_globals_take_state, {
    constexpr uint32_t kGameStateSetCinematicGlobals = 0x8223F330;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kCinematics, kGameStateSetCinematicGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82241688, cinematic_globals_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, cinematic_globals_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822416A0, cinematic_globals_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kCinematics + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the scene that runs.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822416C0, cinematic_scene_take_state, {
    constexpr uint32_t kGameStateSetCinematicNewGlobals = 0x8223F340;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kCinematicNow, kGameStateSetCinematicNewGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82241760, cinematic_scene_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, cinematic_scene_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241778, cinematic_scene_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kCinematicNow + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes a piece of the game state for the lights of a scene.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82241798, cinematic_lights_take_state, {
    constexpr uint32_t kGameStateSetCinematicLightGlobals = 0x8223F350;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kCinematicLights, kGameStateSetCinematicLightGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82241838, cinematic_lights_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, cinematic_lights_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241850, cinematic_lights_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kCinematicLights + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Prepares the scripts of a new level.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82241940, hs_initialize_for_new_map, {
    return Call(ctx, base, hs_connect_scripts_of_level);
})

// Connects the table of steps with the scripts of the level, and clears the tables for running scripts.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241950, hs_connect_scripts_of_level, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t scenario = Load32(kScenario);
    if (scenario != 0)
    {
        // All scripts are one table of steps. Bit 2 of +42: it has no memory yet, so it gets the steps of the level
        const uint32_t nodes = Load32(kScriptNodes);
        if ((uint32_t(Load16(nodes + 42)) & 2) != 0)
            Call(ctx, base, data_connect, nodes, Load32(scenario + 1188), Load32(scenario + 1192));
        // The level has scripts, or at least no source of any
        if (Load32(scenario + 1012) != 0 || int32_t(Load32(scenario + 1048)) <= 0)
        {
            Call(ctx, base, script_texts_connect);
            Call(ctx, base, hs_scripts_forget_threads);
        }
    }
    // Two more tables: they can be used from now on (+41), and are empty
    Store8(TlsSlot(ctx, tls::kObjectLists) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kObjectLists));
    Store8(TlsSlot(ctx, tls::kObjectListEntries) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kObjectListEntries));
    return Call(ctx, base, hs_runtime_initialize_for_new_map);
})

// Ends the scripts of a level.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241A18, hs_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, hs_free_steps_of_threads);
    // The steps belong to the level, which goes away: the table must not point at them any more. Bit 2: it has no memory
    const uint32_t nodes = Load32(kScriptNodes);
    const uint32_t flags = Load16(nodes + 42);
    if ((flags & 2) == 0)
    {
        Store32(nodes + 68, 0);
        Store32(nodes + 76, 0);
        Store8(nodes + 41, 0);
        Store16(nodes + 42, flags | 2);
    }
    const uint32_t done = Call(ctx, base, script_forget_level_values);
    // The other two tables can't be used any more
    Store8(TlsSlot(ctx, tls::kObjectLists) + 41, 0);
    Store8(TlsSlot(ctx, tls::kObjectListEntries) + 41, 0);
    return done;
})

// Throws the tables of the scripts away.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82241A90, hs_dispose, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t done = Call(ctx, base, data_dispose, Load32(kScriptNodes));
    Store8(TlsSlot(ctx, tls::kHsGlobals) + 41, 0);
    return done;
})

// Ends all threads of a certain kind, and takes the steps out of the table that aren't part of the level.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82241AD0, hs_free_steps_of_threads, {
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kThreadBytes = 1316, kNodeBytes = 24, kOwnKind = 2, kHasNoMemory = 2, kFromLevel = 8;
    uint32_t last = ctx.r3.u32;
    // Go through all threads and end those of kind 2, which aren't scripts of the level
    if (Load8(TlsSlot(ctx, tls::kScriptRuntime)) != 0)
    {
        const uint32_t walk = frame.Address(0);
        Call(ctx, base, hs_thread_cursor_reset, walk);
        for (last = Call(ctx, base, hs_thread_array_cursor_next, walk); last != kNone; last = Call(ctx, base, hs_thread_array_cursor_next, walk))
            if (Load8(TlsElement(ctx, tls::kScriptThreads, last, kThreadBytes) + 28) == kOwnKind)
                Call(ctx, base, script_datum_delete_clearing_references, last);
    }
    const uint32_t nodes = Load32(kScriptNodes);
    if ((Load16(nodes + 42) & kHasNoMemory) != 0)
        return last;
    // The steps {.., +6 marks, ..}: some came with the level, the others go
    uint32_t node = Call(ctx, base, data_next_handle, nodes, kNone);
    while (node != kNone)
    {
        if ((Load16(Load32(nodes + 68) + (node & 0xFFFF) * kNodeBytes + 6) & kFromLevel) == 0)
            Call(ctx, base, datum_delete, nodes, node);
        const uint32_t next = Call(ctx, base, data_next_index, nodes, (node + 1) & 0xFFFF);
        node = next != kNone ? Load16(Load32(nodes + 68) + Load32(nodes + 36) * next) << 16 | next : kNone;
    }
    return ctx.r3.u32;
})

// Makes the table for recorded movements that are played; there can be one at a time.
//   Out: r3 = the table
H3_REPLACE_INT(82241C28, recorded_animations_initialize, {
    constexpr uint32_t kTableName = 0x8203EF40, kTableHandle = 0x82783204;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Call(ctx, base, data_make, kTableName, 1u, 160u, 0u, kTableHandle);
    Store32(tls::kRecordedAnimations + Load32(ctx.r13.u32), table);
    return table;
})

// Clears the table of recorded movements.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(82241C70, recorded_animations_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kRecordedAnimations) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kRecordedAnimations));
})

// Notes that the table of recorded movements doesn't belong to a level any more.
H3_REPLACE_INT(82241C88, recorded_animations_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kRecordedAnimations) + 41, 0);
    return ctx.r3.u32;
})

// Lets a figure do what has been recorded in the level.
//   In:  r3 unit: the figure
//        r4 recording: which recording
//        r5 flags: marks for how to play it
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82241CA0, recorded_animation_play, {
    const uint32_t unit = ctx.r3.u32, recording = ctx.r4.u32, flags = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kEntryBytes = 160, kRecordingBytes = 64, kThinks = 1, kThoughtForItself = 4, kFollowsRecording = 0x200000;
    const uint32_t scenario = Load32(kScenario);
    if (unit == kNone || int16_t(recording) == -1 || int16_t(recording) >= int32_t(Load32(scenario + 620)))
        return 0;
    // Does the unit act by a recording already?
    uint32_t play = Call(ctx, base, recorded_animation_find, unit, frame.Address(0));
    const uint32_t source = Load32(scenario + 624) + Signed16(recording) * kRecordingBytes;
    if (True(Call(ctx, base, recorded_animation_is_playing, unit)))
        return 0;
    if (play == 0)
    {
        // No entry for it yet: take a new one
        const uint32_t index = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kRecordedAnimations));
        play = TlsElement(ctx, tls::kRecordedAnimations, index, kEntryBytes);
        if (index == kNone || play == 0)
            return 0;
    }
    // It begins at the start of the recording {.., +32 its version, +34 .., +36 how long, .., +56 its data}
    const uint32_t bits = Load16(play + 10) & ~1u;
    Store32(play + 4, unit);
    Store32(play + 12, 0);
    Store16(play + 8, Load16(source + 36));
    Store32(play + 16, Load32(source + 56));
    Store16(play + 10, bits);
    // Each version of recordings has its own functions for reading them
    const uint32_t version = Load8(source + 32) - 1;
    Store16(play + 156, version);
    CallIndirect(ctx, base, Load32(Load32(kPlaybackBegins + version * 4)), play + 144, play + 20, play + 16, uint32_t(Load8(source + 34)), 0u, 0u,
        bits);
    // The recording moves the figure from here on, not its own thoughts. Remember whether it had any
    Call(ctx, base, unit_update_held_flags, unit, 1u);
    const uint32_t thinks = Load32(Data(ctx, unit) + 372) & kThinks;
    Store16(play + 10, (Load16(play + 10) & ~kThoughtForItself) | (thinks != 0 ? kThoughtForItself : 0));
    const uint32_t data = Data(ctx, unit);
    Store32(data + 372, Load32(data + 372) & ~kThinks);
    Store32(data + 372, Load32(data + 372) | kFollowsRecording);
    Store16(play + 10, Load16(play + 10) | flags);
    return 1;
})

// Takes a piece of the game state for the table of recorded movements, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82241F98, recorded_animations_take_state, {
    constexpr uint32_t kGameStateConnectRecordedAnimations = 0x82241C10;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kRecordedAnimations, kGameStateConnectRecordedAnimations);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82242038, recorded_animations_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kRecordedAnimations + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Connects the table of bodies that stand for figures with its place in the game state.
//   In:  r3 state: the place
//   Out: r3 = where this thread keeps the table
H3_REPLACE_INT(82242058, havok_proxies_connect, {
    const uint32_t state = ctx.r3.u32;
    const uint32_t tableAt = tls::kPhysicsProxies + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, tableAt, state);
    return tableAt;
})

// Makes the table for 16 bodies that stand for figures in the physics.
//   Out: r3 = the table
H3_REPLACE_INT(82242070, havok_proxies_initialize, {
    constexpr uint32_t kTableName = 0x8203EF5C, kTableHandle = 0x82783210;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Call(ctx, base, data_make, kTableName, 16u, 68u, 0u, kTableHandle);
    Store32(tls::kPhysicsProxies + Load32(ctx.r13.u32), table);
    return table;
})

// Throws that table away.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822420B8, havok_proxies_dispose, {
    return Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kPhysicsProxies));
})

// Clears that table for a new level.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(822420C8, havok_proxies_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kPhysicsProxies) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kPhysicsProxies));
})

// Takes a piece of the game state for the table of bodies that stand for figures, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822427C8, havok_proxies_take_state, {
    constexpr uint32_t kHavokProxiesConnect = 0x82242058;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kPhysicsProxies, kHavokProxiesConnect);
})

// Works out 1 divided by the square root of a number.
//   In:  f1 value: the number
//   Out: f1 = the result
H3_REPLACE_DOUBLE(82242920, fraction_inverse_root, {
    const double value = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    return Single(Real(kOne) / Single(std::sqrt(value)));
})

// Gives the fourth part of a rotation as an angle.
//   In:  r3 the rotation, four numbers
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_DOUBLE(82242938, fraction_from_stored_angle, {
    constexpr uint32_t kPlace = 0x820242D8;
    const uint32_t rotation = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    ctx.f1.f64 = std::fabs(Real(rotation + 12));
    Call(ctx, base, arc_cosine_safe);
    const double half = ctx.f1.f64;
    return Single(half * Real(kPlace));
})

// Takes the minus away from a number.
//   In:  f1 value: the number
//   Out: f1 = the result
H3_REPLACE_DOUBLE(82242970, fraction_absolute, {
    const double value = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    return std::fabs(value);
})

// Looks for one of the numbers that change slowly, by its name.
//   In:  r3 name: its name
//        r4 indexOut: gets its place in the list, or kNone; 0 if nobody wants it
//   Out: r3 = its state, or 0
// (name unconfirmed)
H3_REPLACE_INT(82242BA8, interpolator_find, {
    const uint32_t name = ctx.r3.u32, indexOut = ctx.r4.u32;
    constexpr uint32_t kNameBytes = 36, kStateBytes = 32;
    // The level's list of interpolators (that is what the game calls these numbers) {the name, .., 36 bytes}
    const uint32_t scenario = Load32(kScenario);
    if (TlsSlot(ctx, tls::kInterpolators) != 0 && scenario != 0 && name != 0)
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scenario + 1664)); ++i)
        {
            if (Load32(Load32(scenario + 1668) + i * kNameBytes) != name)
                continue;
            // The memory begins with the name that was asked for last. Behind it are the states
            Store32(TlsSlot(ctx, tls::kInterpolators), name);
            if (indexOut != 0)
                Store32(indexOut, i);
            return TlsSlot(ctx, tls::kInterpolators) + 4 + i * kStateBytes;
        }
    // There is none with this name
    if (indexOut != 0)
        Store32(indexOut, kNone);
    return 0;
})

// Takes a piece of the game state for the numbers that change slowly.
//   Out: r3 = where it is
H3_REPLACE_INT(82242C50, scenario_interpolators_initialize, {
    constexpr uint32_t kPieceName = 0x8203EF74, kPieceHandle = 0x8278321C;
    GuestFrame frame(ctx, base, 16);
    const uint32_t interpolators = Call(ctx, base, scenario_interpolators_take_state, kPieceHandle, kPieceName, 0u, 516u);
    Store32(tls::kInterpolators + Load32(ctx.r13.u32), interpolators);
    return interpolators;
})

// Forgets where these numbers are.
H3_REPLACE_INT(82242C98, scenario_interpolators_dispose, {
    Store32(tls::kInterpolators + Load32(ctx.r13.u32), 0);
    return ctx.r3.u32;
})

// Clears these numbers for a new level.
//   Out: r3 = where they are, or 0
H3_REPLACE_INT(82242CB0, scenario_interpolators_initialize_for_new_map, {
    if (TlsSlot(ctx, tls::kInterpolators) == 0)
        return TlsSlot(ctx, tls::kInterpolators);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kInterpolators), 0u, 516u);
    return TlsSlot(ctx, tls::kInterpolators);
})

// Does nothing.
H3_REPLACE_INT(82242CD0, interpolators_do_nothing_1, {
    return ctx.r3.u32;
})

// Gives the present value of a number that changes slowly, after its curve.
//   In:  r3 index: its place in the list
//   Out: f1 = the value
H3_REPLACE_DOUBLE(82242CD8, interpolator_get_shaped_value, {
    const uint32_t index = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t offset = index << 5;
    const uint32_t entry = offset + TlsSlot(ctx, tls::kInterpolators);
    const uint32_t state = entry + 4;
    // The state begins with how far it is; the curve makes the value out of that
    if (state == 0)
        return Real(kZero);
    ctx.f1.f64 = Real(entry + 4);
    Call(ctx, base, interpolator_shape_fraction, index);
    return ctx.f1.f64;
})

// Does nothing.
H3_REPLACE_INT(82242D08, interpolators_do_nothing_2, {
    return ctx.r3.u32;
})

// Gives the present value of a number that changes slowly.
//   In:  r3 name: its name
//        r4 isShaped: 1 to send it through its curve
//   Out: f1 = the value, 0 if there is no such number
H3_REPLACE_DOUBLE(82242E90, interpolator_get_current_value, {
    const uint32_t name = ctx.r3.u32, isShaped = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    Store32(frame.Address(0), kNone);
    const uint32_t state = Call(ctx, base, interpolator_find, name, frame.Address(0));
    const double zero = Real(kZero);
    if (state == 0)
        return zero;
    // How far it is, without the curve
    const double plain = Real(state);
    if (!True(isShaped))
        return plain;
    // The original has the function interpolator_get_shaped_value here once more
    const uint32_t index = Load32(frame.Address(0));
    const uint32_t offset = index << 5;
    const uint32_t entry = offset + TlsSlot(ctx, tls::kInterpolators);
    const uint32_t stateToo = entry + 4;
    if (stateToo == 0)
        return zero;
    ctx.f1.f64 = Real(entry + 4);
    Call(ctx, base, interpolator_shape_fraction, index);
    return ctx.f1.f64;
})

// Tells which value a number that changes slowly will have some seconds from now.
//   In:  r3 name: its name
//        r5 isShaped: 1 to send it through its curve
//        f1 delta: how many seconds from now
//   Out: f1 = the value
H3_REPLACE_DOUBLE(82243100, interpolator_evaluate_at_time_delta, {
    const double delta = ctx.f1.f64;
    const uint32_t name = ctx.r3.u32, isShaped = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Find the value that moves by its name: {.., +4 the first value, +8 the last one, +12 the time now, +16 it begins, +20 it ends, .., +28 how}
    const uint32_t number = frame.Address(0);
    Store32(number, kNone);
    const uint32_t state = Call(ctx, base, interpolator_find, name, number);
    const double zero = Real(kZero);
    if (state == 0 || !(Real(state + 20) > Real(state + 16)))
        return zero;
    // Which part of its time will be over then?
    const double begin = Real(state + 16), end = Real(state + 20), one = Real(kOne);
    double part = Single(Single(Single(Real(state + 12) + delta) - begin) / Single(end - begin));
    if (part < zero)
        part = zero;
    // Change slowly at the beginning and the end, or evenly
    if ((Load8(state + 28) & 2) != 0)
    {
        ctx.f1.f64 = part;
        Call(ctx, base, curve_cosine);
        part = ctx.f1.f64;
    }
    else if (!(part > zero))
        part = zero;
    else if (!(part < one))
        part = one;
    // Between the first and the last value
    const double value = Single(Single(one - part) * Real(state + 4) + Single(Real(state + 8) * part));
    if (!True(isShaped))
        return value;
    ctx.f1.f64 = value;
    Call(ctx, base, interpolator_shape_fraction, Load32(number));
    return ctx.f1.f64;
})

// Takes a piece of the game state for the numbers that change slowly.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82243218, scenario_interpolators_take_state, {
    constexpr uint32_t kGameStateSetScenarioInterpolatorGlobals = 0x82242A40;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kInterpolators, kGameStateSetScenarioInterpolatorGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822432B8, scenario_interpolators_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, scenario_interpolators_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(822432D0, scenario_interpolators_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kInterpolators + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for the saving of the game.
//   Out: r3 = where it is
H3_REPLACE_INT(82243300, game_save_initialize, {
    constexpr uint32_t kPieceName = 0x8203EF9C, kPieceHandle = 0x82783238;
    GuestFrame frame(ctx, base, 16);
    const uint32_t state = Call(ctx, base, game_save_take_state, kPieceHandle, kPieceName, 0u, 24u);
    Store32(tls::kGameSave + Load32(ctx.r13.u32), state);
    return state;
})

// Notes that nobody wants to save the game yet.
H3_REPLACE_INT(82243348, game_save_initialize_for_new_map, {
    // Clear 6 words
    SetToZero(TlsSlot(ctx, tls::kGameSave), 24);
    Store32(TlsSlot(ctx, tls::kGameSave) + 20, kNone);
    Store32(TlsSlot(ctx, tls::kGameSave) + 16, kNone);
    Store32(TlsSlot(ctx, tls::kGameSave), 0);
    return ctx.r3.u32;
})

// Takes a piece of the game state for the saving of the game.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(822436A8, game_save_take_state, {
    constexpr uint32_t kGameStateSetGameSaveGlobals = 0x822432F0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kGameSave, kGameStateSetGameSaveGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(82243748, game_save_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_save_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(82243760, game_save_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kGameSave + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Prepares the text about what the program did last.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82243780, crash_text_begin, {
    return Call(ctx, base, crash_text_set_begin);
})

// Writes the first text, and notes where it is.
//   Out: r3 = the address of that note
// (name unconfirmed)
H3_REPLACE_INT(82243788, crash_text_set_begin, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, crash_text_clear);
    Store32(kCrashTextNow, kCrashText);
    return kCrashTextNow;
})

// Writes the first text about what the program did last ("failed to get object information"), so that a report of a crash never has old notes.
//   Out: r3 = always kNone
// (name unconfirmed)
H3_REPLACE_INT(822437C8, crash_text_clear, {
    constexpr uint32_t kFirstText = 0x8203EFB8, kCrashTextEnd = 0x828C424F, kCrashTextState = 0x828C4254;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, csstrncpy, kCrashText, kFirstText, 512u);
    Store32(kCrashTextNow, 0);
    // The last of the 512 letters ends the text in any case
    Store8(kCrashTextEnd, 0);
    Store32(kCrashTextState, 0);
    return kNone;
})

// Tells whether the rules of a game contain nothing that isn't allowed.
//   In:  r3 the rules
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82243820, rules_are_valid, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 640);
    if (Load32(kLevelState) == 2)
    {
        Store32(frame.Address(0), 0);
        // Begin with everything 0
        Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
        Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
        Call(ctx, base, game_rules_copy_as_kind, frame.Address(0), rules);
        return Call(ctx, base, rules_make_valid, frame.Address(0));
    }
    return 1;
})

// Tells whether the rules are allowed, or at least are so after the game's own copying has corrected them.
//   In:  r3 the rules
//   Out: r3 = 1 when they are allowed; else what game_rules_copy leaves
// (name unconfirmed)
H3_REPLACE_INT(822438B0, rules_are_valid_after_packing, {
    const uint32_t rules = ctx.r3.u32;
    constexpr uint32_t kSettingsBytes = 608;
    GuestFrame frame(ctx, base, 640);
    const uint32_t isValid = Call(ctx, base, rules_are_valid, rules);
    if (True(isValid))
        return isValid;
    // Not allowed as they are: make a copy with the game's own function, which also corrects it. Everything in the copy is 0 before
    const uint32_t copy = frame.Address(0);
    Store32(copy, 0);
    Call(ctx, base, memory_fill, copy + 4, 0u, uint32_t(kSettingsBytes));
    Call(ctx, base, memory_fill, copy + 4, 0u, uint32_t(kSettingsBytes));
    // The original also compares the copy with the rules, but does nothing with the result: it only gives back what the copying has left in r3
    return Call(ctx, base, game_rules_copy, copy, rules);
})

// Corrects everything in the rules that isn't allowed.
//   In:  r3 the rules
//   Out: r3 = 1 if nothing had to be changed
// (name unconfirmed)
H3_REPLACE_INT(82243980, rules_make_valid, {
    const uint32_t rules = ctx.r3.u32;
    GuestFrame frame(ctx, base, 640);
    Store32(frame.Address(0), 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    Call(ctx, base, memory_fill, frame.Address(4), 0u, 608u);
    Call(ctx, base, game_rules_copy, frame.Address(0), rules);
    const uint32_t isSame = Call(ctx, base, game_rules_are_same, frame.Address(0), rules);
    Call(ctx, base, memory_copy, rules, frame.Address(0), 612u);
    return isSame;
})

// Tells how many sets of rules come with the game for a kind of game.
//   In:  r3 kind: 1 Capture the Flag, 2 Slayer, 3 Oddball, 4 King of the Hill, 5 Forge, 6 VIP, 7 Juggernaut, 8 Territories, 9 Assault, 10 Infection
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82243AD8, built_in_rules_count, {
    const uint32_t kind = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t gameEngineSettings = Call(ctx, base, multiplayer_globals_get_game_engine_settings);
    const uint32_t index = kind - 1;
    // The settings have a list for each kind {how many, where}, in another order than the numbers of the kinds
    if (gameEngineSettings == 0 || index > 9)
        return 0;
    // Capture the Flag
    if (index == 0)
        return Load32(gameEngineSettings + 40);
    // Slayer
    if (index == 1)
        return Load32(gameEngineSettings + 16);
    // Oddball
    if (index == 2)
        return Load32(gameEngineSettings + 28);
    // King of the Hill
    if (index == 3)
        return Load32(gameEngineSettings + 76);
    // Forge
    if (index == 4)
        return Load32(gameEngineSettings + 124);
    // VIP
    if (index == 5)
        return Load32(gameEngineSettings + 112);
    // Juggernaut
    if (index == 6)
        return Load32(gameEngineSettings + 100);
    // Territories
    if (index == 7)
        return Load32(gameEngineSettings + 88);
    // Assault
    if (index == 8)
        return Load32(gameEngineSettings + 52);
    // Infection
    return Load32(gameEngineSettings + 64);
})

// Makes the rules of a game from a set that comes with the game. All kinds go the same way: is there such a set, begin with the usual rules,
// then the function of this kind reads the set.
//   In:  r3 kind: 1 Capture the Flag, 2 Slayer, 3 Oddball, 4 King of the Hill, 5 Forge, 6 VIP, 7 Juggernaut, 8 Territories, 9 Assault, 10 Infection
//        r4 index: which set
//        r5 out: gets the rules
//   Out: r3 = 1 if there is such a set
// (name unconfirmed)
H3_REPLACE_INT(82243C38, built_in_rules_get, {
    const uint32_t kind = ctx.r3.u32, index = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kIsBuiltIn = 1;
    // The tag of the game has a list of rules for each kind of game
    const uint32_t settings = Call(ctx, base, multiplayer_globals_get_game_engine_settings);
    uint32_t set = 0;
    if (settings == 0 || kind < kCaptureTheFlag || kind > kInfection || !FindBuiltInSet(settings, kind, index, set))
        return 0;
    // Begin with the usual rules of this kind. They aren't marked as built in
    Call(ctx, base, game_rules_make_default, out, kind);
    Store16(out + 428, Load16(out + 428) & ~kIsBuiltIn);
    // Each kind has its own function that knows its settings
    // The rules begin behind the four bytes that say which kind it is
    const uint32_t rules = out + 4;
    switch (kind)
    {
    case kCaptureTheFlag:
        Call(ctx, base, ctf_rules_from_set, rules, set);
        break;
    case kSlayer:
        Call(ctx, base, slayer_rules_from_set, rules, set);
        break;
    case kOddball:
        Call(ctx, base, oddball_rules_from_set, rules, set);
        break;
    case kKingOfTheHill:
        Call(ctx, base, king_rules_from_set, rules, set);
        break;
    case kForge:
        Call(ctx, base, rules_forge_from_set, set, rules);
        break;
    case kVip:
        Call(ctx, base, vip_rules_from_set, rules, set);
        break;
    case kJuggernaut:
        Call(ctx, base, juggernaut_rules_from_set, rules, set);
        break;
    case kTerritories:
        Call(ctx, base, territories_rules_from_menu, rules, set);
        break;
    case kAssault:
        Call(ctx, base, assault_rules_from_set, rules, set);
        break;
    default:
        Call(ctx, base, infection_rules_from_set, rules, set);
    }
    // All other settings stay the usual ones
    return 1;
})

// Gives the name and the description of a set of rules that comes with the game, in the language of the console.
//   In:  r3 kind: 1 Capture the Flag, 2 Slayer, 3 Oddball, 4 King of the Hill, 6 VIP, 7 Juggernaut, 8 Territories, 9 Assault, 10 Infection.
//        Not 5 (Forge)
//        r4 index: which set
//        r5 nameOut: gets the name
//        r6 descriptionOut: gets the description
//   Out: r3 = 1 if there is such a set
// (name unconfirmed)
H3_REPLACE_INT(82243FB8, built_in_rules_get_texts, {
    const uint32_t kind = ctx.r3.u32, index = ctx.r4.u32, nameOut = ctx.r5.u32, descriptionOut = ctx.r6.u32;
    // The original jumps by a table, which has no branch of its own for 5 and ends at 10. Leave such numbers to the original
    if (kind < kCaptureTheFlag || kind > kInfection || kind == kForge)
        return std::nullopt;
    GuestFrame frame(ctx, base, 2080);
    const uint32_t settings = Call(ctx, base, multiplayer_globals_get_game_engine_settings);
    const uint32_t text = frame.Address(0);
    uint32_t set = 0;
    if (settings == 0 || !FindBuiltInSet(settings, kind, index, set))
        return 0;
    // A set begins with its name and its description, as numbers of texts
    Store16(text, 0);
    Call(ctx, base, game_kind_get_text, Load32(set), text);
    Call(ctx, base, wide_string_copy_48, nameOut, text);
    Call(ctx, base, game_kind_get_text, Load32(set + 4), text);
    Call(ctx, base, wide_string_copy_256, descriptionOut, text);
    return 1;
})

// Fills in the rules for building a map from a set that comes with the game.
//   In:  r3 the set
//        r4 rules: gets the rules
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82244238, rules_forge_from_set, {
    const uint32_t set = ctx.r3.u32, rules = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kUsualSeconds = 5;
    constexpr int32_t kMostSeconds = 60;
    Call(ctx, base, rules_read_general_part, rules, set, uint32_t(kForge));
    // Who may edit the map (0 or 1); anything else counts as 0
    const uint32_t editMode = SignedShort(set + 60);
    Store8(rules + 433, editMode > 1 ? 0 : editMode);
    // How long players wait before they come back: a place in the list of times
    const int32_t seconds = Short(kRespawnTimes + SignedShort(set + 62) * 2);
    Store16(rules + 434, seconds < 0 || seconds > kMostSeconds ? kUsualSeconds : uint32_t(seconds));
    // The one flag of the set goes into the rules, then the traits that all players get
    Store8(rules + 432, (Load8(rules + 432) & ~1u) | (Load32(set + 56) & 1));
    return Call(ctx, base, player_traits_from_set, rules + 436, Call(ctx, base, game_engine_settings_find, Load32(set + 64)));
})
