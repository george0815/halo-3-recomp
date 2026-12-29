// Several lists of the game, sending pieces of saved films, how loud each speaker plays, and what a moving ball hits.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(82095E28, player_message_find);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D590, collision_test_between);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209E520, structure_bsp_get_breakable_surface_set_count);
H3_GAME_FUNCTION(8209F390, collision_search_wants_object);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(820E88E0, animation_graph_lookup_8);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(821214B0, animation_search_modes);
H3_GAME_FUNCTION(8219DD48, three_planes_get_point);
H3_GAME_FUNCTION(8219DEC0, two_planes_get_line);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821E1BF0, film_jump_to_tick);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E7F08, stored_file_rename_begin);
H3_GAME_FUNCTION(821E9F60, stored_file_copy_to_device_begin);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EE078, stream_open);
H3_GAME_FUNCTION(8220A238, rules_find_object);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8225BE68, line_hits_world);
H3_GAME_FUNCTION(82277B90, game_mode_thing_was_taken);
H3_GAME_FUNCTION(82279580, object_can_be_aimed_at);
H3_GAME_FUNCTION(822798D0, vehicle_has_friend_and_enemy);
H3_GAME_FUNCTION(82280418, film_states_free_oldest);
H3_GAME_FUNCTION(82280698, film_clip_end);
H3_GAME_FUNCTION(82281890, film_clip_end_task);
H3_GAME_FUNCTION(822818E8, film_make_free_name);
H3_GAME_FUNCTION(822819A8, film_make_description);
H3_GAME_FUNCTION(82281A78, film_clip_close_page);
H3_GAME_FUNCTION(82281BE8, text16_copy_16);
H3_GAME_FUNCTION(82281C60, text16_trim_16);
H3_GAME_FUNCTION(82281D38, text16_copy_128);
H3_GAME_FUNCTION(82284128, stored_file_rename);
H3_GAME_FUNCTION(82284EF0, stored_file_works_end);
H3_GAME_FUNCTION(82285770, content_catalogue_give_entries_back);
H3_GAME_FUNCTION(82286888, cache_entry_is_before);
H3_GAME_FUNCTION(82289A10, corner_factors_make);
H3_GAME_FUNCTION(82289B90, reals_scale_indexed);
H3_GAME_FUNCTION(8228B218, solid_things_collect_from_objects);
H3_GAME_FUNCTION(8228B3E8, solid_things_collect);
H3_GAME_FUNCTION(8228BA40, ball_move_and_slide);
H3_GAME_FUNCTION(82295D08, camera_track_evaluate);
H3_GAME_FUNCTION(822989A8, collision_shape_add_ball);
H3_GAME_FUNCTION(82299268, collision_add_edge);
H3_GAME_FUNCTION(82299478, collision_add_surface);
H3_GAME_FUNCTION(82299740, level_surface_is_solid);
H3_GAME_FUNCTION(82299850, level_edge_is_solid);
H3_GAME_FUNCTION(82299920, level_vertex_is_solid);
H3_GAME_FUNCTION(82299A18, solid_things_make_from_shape);
H3_GAME_FUNCTION(82299CD0, point_hits_ball);
H3_GAME_FUNCTION(82299E40, point_hits_rod);
H3_GAME_FUNCTION(8229A0D0, point_hits_flat_piece);
H3_GAME_FUNCTION(8229A3C0, solid_things_find_first_hit);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822FA6A0, solid_things_collect_from_model);
H3_GAME_FUNCTION(8239ED28, keyboard_task_set_text);
H3_GAME_FUNCTION(8239EDB8, keyboard_task_set_title);
H3_GAME_FUNCTION(8239EE48, keyboard_task_set_description);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824834A0, progress_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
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

    using h3::native::CallIndirect;
    namespace atomics = h3::native::cseries::atomics;

    constexpr uint32_t kPersonBits = 0x1003;    // characters, vehicles and giants

}

// Notes a thing that matters for the game mode (such as a flag or a bomb), of which there can be 8.
//   In:  r3 object; r4 (16 bits) whose it is: a team or player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82277930, game_mode_add_thing, {
    constexpr uint32_t kThings = 81232, kMost = 8, kIsThing = 0x40, kChange = 0x80000;
    const uint32_t object = ctx.r3.u32, whose = ctx.r4.u32, state = TlsSlot(ctx, tls::kGameEngineGlobals);
    if (EngineOfMatch(ctx) == 0)
        return object;
    const uint32_t data = Data(ctx, object), count = Load32(state + kThings);
    // There is no room for a ninth thing
    if (count >= kMost)
        return object;
    const uint32_t thing = state + kThings + 4 + count * 16;  // {object, (16 bits) whose, who has it, that one's player}
    Store32(state + kThings, count + 1);
    // The object notes that it is such a thing, and whose; the other consoles hear of the change
    Store16(data + 372, Load16(data + 372) | kIsThing);
    Store16(data + 390, whose);
    GuestFrame frame(ctx, base, 128 - 80);
    Call(ctx, base, object_changed, object, kChange);
    Store32(thing, object);
    Store16(thing + 4, whose);
    Store32(thing + 8, kNone);
    Store32(thing + 12, kNone);
    const uint32_t mode = Call(ctx, base, multiplayer_engine_get);
    const uint32_t result = CallMethod(ctx, base, mode, 148, object);
    // Somebody may have it already
    const uint32_t owner = Load32(data + 364);
    return owner == kNone ? result : Call(ctx, base, game_mode_thing_was_taken, object, owner);
})

// Notes who has a thing that matters for the game mode, and tells the mode.
//   In:  r3 the thing; r4 the character who has it now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82277B90, game_mode_thing_was_taken, {
    constexpr uint32_t kWasTaken = 0x80;
    const uint32_t object = ctx.r3.u32, owner = ctx.r4.u32;
    if (EngineOfMatch(ctx) == 0)
        return object;
    const uint32_t data = Data(ctx, object), ownerData = Data(ctx, owner);
    GuestFrame frame(ctx, base, 112 - 80);
    const uint32_t thing = Call(ctx, base, rules_find_object, object);
    Store32(thing + 8, owner);
    // Which player that is
    Store32(thing + 12, Load32(ownerData + 380));
    Store16(data + 372, Load16(data + 372) | kWasTaken);
    // Function +156 of the way of playing hears that a thing was taken
    const uint32_t mode = EngineOfMatch(ctx);
    return CallMethod(ctx, base, mode, 156, object);
})

// Whether a character, or a vehicle with everything that hangs on it, can be used by somebody.
//   In:  r3 object; r4 and r5 passed on; r6 who; r7 where to put a byte that the called function fills in
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82279760, object_or_its_parts_may_be_used, {
    constexpr uint32_t kGiant = 0x1000;
    const uint32_t object = ctx.r3.u32, asks = ctx.r5.u32, who = ctx.r6.u32, out = ctx.r7.u32;
    const uint32_t data = Data(ctx, object);
    GuestFrame frame(ctx, base, 144 - 80);
    Store8(out, 0);
    if ((Load32(TagData(Load32(data)) + 780) >> 2 & 1) != 0)
        return 1;  // its definition says always
    const auto IsUsable = [&](uint32_t which) { return True(Call(ctx, base, vehicle_has_friend_and_enemy, which, who, out)); };
    // A part of something larger, such as the gun of a vehicle: that one decides
    const uint32_t parent = Load32(data + 16);
    if (parent != kNone && (Load32(data + 4) >> 26 & 1) != 0)
    {
        const uint32_t type = ShiftBit(Load8(ObjectEntry(ctx, parent) + 3));
        if ((type & kPersonBits) != 0 && (type & kGiant) == 0)
            return Call(ctx, base, object_can_be_aimed_at, parent, 0u, asks, who, out);
    }
    if (IsUsable(object))
        return 1;
    for (uint32_t part = Load32(data + 12); part != kNone;)
    {
        const uint32_t partData = Data(ctx, part);
        if ((Load32(partData + 4) >> 26 & 1) != 0 && (ShiftBit(uint32_t(Byte(partData + 154))) & kPersonBits) != 0 && IsUsable(part))
            return 1;
        part = Load32(partData + 8);
    }
    return 0;
})

// Whether the way from one place to another is free.
//   In:  r3 from; r4 to; r6 and r7 two objects that don't count, or -1; r8 (byte) not 0 = ask the physics library, 0 = ask the game itself
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8227A5E0, way_between_places_is_free, {
    constexpr uint32_t kLayer = 11, kWhatCounts = 0x82F03B44;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, first = ctx.r6.u32, second = ctx.r7.u32;
    GuestFrame frame(ctx, base, 256 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    if (True(ctx.r8.u32))
    {
        const auto PhysicsOf = [&](uint32_t object) { return object == kNone ? kNone : Load32(Data(ctx, object) + 160); };
        const uint32_t firstPhysics = PhysicsOf(first), secondPhysics = PhysicsOf(second), way = frame.Address(0);  // {from, how far}
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + 12 + i, Single(Real(to + i) - Real(from + i)));
        Copy(way, from, 12);
        return True(Call(ctx, base, line_hits_world, way, kLayer, firstPhysics, secondPhysics)) ? 0 : 1;
    }
    // The whole vehicle that the second one sits in doesn't count
    const uint32_t hit = frame.Address(48);
    Store16(hit + 32, 0xFFFF);
    uint32_t whole = kNone;
    for (uint32_t above = second; above != kNone; above = Load32(Data(ctx, above) + 16))
        whole = above;
    return True(Call(ctx, base, collision_test_between, Whole{ Load64(kWhatCounts) }, from, to, first, whole, hit)) ? 0 : 1;
})

// Gives an empty place in a list of 16 notes; when it is full, the oldest one has to go.
//   In:  r3 list, 24 bytes each {.., +4 time, +8 number, .., +20 (byte) is important, +21 and +22 (bytes) 1, +23 (byte) is used}; r4 (byte)
//        whether the new one is important
//   Out: r3 = the note
// (name unconfirmed)
H3_REPLACE_INT(8227FFD0, note_list_get_free, {
    constexpr uint32_t kCount = 16, kBytes = 24, kMostUnimportant = 6;
    const uint32_t list = ctx.r3.u32, important = ctx.r4.u32;
    const auto Note = [&](uint32_t i) { return list + i * kBytes; };
    uint32_t unimportant = 0;
    // Only 6 of the 16 may be unimportant ones
    if (!True(important))
        for (uint32_t i = 0; i < kCount; ++i)
            if (Load8(Note(i) + 23) != 0 && Load8(Note(i) + 20) == 0)
                ++unimportant;
    // Look for a free place
    uint32_t free = kCount;
    if (unimportant != kMostUnimportant)
        for (free = 0; free < kCount && Load8(Note(free) + 23) != 0;)
            ++free;
    GuestFrame frame(ctx, base, 96 - 80);
    if (free == kCount)
        free = Call(ctx, base, film_states_free_oldest, list);
    const uint32_t note = Note(free);
    // Empty it. Its number says which place it has (the odd number is 127 * 65536)
    for (uint32_t i = 0; i < kBytes; i += 4)
        Store32(note + i, 0);
    Store32(note, kNone);
    Store32(note + 12, kNone);
    Store32(note + 8, free * 0x7F0000);
    Store8(note + 20, important);
    Store8(note + 21, 1);
    Store8(note + 22, 1);
    return note;
})

// Finds the last note of such a list that isn't later than a given time.
//   In:  r3 list; r4 time; r5 (byte) not 0 = only important ones
//   Out: r3 = which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(82280198, note_list_find_before, {
    constexpr uint32_t kCount = 16, kBytes = 24;
    const uint32_t list = ctx.r3.u32, time = ctx.r4.u32;
    const bool onlyImportant = True(ctx.r5.u32);
    uint32_t best = kNone, bestTime = 0;
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t note = list + i * kBytes, noteTime = Load32(note + 4);
        // Not one that isn't used, and none from later on
        if (Load8(note + 23) == 0 || int32_t(noteTime) > int32_t(time))
            continue;
        // Not one that is further away from the time than the best so far
        if (best != kNone && int32_t(time - noteTime) >= int32_t(time - bestTime))
            continue;
        if (onlyImportant && Load8(note + 20) == 0)
            continue;
        best = i;
        bestTime = noteTime;
    }
    return best;
})
namespace
{
    // The state of saving a piece of a film
    constexpr uint32_t kWait = kClipFile + 66616, kName = kClipFile + 66624, kText = kClipFile + 66656, kDialog = kClipFile + 66912;
    constexpr uint32_t kUser = kClipFile + 66916, kTask = kClipFile + 66920, kFile = kClipFile + 66924, kIsDone = kClipFile + 66928;
    constexpr uint32_t kWentWell = kClipFile + 66932, kShowsProgress = kClipFile + 66936, kStep = kClipFile + 66940;
    enum Step : uint32_t
    {
        kStarts = 3,
        kFailed = 4,
        kAsksName = 7,
        kWaitsForName = 8,
        kAsksText = 9,
        kWaitsForText = 10,
        kBegins = 11,
        kWaitsForBegin = 12,
        kSaves = 13,
        kWaitsForSaving = 14,
        kIsSaved = 15
    };

    // Whether a system window (here: the keyboard) is on the screen
    bool IsOpen(uint32_t dialog)
    {
        const int32_t state = Short(dialog + 6);
        return state == 1 || state == 2 || state == 3;
    }
    // Reads one of the menu's texts
    void ReadText(PPCContext& ctx, uint8_t* base, uint32_t which, uint32_t to)
    {
        Store16(to, 0);
        const uint32_t menu = Call(ctx, base, user_interface_shared_globals_get);
        if (menu != 0 && Load32(menu + 28) != kNone)
            Call(ctx, base, text_list_read, Load32(menu + 28), which, to);
    }
    // Opens the keyboard: first what is in there now, then the title, then what to do
    uint32_t OpenKeyboard(PPCContext& ctx, uint8_t* base, uint32_t now, uint32_t title, uint32_t help, uint32_t mostLetters, uint32_t line)
    {
        constexpr uint32_t kHow = 0x4000;
        Store32(Load32(kDialog) + 8, Load32(kUser));
        Call(ctx, base, keyboard_task_set_text, Load32(kDialog), now);
        Call(ctx, base, keyboard_task_set_title, Load32(kDialog), title);
        Call(ctx, base, keyboard_task_set_description, Load32(kDialog), help);
        Store32(Load32(kDialog) + 1680, mostLetters);
        Store32(Load32(kDialog) + 12, kHow);
        if (line == 465)
            Store16(kName, 0);
        Store16(kText, 0);
        return Call(ctx, base, shared_places_add, Load32(kDialog));
    }
}

// Goes on with saving a piece of a film: asks for a name and a text, then writes the file, one step for each call.
//   In:  nothing
//   Out: r3 = 1 as long as all is well, 0 when it has failed
// (name unconfirmed)
H3_REPLACE_INT(82280878, film_piece_update_saving, {
    constexpr uint32_t kEveryone = 255;
    constexpr uint32_t kUsers = kStoredFilesAreReady + 8, kUserBytes = 672, kIsPiece = 13, kTypedIn = 4, kGivenUp = 5;
    const auto Go = [](Step step, uint32_t result = 1) {
        Store32(kStep, step);
        return result;
    };
    GuestFrame frame(ctx, base, 4528 - 80);
    const uint32_t shortText = frame.Address(0), title = frame.Address(288), help = frame.Address(2336);
    // Somebody has closed the keyboard without typing. It can only be left when the game agrees
    const auto GiveUp = [&]() -> uint32_t {
        constexpr uint32_t kCameraFile = 0x82040B10;  // "cache1:\sf_camera.blob"
        if (!True(Call(ctx, base, stream_open, kClipFile, kCameraFile, 2u, 1u)))
            return 0;
        Call(ctx, base, film_clip_end_task);
        return Go(kFailed);
    };
    const auto ShowFault = [&]() -> uint32_t {
        Call(ctx, base, player_message_show, kPlayerMessages, alerts::kSaveFilmFailed, 0u, 0u, Load32(kUser), 0u, 1u);
        return 0;
    };

    switch (Load32(kStep))
    {
        case kStarts:
        {
            // Wait until everything is read in from the film
            if (Load32(kFilm + 64) == 0 && Load32(kFilm + 64248) != Load32(kFilm + 65612))
                return 1;
            return True(Call(ctx, base, film_clip_end)) ? 1 : 0;
        }
        case kAsksName:
        {
            if (IsOpen(Load32(kDialog)) || Load8(kGuideIsOpen) != 0)
                return 1;
            // A message about the last name (it was empty, or there is one like that already) must be closed first
            if (Call(ctx, base, player_message_find, kPlayerMessages, kEveryone, alerts::kBlankName, 0u) != 0
                || Call(ctx, base, player_message_find, kPlayerMessages, kEveryone, alerts::kSaveGameNameTaken, 0u) != 0)
                return 1;
            Store16(shortText, 0);
            ReadText(ctx, base, menu::kSavedFilmTitleKeyboardName, title);
            ReadText(ctx, base, menu::kSavedFilmTitleKeyboardDescription, help);
            Call(ctx, base, film_make_free_name, Load32(kUser), shortText);
            const uint32_t dialog = Load32(kDialog);
            // Function +28 of the dialog comes before each new use. A name has 16 letters at most
            CallMethod(ctx, base, dialog, 28);
            return True(OpenKeyboard(ctx, base, shortText, title, help, 16, 465)) ? Go(kWaitsForName) : 1;
        }
        case kWaitsForName:
        {
            const uint32_t dialog = Load32(kDialog);
            if (IsOpen(dialog))
                return 1;
            if (Short(dialog + 6) == int32_t(kGivenUp))
                return GiveUp();
            if (Short(dialog + 6) == int32_t(kTypedIn))
            {
                Call(ctx, base, text16_copy_16, kName, dialog + 16);
                Call(ctx, base, text16_trim_16, kName);
                // Is the name good? Then the list of the user's files takes it
                const uint32_t user = Load32(kUser), files = kUsers + user * kUserBytes;
                if (True(Call(ctx, base, allocation_is_live, files))
                    && True(Call(ctx, base, stored_file_rename, files, user, kName, kIsPiece))) return Go(kAsksText);
            }
            return Go(kAsksName);  // that name can't be used
        }
        case kAsksText:
        {
            if (IsOpen(Load32(kDialog)) || Load8(kGuideIsOpen) != 0)
                return 1;
            // The text that stands there at the beginning describes the film. It has 128 letters at most
            const uint32_t usual = frame.Address(32);
            Store16(usual, 0);
            ReadText(ctx, base, menu::kSavedFilmDescriptionKeyboardName, help);
            ReadText(ctx, base, menu::kSavedFilmDescriptionKeyboardDescription, title);
            Call(ctx, base, film_make_description, Load32(kUser), usual);
            return True(OpenKeyboard(ctx, base, usual, help, title, 128, 567)) ? Go(kWaitsForText) : 1;
        }
        case kWaitsForText:
        {
            const uint32_t dialog = Load32(kDialog);
            if (IsOpen(dialog))
                return 1;
            if (Short(dialog + 6) == int32_t(kGivenUp))
                return GiveUp();
            if (Short(dialog + 6) != int32_t(kTypedIn))
                return Go(kAsksText);
            Call(ctx, base, text16_copy_128, kText, dialog + 16);
            Call(ctx, base, film_clip_end_task);
            return Go(kBegins);
        }
        case kBegins:
        {
            constexpr uint32_t kScreenBytes = 76, kScreenFunctions = 0x8204E4CC, kPieceFile = 0x82040AF8;  // "cache1:\sf_snippet.film"
            Call(ctx, base, film_clip_close_page);
            // The screen that says "saving"
            const uint32_t memory = Call(ctx, base, menu_memory_allocate, kScreenBytes);
            if (memory != 0)
            {
                const uint32_t screen = Call(ctx, base, progress_request_construct, memory, menu::kInProgressMini, kEveryone, 4u,
                    menu::kFilmSnippetSavingTitle, menu::kFilmSnippetSavingMessage);
                Store8(screen + 72, 0);
                Store32(screen, kScreenFunctions);
                Call(ctx, base, menu_message_post, screen);
                Store8(kShowsProgress, 1);
            }
            const uint32_t user = Load32(kUser);
            // Nothing is finished yet. The other thread sets these two numbers when it is
            atomics::Barrier();
            atomics::Exchange(base, kWentWell, 0);
            atomics::Barrier();
            atomics::Exchange(base, kIsDone, 0);
            uint32_t task = kNone;
            if (Load16(kName) != 0)
                task = Call(ctx, base, stored_file_copy_to_device_begin, user, kIsPiece, kName, kPieceFile, kWentWell, kIsDone, kFile);
            Store32(kTask, task);
            return task == kNone || Load32(kFile) == kNone ? 0 : Go(kWaitsForBegin);
        }
        case kWaitsForBegin:
        {
            // Is the other thread finished, and has it worked?
            const uint32_t isDone = Load32(kIsDone);
            atomics::Barrier();
            if (isDone != 1)
                return 1;
            const uint32_t wentWell = Load32(kWentWell);
            atomics::Barrier();
            if (wentWell != 1)
                return ShowFault();
            Store32(kStep, kSaves);
            Store32(kTask, kNone);
            return 1;
        }
        case kSaves:
        {
            const uint32_t task = Call(ctx, base, stored_file_rename_begin, Load32(kUser), Load32(kFile), kName, kText, kWentWell, kIsDone);
            Store32(kTask, task);
            return task == kNone ? 0 : Go(kWaitsForSaving);
        }
        case kWaitsForSaving:
        {
            const uint32_t isDone = Load32(kIsDone);
            atomics::Barrier();
            if (isDone != 1)
                return 1;
            const uint32_t wentWell = Load32(kWentWell);
            atomics::Barrier();
            if (wentWell != 1)
                return ShowFault();
            // Back to the place in the film where the piece was taken
            if (!True(Call(ctx, base, film_jump_to_tick, Load32(kWait), 1u)))
                return 0;
            Call(ctx, base, film_clip_close_page);
            return Go(kIsSaved);
        }
    }
    return 1;
})

// Ends a user's list of saved files: stops what still runs, gives the memory back, and empties the record.
//   In:  r3 record {which user, +4 and +8 lists, +16 its data, .., +592 and +616 tasks of the system, +656 a task's number, +664 bits}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822838B8, saved_file_list_close, {
    constexpr uint32_t kLock = 21, kIsClosing = 0x10, kFirst = 4, kSecond = 8, kDataBytes = 576, kStopped = 2;
    constexpr uint32_t kUsers = kStoredFilesAreReady + 2696, kUserBytes = 40, kMostUser = 3, kNotUsed = 0xCACACACA;
    const uint32_t record = ctx.r3.u32, bits = Load32(record + 664);
    if ((bits & kIsClosing) != 0)
        return record;
    GuestFrame frame(ctx, base, 128 - 80);
    Store32(record + 664, bits | kIsClosing);
    Call(ctx, base, stored_file_works_end, record, 0u, 1u);
    // Function +28 stops each of the two tasks
    for (uint32_t task : { record + 592, record + 616 })
        CallMethod(ctx, base, task, 28);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    Store32(record + 656, kNone);
    atomics::Barrier();
    atomics::Exchange(base, record + 660, 0);

    // The first list: nobody may go through it any more, then its memory is given back
    if (const uint32_t list = Load32(record + 4); list != 0)
    {
        if ((Load16(list + 42) & kStopped) == 0)
        {
            const uint32_t listBits = Load16(list + 42);
            Store32(list + 68, 0);
            Store32(list + 76, 0);
            Store8(list + 41, 0);
            Store16(list + 42, listBits | kStopped);
        }
        Call(ctx, base, data_dispose, Load32(record + 4));
        Store32(record + 4, 0);
    }
    if (Load32(record + 8) != 0)
        Call(ctx, base, content_catalogue_give_entries_back, record);
    // The user's place counts as not used
    if (const uint32_t user = Load32(record); user <= kMostUser)
    {
        const uint32_t place = kUsers + user * kUserBytes, placeBits = Load32(place);
        Store32(place + 4, kNotUsed);
        Store32(place, placeBits & ~1u);
    }
    Store32(record + 8, 0);
    Call(ctx, base, memory_fill, record + 16, 0u, kDataBytes);
    Store32(record + 664, bits & (kFirst | kSecond));  // these two outlive it
    atomics::Add(base, kLocks + 764, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLocks + 768);
})

// Looks for the best gap in a cache's memory: entries next to each other that aren't needed now, together large enough.
//   In:  r3 cache {.., +32 and +40 who can say that an entry is needed, +56 how large all of it is, .., +68 the time now, +72 the first
//        entry, .., +112 the entries}; r4 how much room is needed; r5 how long an entry counts as needed after its last use; r6 where to
//        put the gap {the entry before it, last use, where, how large}; r7 where to put the entry that was used least recently; r8 (byte)
//        where to put whether all gaps could be looked at, or 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82286978, cache_find_gap, {
    constexpr uint32_t kMostGaps = 256, kEntryBytes = 24, kIsLocked = 2;
    const uint32_t cache = ctx.r3.u32, needed = ctx.r4.u32, stays = ctx.r5.u32, out = ctx.r6.u32, oldestOut = ctx.r7.u32, allSeen = ctx.r8.u32;
    GuestFrame frame(ctx, base, 4368 - 80);
    const uint32_t best = frame.Address(16);
    // Gaps that may still grow, in a ring: from `first` to `end`
    const auto Gap = [&](uint32_t i) { return frame.Address(32) + i * 16; };
    const auto Next = [](uint32_t i) { return (i + 1) % kMostGaps; };
    uint32_t first = 0, end = 0, entry = Load32(cache + 72), before = kNone, position = 0, oldest = kNone, oldestUse = 0;
    bool found = false, sawAll = true;
    while (position < Load32(cache + 56))
    {
        // A new gap can begin at each place
        if (Next(end) == first)
            sawAll = false;
        else
        {
            Store32(Gap(end), before);
            Store32(Gap(end) + 8, position);
            Store32(Gap(end) + 4, 0);
            Store32(Gap(end) + 12, 0);
            end = Next(end);
        }

        uint32_t size, lastUse = 0;
        bool isNeeded = false;
        const uint32_t data = entry == kNone ? 0 : Element(Load32(cache + 112), entry, kEntryBytes);
        const uint32_t start = entry == kNone ? Load32(cache + 56) : Load32(data + 8);
        if (entry != kNone && position == start)
        {
            // {.., +2 (16 bits) bits, +4 size, +8 where, +12 the next one, .., +20 last use}
            lastUse = Load32(data + 20);
            size = Load32(data + 4);
            if ((Load16(data + 2) & kIsLocked) != 0 || lastUse + stays >= Load32(cache + 68))
                isNeeded = true;
            else if (const uint32_t ask = Load32(cache + 40); ask != 0)
                isNeeded = True(CallIndirect(ctx, base, ask, Load32(cache + 32), entry));
            if (!isNeeded && (oldest == kNone || Load32(data + 20) < oldestUse))
            {
                oldestUse = Load32(data + 20);
                oldest = entry;
            }
            before = entry;
            position = Load32(data + 4) + Load32(data + 8);
            entry = Load32(data + 12);
        }
        else
        {
            // Nothing is here until the next entry
            size = start - position;
            position = start;
        }

        if (isNeeded)
        {
            first = end;  // no gap can go past this
            continue;
        }
        for (uint32_t i = first; i != end; i = Next(i))
        {
            const uint32_t gap = Gap(i);
            if (lastUse > Load32(gap + 4))
                Store32(gap + 4, lastUse);
            Store32(gap + 12, size + Load32(gap + 12));
            if (int32_t(Load32(gap + 12)) < int32_t(needed))
                continue;
            if (!found || True(Call(ctx, base, cache_entry_is_before, cache, needed, gap, best)))
            {
                found = true;
                Copy(best, gap, 16);
            }
            first = Next(first);  // large enough: it needn't grow any more
        }
    }
    if (found)
    {
        Store32(oldestOut, oldest);
        Copy(out, best, 16);
    }
    if (allSeen != 0)
        Store8(allSeen, sawAll);
    return found;
})

// Deletes an entry of a cache.
//   In:  r3 cache {.., +32 and +36 whom to tell, .., +72 the first and +76 the last entry, .., +112 the entries, .., +124 its lock}; r4
//        entry; r5 passed on to whom it tells
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82286E08, cache_delete_entry, {
    constexpr uint32_t kEntryBytes = 24;
    const uint32_t cache = ctx.r3.u32, entry = ctx.r4.u32, why = ctx.r5.u32, lock = Load32(cache + 124);
    GuestFrame frame(ctx, base, 128 - 80);
    if (lock != kNone)
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, lock);
    const uint32_t data = Element(Load32(cache + 112), entry, kEntryBytes);  // {.., +12 the next entry, +16 the one before}
    if (const uint32_t tell = Load32(cache + 36); tell != 0)
        CallIndirect(ctx, base, tell, Load32(cache + 32), entry, why);
    // Its neighbors become neighbors of each other
    const uint32_t before = Load32(data + 16);
    Store32(before != kNone ? Element(Load32(cache + 112), before, kEntryBytes) + 12 : cache + 72, Load32(data + 12));
    const uint32_t next = Load32(data + 12);
    Store32(next != kNone ? Element(Load32(cache + 112), next, kEntryBytes) + 16 : cache + 76, Load32(data + 16));
    Call(ctx, base, datum_delete, Load32(cache + 112), entry);
    return Call(ctx, base, lock_release, lock);
})

// Takes something out of a hash table.
//   In:  r3 table {.., +32 how many lists, .., +44 makes a number of a key, +48 compares two keys, .., +60 entries that are free, +64 the
//        lists}; r4 key
//   Out: r3 = 1 if it was in there
// (name unconfirmed)
H3_REPLACE_INT(82287140, hash_table_remove, {
    const uint32_t table = ctx.r3.u32, key = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t number = CallIndirect(ctx, base, Load32(table + 44), key), lists = Load32(table + 32);
    // Each entry: {key, .., +8 the next one}
    uint32_t from = table + 64 + (lists != 0 ? number % lists : number) * 4;
    for (uint32_t entry = Load32(from); entry != 0; from = entry + 8, entry = Load32(from))
    {
        if (!True(CallIndirect(ctx, base, Load32(table + 48), key, Load32(entry))))
            continue;
        // Take it out of its list, and put it in front of the free ones
        Store32(from, Load32(entry + 8));
        Store32(entry + 8, Load32(table + 60));
        Store32(table + 60, entry);
        return 1;
    }
    return 0;
})
// Works out how loud a sound is on each of the six speakers, and how much of it goes to the echo.
//   In:  r4 which kind of sound; r5 how many speakers there are, or how they stand; r6 where to put it {.., +148 for the echo, +152 how
//        muffled, +156 and +160 0}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82289D20, sound_kind_get_volumes, {
    constexpr uint32_t kLeft = 0, kRight = 1, kMiddle = 2, kLow = 3, kBackLeft = 4, kBackRight = 5;
    constexpr uint32_t kHasFew = kSoundKinds + 17344;  // whether there are few speakers
    constexpr uint32_t kFromDecibels = 0x820009BC, kDiagonal = 0x8202974C, kPerCent = 0x82058888;  // ln(10) / 20; half of the square root of 2
    constexpr uint32_t kPlain = 0, kFront = 1, kFrontAndSides = 2, kAll = 3, kMostSpeakers = 2;
    const uint32_t kind = kSoundKinds + ctx.r4.u32 * 88, how = ctx.r5.u32, out = ctx.r6.u32;  // {(16 bits) bits, .., +8 where it plays, ..}
    GuestFrame frame(ctx, base, 464 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t volumes = frame.Address(16), turn = volumes + 24, places = frame.Address(64);  // six speakers; four more numbers
    const double none = Real(kZero), full = Real(kOne);
    const auto Bit = [&](uint32_t bit) { return (Load16(kind) >> bit & 1) != 0; };
    // The settings are in decibels
    const auto Volume = [&](uint32_t setting) {
        ctx.f1.f64 = Single(Real(setting) * Real(kFromDecibels));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    const auto Scale = [&](double by, std::initializer_list<uint32_t> speakers) {
        uint32_t at = places;
        for (uint32_t speaker : speakers)
        {
            Store32(at, speaker);
            at += 4;
        }
        ctx.f1.f64 = by;
        Call(ctx, base, reals_scale_indexed, volumes, Whole{ uint64_t(speakers.size()) << 32 | places });
    };
    const auto SetTurn = [&](double a, double b, double c, double d) {
        StoreFloat(turn, a);
        StoreFloat(turn + 4, b);
        StoreFloat(turn + 8, c);
        StoreFloat(turn + 12, d);
    };
    for (uint32_t i = 0; i < 6; ++i)
        StoreFloat(volumes + i * 4, full);
    SetTurn(full, none, none, full);

    // Where such sounds play
    const uint32_t where = Load32(kind + 8);
    if (where == kFront)
    {
        Scale(none, { kMiddle, kLow });
        Scale(none, { kBackLeft, kBackRight });
    }
    else if (where == kFrontAndSides)
    {
        Scale(none, { kMiddle, kLow });
        if (Load8(kHasFew) != 0)
            Scale(none, { kLeft, kRight });
        else
        {
            Scale(Volume(kSoundKinds + 17280), { kLeft, kRight });
            Scale(none, { kBackLeft, kBackRight });
        }
    }
    else if (where == kAll)
    {
        if (Load8(kHasFew) != 0)
        {
            Scale(none, { kLeft, kRight });
            Scale(none, { kBackLeft, kBackRight });
        }
        else
        {
            Scale(none, { kMiddle, kLow });
            Scale(none, { kBackLeft, kBackRight });
            SetTurn(Real(kDiagonal), Real(kDiagonal), none, none);
        }
    }

    if (Bit(9))
    {
        // Only from the front, left and right
        SetTurn(full, none, none, full);
        if (int32_t(how) <= int32_t(kMostSpeakers))
        {
            Scale(none, { kBackLeft, kBackRight });
            Scale(none, { kMiddle, kLow });
        }
    }
    else if (Load32(kind + 8) == kPlain && !Bit(0) && int32_t(how) <= int32_t(kMostSpeakers))
    {
        // All of it, front and back, middle and low sounds: one setting for each
        Scale(Volume(kSoundKinds + (how == kMostSpeakers ? 17300 : 17272)), { kLeft, kRight, kMiddle, kLow, kBackLeft, kBackRight });
        const uint32_t sides = kSoundKinds + (Bit(4) ? 17264 : 17256);
        Scale(Volume(sides), { kLeft, kRight });
        Scale(Volume(sides + 4), { kBackLeft, kBackRight });
        if (Bit(1))
        {
            const uint32_t voices = kSoundKinds + (Load8(kHasFew) != 0 ? 17284 : 17292);
            Scale(Volume(voices + 4), { kMiddle, kLow });
            Scale(none, { kLow });
            Scale(Volume(voices), { kLeft, kRight });
        }
        else if (Load32(kind + 8) != kAll)
            Scale(none, { kMiddle, kLow });

        // The kind's own volumes for left and right
        const bool turns = Bit(10);
        const double left = Volume(kind + 64), right = Volume(kind + 60);
        if (turns)
        {
            // What is missing on one side comes from the other one
            const auto Rest = [&](double volume) {
                return Single(std::sqrt(ClampToUnit(Single(full - Single(volume * volume)))));
            };
            SetTurn(right, Rest(right), Rest(left), left);
        }
        else
        {
            Scale(right, { kRight, kBackRight });
            Scale(left, { kLeft, kBackLeft });
        }
    }

    StoreFloat(out + 152, Single(Real(kind + 16) * Real(kPerCent)));
    const double echo = Volume(kind + 56);
    StoreFloat(out + 156, none);
    StoreFloat(out + 160, none);
    StoreFloat(out + 148, echo);
    return Call(ctx, base, corner_factors_make, volumes, how, out);
})

// Collects what is solid near a place in a shape that is built into the level at several places (an "instance").
//   In:  r3 {which part of the level, +4 its data, +8 its shapes, .., +16 the state of what can break}; r4 which instance; r5 bits; r6 the
//        place; f1 how far around; f2 and f3 sizes, up and around; r10 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8228B060, solid_things_collect_from_instance, {
    constexpr uint32_t kSkipsWhole = 0x40, kAllKinds = 6;
    const uint32_t part = ctx.r3.u32, which = ctx.r4.u32, bits = ctx.r5.u32, place = ctx.r6.u32, out = ctx.r10.u32;
    const double around = ctx.f1.f64, up = ctx.f2.f64, beside = ctx.f3.f64;
    const uint32_t instance = Load32(Load32(part + 4) + 436) + which * 120;  // {a matrix, .., +52 (16 bits) shape, .., +64 middle, +76 size}
    const uint32_t shape = Load32(Load32(part + 8) + 16) + uint32_t(Short(instance + 52)) * 184;
    if (int32_t(Load32(shape + 80)) <= 0)
        return part;  // nothing in it is solid
    if ((bits & kSkipsWhole) != 0)
        if (const uint32_t state = Load32(part + 16); state != 0)
            if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(state + 84)) || Load16(Load32(state + 88) + which * 4) == 0xFFFF)
                return part;
    GuestFrame frame(ctx, base, 7440 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Is it near at all?
    const double x = Single(Real(instance + 64) - Real(place)), y = Single(Real(instance + 68) - Real(place + 4));
    const double z = Single(Real(instance + 72) - Real(place + 8)), reach = Single(Real(instance + 76) + around);
    if (Single(y * y + Single(x * x + Single(z * z))) > Single(reach * reach))
        return part;

    const uint32_t back = frame.Address(32), seen = frame.Address(16), found = frame.Address(96), tree = shape + 20;
    Call(ctx, base, matrix4x3_inverse, instance, back);
    Call(ctx, base, matrix4x3_transform_point, back, place, seen);
    const uint32_t level = Load32(part), broken = Call(ctx, base, breakable_surface_set_get, level, which);
    const uint32_t count = Call(ctx, base, structure_bsp_get_breakable_surface_set_count, level, which);
    ctx.f1.f64 = Single(Real(back) * around);
    const uint32_t result = Call(ctx, base, collision_tree_test, tree, kAllKinds, count, broken, seen, 0u, found);
    if (!True(result))
        return result;
    Store32(frame.Address(4), Load32(part));
    Store32(frame.Address(12), out);
    ctx.f1.f64 = up;
    ctx.f2.f64 = beside;
    return Call(ctx, base, solid_things_make_from_shape, tree, found, instance, 0u, 0u, kNone, kNone, which);
})

// Collects what is solid near a place in an object, the objects next to it in the list, and all that hangs on them.
//   In:  r3 object; r4 64 bits: what counts, and which types of objects; r5 the place; f1 how far around; f2 and f3 sizes, up and around;
//        r9 and r10 things that don't count, or -1; on the stack: where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8228B218, solid_things_collect_from_objects, {
    constexpr uint32_t kSolidTypes = 0x15D3, kMostType = 12, kNotParts = 0x20;
    const uint64_t what = ctx.r4.u64;
    const uint32_t place = ctx.r5.u32, firstNot = ctx.r9.u32, secondNot = ctx.r10.u32, out = Load32(ctx.r1.u32 + 84);
    const double around = ctx.f1.f64, up = ctx.f2.f64, beside = ctx.f3.f64;
    uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const auto SetSizes = [&]() {
        ctx.f1.f64 = around;
        ctx.f2.f64 = up;
        ctx.f3.f64 = beside;
    };
    // Is the object near enough? Looks at its ball around everything, with all parts {.., +48 middle, +60 size}
    const auto IsNear = [&](uint32_t data) {
        const double x = Single(Real(data + 48) - Real(place)), y = Single(Real(data + 52) - Real(place + 4));
        const double z = Single(Real(data + 56) - Real(place + 8)), reach = Single(Real(data + 60) + around);
        return !(Single(z * z + Single(x * x + Single(y * y))) > Single(reach * reach));
    };
    // Collects from the object itself, if it is one of the kinds of things that can be solid
    const auto CollectOwn = [&](uint32_t data) {
        const uint32_t type = uint32_t(Byte(data + 154)), info = frame.Address(16);
        if (type > kMostType || (kSolidTypes >> type & 1) == 0 || !True(Call(ctx, base, object_get_collision_model_info, info, object)))
            return;
        SetSizes();
        Call(ctx, base, solid_things_collect_from_model, info, place, 0u, 0u, 0u, out);
    };
    do
    {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
        if (True(Call(ctx, base, collision_search_wants_object, object, entry, data, Whole{ what }, firstNot, secondNot, kNone)) && IsNear(data))
        {
            CollectOwn(data);
            // Then all that hangs on this object, in the same way
            if (const uint32_t part = Load32(data + 12); part != kNone && (uint32_t(what >> 32) & kNotParts) == 0)
            {
                Store32(frame.Address(4), out);
                SetSizes();
                Call(ctx, base, solid_things_collect_from_objects, part, Whole{ what }, place, 0u, 0u, 0u, firstNot, secondNot);
            }
        }
        // On to the next one in the list
        object = Load32(data + 8);
    } while (object != kNone);
    return ctx.r3.u32;
})

// Moves a ball along a way and lets it slide along what it hits. After each hit the rest of the way is laid flat onto the plane that was
// hit; if that would lead into the plane before, along the line where the two meet; if that leads into a third one, it ends at their corner.
//   In:  r3 from; r4 the way; r5 the solid things around (see solid_things_find_first_hit); r6 where to put the place it reaches; r7 where
//        to put the rest of the way (what stays of it along the planes that it touches at the end); r8 (16 bits) how many hits at most;
//        r9 where to put the hits, 48 bytes each {+0 which thing, 3 numbers, +12 two bytes, +14 (16 bits), +16 how far along the way,
//        +20 the place, +32 plane: direction and distance}
//   Out: r3 = how many hits (16 bits). If it ends between two or three planes, one more is added for them together, with a plane that
//        points up as far as possible
// (name unconfirmed)
H3_REPLACE_INT(8228BA40, ball_move_and_slide, {
    const uint32_t from = ctx.r3.u32, way = ctx.r4.u32, solid = ctx.r5.u32, out = ctx.r6.u32, rest = ctx.r7.u32, hits = ctx.r9.u32;
    const int32_t most = int16_t(ctx.r8.u32);
    GuestFrame frame(ctx, base, 384);
    // The planes that it touches now, as numbers of hits (16 bits each), and room for the next list
    const uint32_t touched = frame.Address(4), nextTouched = frame.Address(12);
    // Where the ball is, and where it goes next. The line where two planes meet {direction, a point of it}, the corner of three
    const uint32_t place = frame.Address(24), step = frame.Address(40);
    const uint32_t lineDirection = frame.Address(56), linePoint = frame.Address(72), corner = frame.Address(88);
    const double zero = Real(kZero), one = Real(kOne);
    const double almostNothing = Real(0x8202490C);  // 0.0001
    const double leadsInto = Real(0x8273A1C4);      // -0.0001
    auto plane = [&](uint32_t which) { return hits + uint32_t(int32_t(int16_t(Load16(touched + which * 2)))) * 48 + 32; };
    auto stepLeadsInto = [&](uint32_t at)
    {
        const double y = Single(Real(at + 4) * Real(step + 4));
        return Single(Real(at) * Real(step) + Single(Real(at + 8) * Real(step + 8) + y)) < leadsInto;
    };

    Copy(place, from, 12);
    Copy(step, way, 12);
    // What is left of the way, not yet bent by the planes
    double leftX = Real(way), leftY = Real(way + 4), leftZ = Real(way + 8);
    double normalX = 0, normalY = 0, normalZ = 0;  // the direction of the plane it hit last
    uint32_t planes = 0;
    int32_t count = 0;
    do
    {
        // Is there still a way to go?
        if (std::fabs(Real(step)) < almostNothing && std::fabs(Real(step + 4)) < almostNothing && std::fabs(Real(step + 8)) < almostNothing)
            break;
        const uint32_t hit = hits + uint32_t(count) * 48;
        if (!True(Call(ctx, base, solid_things_find_first_hit, solid, place, step, hit)))
        {
            // Nothing in the way: it gets to the end
            Copy(place, hit + 20, 12);
            break;
        }
        count = int16_t(count + 1);
        const double share = Single(one - Real(hit + 16));
        leftX = Single(leftX * share);
        leftY = Single(leftY * share);
        leftZ = Single(leftZ * share);

        // One plane: put the ball onto it, and lay the rest of the way flat onto it
        const uint32_t newest = hits + uint32_t(count - 1) * 48 + 32;
        const double hitX = Real(hit + 20), hitY = Real(hit + 24), hitZ = Real(hit + 28);
        const uint32_t before = planes;
        Store16(nextTouched, uint16_t(count - 1));
        planes = 1;
        normalX = Real(newest);
        normalY = Real(newest + 4);
        normalZ = Real(newest + 8);
        const double above = Single(hitX * normalX + Single(hitY * normalY + Single(hitZ * normalZ)));
        const double away = -Single(above - Real(newest + 12));
        const double inward = -Single(normalX * leftX + Single(normalZ * leftZ + Single(normalY * leftY)));
        StoreFloat(step, Single(normalX * inward + leftX));
        StoreFloat(step + 4, Single(normalY * inward + leftY));
        StoreFloat(step + 8, Single(normalZ * inward + leftZ));
        StoreFloat(place, Single(away * normalX + hitX));
        StoreFloat(place + 4, Single(normalY * away + hitY));
        StoreFloat(place + 8, Single(normalZ * away + hitZ));

        // Does that lead into one of the planes from before? Then only the line where the two meet is left
        for (uint32_t i = 0; i < std::min(before, 2u) && planes == 1; ++i)
        {
            const uint32_t other = plane(i);
            if (!stepLeadsInto(other) || !True(Call(ctx, base, two_planes_get_line, newest, other, linePoint, lineDirection)))
                continue;
            planes = 2;
            Store16(nextTouched + 2, Load16(touched + i * 2));
            const double x = Real(lineDirection), y = Real(lineDirection + 4), z = Real(lineDirection + 8);
            const double pointX = Real(linePoint), pointY = Real(linePoint + 4), pointZ = Real(linePoint + 8);
            const double square = Single(z * z + Single(y * y + Single(x * x)));
            // (The three products are added in a different order for the second plane. That can change the last digit)
            const double offX = Single(hitX - pointX), offY = Single(hitY - pointY), offZ = Single(hitZ - pointZ);
            const double off = i == 0 ? Single(offX * x + Single(offY * y + Single(offZ * z)))
                                      : Single(offY * y + Single(offZ * z + Single(offX * x)));
            const double along = Single(Single(x * leftX + Single(y * leftY + Single(leftZ * z))) / square);
            const double at = Single(off / square);
            StoreFloat(step, Single(x * along));
            StoreFloat(step + 4, Single(y * along));
            StoreFloat(step + 8, Single(along * z));
            StoreFloat(place, Single(at * x + pointX));
            StoreFloat(place + 4, Single(y * at + pointY));
            StoreFloat(place + 8, Single(at * z + pointZ));

            // And does the line lead into the other one? Then it is stuck in the corner
            if (i == 0 && before > 1 && stepLeadsInto(plane(1)) &&
                True(Call(ctx, base, three_planes_get_point, newest, other, plane(1), corner)))
            {
                planes = 3;
                Store16(nextTouched + 4, Load16(touched + 2));
                Copy(place, corner, 12);
                for (uint32_t k = 0; k < 12; k += 4)
                    StoreFloat(step + k, zero);
            }
        }
        std::memmove(base + touched, base + nextTouched, planes * 2);
    } while (count < most);

    // Where it is now, and what stays of the way along the planes that it touches
    Copy(out, place, 12);
    const double wayX = Real(way), wayY = Real(way + 4), wayZ = Real(way + 8);
    const double lineX = planes == 2 ? Real(lineDirection) : 0, lineY = planes == 2 ? Real(lineDirection + 4) : 0,
                 lineZ = planes == 2 ? Real(lineDirection + 8) : 0;
    if (planes == 0)
        Copy(rest, way, 12);
    else if (planes == 1)
    {
        const double inward = -Single(wayZ * normalZ + Single(wayX * normalX + Single(wayY * normalY)));
        StoreFloat(rest, Single(inward * normalX + wayX));
        StoreFloat(rest + 4, Single(normalY * inward + Real(way + 4)));
        StoreFloat(rest + 8, Single(normalZ * inward + Real(way + 8)));
    }
    else if (planes == 2)
    {
        const double along = Single(Single(wayX * lineX + Single(wayY * lineY + Single(wayZ * lineZ))) /
            Single(lineZ * lineZ + Single(lineY * lineY + Single(lineX * lineX))));
        StoreFloat(rest, Single(along * lineX));
        StoreFloat(rest + 4, Single(lineY * along));
        StoreFloat(rest + 8, Single(along * lineZ));
    }
    else
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(rest + k, zero);
    if (planes < 2 || count >= most)
        return uint32_t(count);

    // One more hit for the planes together: the same place as the last one, but it belongs to nothing
    const uint32_t extra = hits + uint32_t(count) * 48;
    Copy(extra + 16, plane(planes - 1) - 16, 16);
    for (uint32_t k = 0; k < 12; k += 4)
        Store32(extra + k, kNone);
    Store8(extra + 12, 0);
    Store8(extra + 13, 0);
    Store16(extra + 14, 0xFFFF);
    // Which of them looks down the most?
    double lowest = zero;
    int32_t chosen = -1;
    for (uint32_t i = 0; i < planes; ++i)
        if (const double up = Real(plane(i) + 8); lowest > up)
        {
            lowest = up;
            chosen = int32_t(i);
        }
    const uint32_t direction = extra + 32;
    uint32_t point = corner;
    if (planes == 2)
    {
        point = linePoint;
        double x, y, z;
        if (chosen == -1)
        {
            // None: straight up, less what goes along the line
            const double share = Single(Single(Real(0x82032938) / Single(lineZ * lineZ + Single(lineY * lineY + Single(lineX * lineX)))) * lineZ);
            y = Single(lineY * share);
            x = Single(share * lineX);
            z = Single(share * lineZ + one);
        }
        else
        {
            // Across the line, inside that plane (the line's direction depends on the order of the two planes)
            const uint32_t at = plane(uint32_t(chosen));
            const double planeX = Real(at), planeY = Real(at + 4), planeZ = Real(at + 8);
            if (chosen == 0)
            {
                y = Single(planeX * lineZ - Single(planeZ * lineX));
                x = Single(planeZ * lineY - Single(planeY * lineZ));
                z = Single(planeY * lineX - Single(planeX * lineY));
            }
            else
            {
                y = Single(planeZ * lineX - Single(planeX * lineZ));
                x = Single(planeY * lineZ - Single(planeZ * lineY));
                z = Single(planeX * lineY - Single(planeY * lineX));
            }
        }
        StoreFloat(direction + 4, y);
        StoreFloat(direction, x);
        StoreFloat(direction + 8, z);
    }
    else if (chosen == -1)
        Copy(direction, 0x8203AAE4, 12);  // (0, 0, 1)
    else
    {
        // A corner: straight up, less what goes against that plane
        const uint32_t at = plane(uint32_t(chosen));
        const double down = -Real(at + 8);
        StoreFloat(direction, Single(Real(at) * down));
        StoreFloat(direction + 4, Single(Real(at + 4) * down));
        StoreFloat(direction + 8, Single(Real(at + 8) * down + one));
    }
    // Make its length 1. If it had none, the extra hit doesn't count
    if (planes == 2 || chosen != -1)
    {
        Call(ctx, base, vector3d_normalize, direction);
        if (ctx.f1.f64 == zero)
            return uint32_t(count);
    }
    // The distance of the plane
    StoreFloat(extra + 44, planes == 2
        ? Single(Real(direction) * Real(point) + Single(Real(direction + 8) * Real(point + 8) + Single(Real(direction + 4) * Real(point + 4))))
        : Single(Real(point) * Real(direction) + Single(Real(direction + 4) * Real(point + 4) + Single(Real(direction + 8) * Real(point + 8)))));
    return uint32_t(int32_t(int16_t(count + 1)));
})

// Moves a ball along a way until it hits something.
//   In:  r3 64 bits: what counts; r4 from; r5 the way; f2 how large the ball is; r10 where to put the place it reaches; on the stack:
//        where to put the way that it goes on with, how many hits at most (16 bits), and where to put them, 48 bytes each
//   Out: r3 = how many hits, or 0 when nothing solid is near
// (name unconfirmed)
H3_REPLACE_INT(8228C3C0, ball_move_until_hit, {
    const uint64_t what = ctx.r3.u64;
    const uint32_t from = ctx.r4.u32, way = ctx.r5.u32, out = ctx.r10.u32;
    const uint32_t rest = Load32(ctx.r1.u32 + 84), mostHits = Load16(ctx.r1.u32 + 94), hits = Load32(ctx.r1.u32 + 100);
    const double size = ctx.f2.f64;
    GuestFrame frame(ctx, base, 50320 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t middle = frame.Address(0), solid = frame.Address(16);
    // Everything around the middle of the way
    const double x = Real(way), y = Real(way + 4), z = Real(way + 8), half = Real(kHalf);
    StoreFloat(middle, Single(x * half + Real(from)));
    StoreFloat(middle + 4, Single(y * half + Real(from + 4)));
    StoreFloat(middle + 8, Single(z * half + Real(from + 8)));
    const double length = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    ctx.f1.f64 = Single(length * half + size);
    ctx.f2.f64 = Real(kZero);
    ctx.f3.f64 = size;
    if (True(Call(ctx, base, solid_things_collect, Whole{ what }, middle, 0u, 0u, 0u, kNone, kNone, solid)))
        return Call(ctx, base, ball_move_and_slide, from, way, solid, out, rest, mostHits, hits);
    // Nothing is near: it gets to the end of the way, and goes on in the same direction
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + i, Single(Real(from + i) + Real(way + i)));
    Copy(rest, way, 12);
    return 0;
})
// Finds an animation of an object by its names. How it looks for it depends on what kind of animation it is.
//   In:  r3 where to put the handle (two times 16 bits); r4 {.., +124 the table of animations, .., +132 mode, +136 class of weapon, +140
//        weapon}; r5 (16 bits) below 0 = none; r6 the animation's name; r7 which kind, 1 to 6; r8 and r9 class and weapon, or the name
//        "current" (226) for those that the object has now
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8228E350, object_find_animation, {
    constexpr uint32_t kCurrent = 226;
    const uint32_t out = ctx.r3.u32, state = ctx.r4.u32, name = ctx.r6.u32, kind = ctx.r7.u32;
    const int32_t isAny = int16_t(ctx.r5.u32);
    uint32_t weaponClass = ctx.r8.u32, weapon = ctx.r9.u32;
    Store16(out, 0xFFFF);
    Store16(out + 2, 0xFFFF);
    // Nothing found so far: both numbers -1
    if (isAny < 0)
        return out;
    const uint32_t table = TagData(Load32(state + 124));
    // "current" stands for what the object has now
    if (weaponClass == kCurrent)
        weaponClass = Load32(state + 136);
    if (weapon == kCurrent)
        weapon = Load32(state + 140);
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t exact = frame.Address(16), any = frame.Address(20);
    // A thing that the object lies on, or a vehicle's part: they have tables of their own
    const auto FindIn = [&](uint32_t list, uint32_t bytes) {
        const uint32_t entry = Call(ctx, base, animation_table_find, list, name, bytes);
        if (entry != 0)
            Copy(out, entry + 4, 4);
    };
    // 1: only this very name; 2: if there is none, one that is meant for more modes or weapons, too; 5 and 6: the other tables
    switch (kind)
    {
        case 1:
            Store32(frame.Address(4), 0);
            Copy(out, Call(ctx, base, animation_graph_lookup_8, exact, table, Load32(state + 132), weaponClass, weapon, name, 0u, 0u), 4);
            break;
        case 2:
            Store32(frame.Address(4), 0);
            Copy(out, Call(ctx, base, animation_search_modes, any, table, Load32(state + 132), weaponClass, weapon, name), 4);
            break;
        case 5:
            FindIn(table + 104, 40);
            break;
        case 6:
            FindIn(table + 116, 20);
            break;
    }
    return out;
})

// Finds where on its track a camera looks up or down by a given angle, by halving again and again.
//   In:  r3 the camera's definition; f1 the angle; r5 which track
//   Out: f1 = where on the track, 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(82295FA8, camera_track_find_angle, {
    const uint32_t definition = ctx.r3.u32, track = ctx.r5.u32;
    const double angle = ctx.f1.f64;
    GuestFrame frame(ctx, base, 192 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = frame.Address(0);
    // Halve the part of the track where it must be, until that is very short
    double from = Real(kZero), to = Real(kOne), middle;
    do
    {
        middle = Single(Single(to + from) * Real(kHalf));
        ctx.f1.f64 = middle;
        Call(ctx, base, camera_track_evaluate, definition, 0u, direction, 0u, track);
        const double x = Real(direction), y = Real(direction + 4);
        // How far around, which isn't used here
        ctx.f1.f64 = y;
        ctx.f2.f64 = x;
        Call(ctx, base, game_atan2);
        // How far up or down it looks there
        ctx.f1.f64 = Real(direction + 8);
        ctx.f2.f64 = Single(std::sqrt(Single(x * x + Single(y * y))));
        Call(ctx, base, game_atan2);
        if (Single(ctx.f1.f64) < angle)
            from = middle;
        else
            to = middle;
    } while (Single(to - from) > Real(kAlmostNothing));
    return float(middle);
})

// Makes a color out of hue, saturation and brightness.
//   In:  r3 {hue 0 to 1 (more goes around again), saturation, brightness}; r4 where to put {red, green, blue}
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_INT(82298678, color_from_hue, {
    constexpr uint32_t kSix = 0x820397E4;
    const uint32_t from = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Only what comes after the point counts, because the circle of colors begins again at 1
    ctx.f1.f64 = Real(from);
    Call(ctx, base, game_floor);
    const double hue = Single(Real(from) - Single(ctx.f1.f64)), saturation = Real(from + 4), bright = Real(from + 8);
    const auto Set = [&](double red, double green, double blue) {
        StoreFloat(out, red);
        StoreFloat(out + 4, green);
        StoreFloat(out + 8, blue);
        return out;
    };
    if (saturation == Real(kZero))
        return Set(bright, bright, bright);  // gray

    // The circle of colors has six parts. In each, one of the three is full, one is least, and one goes up or down
    const double one = Real(kOne), place = Single(hue * Real(kSix));
    const int32_t part = h3::native::objects::TruncateToInt32(place);
    // How strong a color is that is at its least, one that goes down in this part, and one that goes up
    const double least = Single(Single(one - saturation) * bright), after = Single(place - Single(double(part))), before = Single(one - after);
    const double falls = Single(Single(-(saturation * after - one)) * bright), rises = Single(Single(-(before * saturation - one)) * bright);
    switch (part)
    {
        case 0:
            return Set(bright, rises, least);
        case 1:
            return Set(falls, bright, least);
        case 2:
            return Set(least, bright, rises);
        case 3:
            return Set(least, falls, bright);
        case 4:
            return Set(rises, least, bright);
        default:
            return Set(bright, least, falls);
    }
})

// Makes solid things (flat pieces, bars and balls) out of the corners, edges and faces of a shape that were found near a place.
//   In:  r3 the shape; r4 what was found: three lists, each {how many, their numbers}: faces, at +2052 edges, at +4104 corners; r5 the
//        shape's matrix, or 0; f1 and f2 sizes, up and around; r8 object, r9 its piece, r10 instance, or -1 each; on the stack: which part
//        of the level it is, or -1, and where to put them
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82299A18, solid_things_make_from_shape, {
    constexpr uint32_t kEdges = 2052, kCorners = 4104;
    const uint32_t shape = ctx.r3.u32, found = ctx.r4.u32, matrix = ctx.r5.u32, object = ctx.r8.u32, piece = ctx.r9.u32, instance = ctx.r10.u32;
    const uint32_t part = Load32(ctx.r1.u32 + 84), out = Load32(ctx.r1.u32 + 92);
    const double up = ctx.f1.f64, beside = ctx.f2.f64;
    GuestFrame frame(ctx, base, 256 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = shape;
    // The level itself has things that belong to two parts of it: only one of the parts counts them
    const auto Counts = [&](PPCFunc* test, uint32_t number) {
        if (object != kNone || instance != kNone)
            return true;
        if (part == kNone)
            return false;
        result = Call(ctx, base, test, part, number);
        return True(result);
    };
    const auto SetSizes = [&]() {
        ctx.f1.f64 = up;
        ctx.f2.f64 = beside;
    };

    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(found + kCorners)); ++i)
    {
        const uint32_t at = found + kCorners + 4 + i * 4;
        if (!Counts(level_vertex_is_solid, Load32(at)))
            continue;
        uint32_t corner = Load32(shape + 88) + Load32(at) * 16;                              // {place, (16 bits) one of its edges}
        const uint32_t edge = Load32(shape + 76) + Load16(corner + 12) * 12;                 // {.., +8 (16 bits) a face}
        const uint32_t number = uint32_t(Short(edge + 8)), face = Load32(shape + 64) + number * 12;  // {.., +4, +8 (16 bits), +10 (byte)}
        // The shape belongs to an object that has moved: turn the corner, make it larger, and move it
        if (matrix != 0)
        {
            const uint32_t moved = frame.Address(32);
            const double size = Real(matrix), x = Single(Real(corner) * size), y = Single(Real(corner + 4) * size);
            const double z = Single(Real(corner + 8) * size);
            for (uint32_t axis = 0; axis < 12; axis += 4)
            {
                const double turned = Single(Real(matrix + 4 + axis) * x + Single(Real(matrix + 28 + axis) * z
                    + Single(Real(matrix + 16 + axis) * y)));
                StoreFloat(moved + axis, Single(turned + Real(matrix + 40 + axis)));
            }
            corner = moved;
        }
        // The last arguments are on the stack
        Store32(frame.Address(20), out);
        Store8(frame.Address(7), Load16(face + 8));
        Store16(frame.Address(14), Load16(face + 4));
        SetSizes();
        result = Call(ctx, base, collision_shape_add_ball, corner, 0u, 0u, object, piece, part, number, Load8(face + 10));
    }
    // The edges and the faces go the same way, each with a function of its own
    const auto MakeAll = [&](uint32_t list, PPCFunc* test, PPCFunc* make) {
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
        {
            const uint32_t at = list + 4 + i * 4;
            if (!Counts(test, Load32(at)))
                continue;
            Store32(frame.Address(4), out);
            SetSizes();
            result = Call(ctx, base, make, shape, Load32(at), matrix, 0u, 0u, object, piece, part);
        }
    };
    MakeAll(found + kEdges, level_edge_is_solid, collision_add_edge);
    MakeAll(found, level_surface_is_solid, collision_add_surface);
    return result;
})

// Finds which of the solid things around a way it hits first.
//   In:  r3 the things {(16 bits) how many balls, bars and flat pieces, +8 balls, 36 bytes each, +9224 bars, 48 each, +21512 flat pieces,
//        112 each}; r4 from; r5 the way; r6 where to put it {what it belongs to, .., +16 how far along the way, 0 to 1, +20 the place, +32
//        plane}
//   Out: r3 = 1 if it hits one
// (name unconfirmed)
H3_REPLACE_INT(8229A3C0, solid_things_find_first_hit, {
    constexpr uint32_t kKinds = 3, kTowards = 0x8273A1C4;  // a little below 0: the way has to go against the surface
    constexpr uint32_t kFirst[kKinds] = { 8, 9224, 21512 };
    constexpr uint32_t kBytes[kKinds] = { 36, 48, 112 };
    const uint32_t things = ctx.r3.u32, from = ctx.r4.u32, way = ctx.r5.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 256 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t farAt = frame.Address(0), plane = frame.Address(16), bestPlane = frame.Address(32);
    double best = Real(kLargest);
    uint32_t hit = 0;
    PPCFunc* const tests[kKinds] = { point_hits_ball, point_hits_rod, point_hits_flat_piece };
    for (uint32_t kind = 0; kind < kKinds; ++kind)
        for (int32_t i = 0; i < Short(things + kind * 2); ++i)
        {
            const uint32_t thing = things + kFirst[kind] + uint32_t(i) * kBytes[kind];
            // Does it hit this one at all, and sooner than the best so far?
            if (!True(Call(ctx, base, tests[kind], thing, from, way, farAt, plane)) || !(best > Real(farAt)))
                continue;
            // Does it move towards the surface? One that moves away from it, or along it, doesn't hit it
            const double against = Single(Real(way) * Real(plane) + Single(Real(way + 4) * Real(plane + 4)
                + Single(Real(way + 8) * Real(plane + 8))));
            if (!(against < Real(kTowards)))
                continue;
            best = Real(farAt);
            hit = thing;
            Copy(bestPlane, plane, 16);
        }

    // Nothing: it gets to the end of the way (1)
    if (hit == 0)
    {
        StoreFloat(out + 16, Real(kOne));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(out + 20 + axis, Single(Real(from + axis) + Real(way + axis)));
        return 0;
    }
    StoreFloat(out + 16, best);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(out + 20 + axis, Single(Real(way + axis) * best + Real(from + axis)));
    Copy(out + 32, bestPlane, 16);
    // What it belongs to: {object, .., (bytes) two numbers, (16 bits) the surface}
    Copy(out, hit, 8);
    Copy(out + 8, hit + 12, 4);
    Store8(out + 12, Load8(hit + 16));
    Store8(out + 13, Load8(hit + 17));
    Store16(out + 14, Load16(hit + 18));
    return 1;
})
