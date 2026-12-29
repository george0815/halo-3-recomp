// Drawing a picture of the game from beginning to end, cameras, what decides a round in multiplayer, sounds that begin, and small questions
// about surfaces and buttons.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "render/pile_of_views.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208E388, video_update);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A06A0, user_player_get_followed);
H3_GAME_FUNCTION(820A1970, player_action_clear);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(820F7E08, effects_update_for_picture);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F8550, sound_create);
H3_GAME_FUNCTION(8212AB00, director_get_view_kind);
H3_GAME_FUNCTION(8212AC48, user_find_watching_screen);
H3_GAME_FUNCTION(82140778, screen_get_split);
H3_GAME_FUNCTION(82140890, output_user_listener_iterator_next);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82147098, view_draw_whole);
H3_GAME_FUNCTION(82147198, cameras_take_newest_directions);
H3_GAME_FUNCTION(821472A8, renderer_begin_picture);
H3_GAME_FUNCTION(82148240, player_view_prepare);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(821493C0, visible_lists_clear);
H3_GAME_FUNCTION(8214C310, device_set_shader_threads);
H3_GAME_FUNCTION(8214DE98, device_begin_command_list);
H3_GAME_FUNCTION(8214DED0, contrails_send_new_to_chip);
H3_GAME_FUNCTION(8214E138, contrails_update_on_chip);
H3_GAME_FUNCTION(8214FFA8, particles_send_new_to_chip);
H3_GAME_FUNCTION(82150288, particles_update_on_chip);
H3_GAME_FUNCTION(82150DA0, hidden_tests_check_settings);
H3_GAME_FUNCTION(82150EB8, detail_settings_choose);
H3_GAME_FUNCTION(82150FE8, text_print_list);
H3_GAME_FUNCTION(82167FB8, device_set_high_precision_blend_0);
H3_GAME_FUNCTION(82168060, device_set_high_precision_blend_1);
H3_GAME_FUNCTION(82168108, device_set_high_precision_blend_2);
H3_GAME_FUNCTION(821681B0, device_set_high_precision_blend_3);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218EA38, font_lock_release);
H3_GAME_FUNCTION(8218F918, menu_view_begin);
H3_GAME_FUNCTION(8218F9D8, picture_draw_whole_view);
H3_GAME_FUNCTION(821906A0, screen_draw_film_fade_and_camera_place);
H3_GAME_FUNCTION(821909C0, screen_draw_scene_overlay);
H3_GAME_FUNCTION(82191318, view_draw_cover_picture);
H3_GAME_FUNCTION(82191480, captions_draw);
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(821921A8, frame_begin);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(82201618, user_get_unit_to_watch);
H3_GAME_FUNCTION(82207080, team_get_rounds_won);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(82207890, player_get_place);
H3_GAME_FUNCTION(822078F8, team_get_place);
H3_GAME_FUNCTION(82207960, teams_are_all_first);
H3_GAME_FUNCTION(82207A78, players_are_all_first);
H3_GAME_FUNCTION(82207B38, player_get_lead);
H3_GAME_FUNCTION(82208DA0, game_engine_tell_round_over);
H3_GAME_FUNCTION(82208E80, game_results_write);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220D0E0, threads_carry_out_requests);
H3_GAME_FUNCTION(8220D630, loading_screen_update_for_join);
H3_GAME_FUNCTION(8220EF98, movie_draw);
H3_GAME_FUNCTION(8223E0F0, sound_permutation_reference_valid);
H3_GAME_FUNCTION(82244BB8, statistics_add);
H3_GAME_FUNCTION(82244D00, statistics_set_number);
H3_GAME_FUNCTION(82244E28, statistics_set_player_place);
H3_GAME_FUNCTION(82244EA0, statistics_set_team_place);
H3_GAME_FUNCTION(82250160, game_get_rules);
H3_GAME_FUNCTION(822662B8, player_traits_get_damage);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(82296900, orbiting_camera_set_object);
H3_GAME_FUNCTION(82296A18, flying_camera_construct);
H3_GAME_FUNCTION(822976A8, watching_camera_begin);
H3_GAME_FUNCTION(8229AD18, points_begin_round);
H3_GAME_FUNCTION(8229B5E8, points_add_to_player);
H3_GAME_FUNCTION(8229B748, points_add_to_team);
H3_GAME_FUNCTION(8229E418, leaders_get_team_place);
H3_GAME_FUNCTION(822A6080, controllers_button_is_pressed);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(824493E8, window_view_set_up);
H3_GAME_FUNCTION(82449470, window_clear);
H3_GAME_FUNCTION(82449500, window_draw_menus);
H3_GAME_FUNCTION(8244A3B8, screen_text_draw_or_measure);
H3_GAME_FUNCTION(8244AE08, water_ripples_add);
H3_GAME_FUNCTION(8244B5C0, water_ripples_update);
H3_GAME_FUNCTION(82451168, loading_ring_draw_next);
H3_GAME_FUNCTION(82463BA0, light_volumes_update_on_chip);
H3_GAME_FUNCTION(82464B90, beams_update_on_chip);
H3_GAME_FUNCTION(82475C10, player_weapon_note_animation_events);
H3_GAME_FUNCTION(8247C3F8, split_screen_draw_borders);
H3_GAME_FUNCTION(82486700, list_go_to_data_line);
H3_GAME_FUNCTION(8248B648, widget_find_own_screen);
H3_GAME_FUNCTION(8248B738, widget_find_own_list);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259E3B0, GlobalMemoryStatus);
H3_GAME_FUNCTION(82710228, BinkWait);
H3_GAME_FUNCTION(82710858, BinkDoFrame);
H3_GAME_FUNCTION(82710E58, BinkNextFrame);
H3_GAME_FUNCTION(82711038, BinkGoto);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace statistics = h3::native::game::statistics;  // the numbers that are kept of a match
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

    uint32_t Player(const PPCContext& ctx, uint32_t player) { return TlsElement(ctx, kPlayers, player, 880); }

    constexpr uint32_t kMultiplayer = 2;                           // a kind of game, at +16 of the game's state
    constexpr uint32_t kDecidesHere = 63528;                       // (byte, in the game's state) this console decides what happens
    constexpr uint32_t kRoundNumber = 57610, kHasTeams = 8;        // (16 bits), and a bit
    constexpr uint32_t kSeenThrough = 184;    // slot, and in it for each user the player that they see through
    constexpr uint32_t kCameraBytes = 968, kView = 272;  // slot: the camera of each user

    // The settings of a multiplayer game, or 0
    uint32_t Settings(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame) + 16;
        return Load32(game) == kMultiplayer ? game + 552 : 0;
    }
    // What the score boards keep for a player: 52 bytes {.., +2 place, +4, +6 (16 bits each), .., +14 score}, and for a team: 24 bytes,
    // from +832 on {.., +2 place, .., +14 score}
    uint32_t PlayerScore(PPCContext& ctx, uint8_t* base, uint32_t player)
    {
        return Call(ctx, base, game_engine_get_state) + (player & 0xFFFF) * 52;
    }
    uint32_t TeamScore(PPCContext& ctx, uint8_t* base, uint32_t team) { return Call(ctx, base, game_engine_get_state) + 832 + team * 24; }

    // The round is over: nothing that was announced counts any more
    uint32_t EndRound(PPCContext& ctx)
    {
        Store32(kLeadersNoted, kNone);
        Store32(kLeadersNoted + 128, kNone);
        const uint32_t round = TlsSlot(ctx, tls::kGameEngineGlobals);
        Store32(round, Load32(round) | 1);
        return ctx.r3.u32;
    }
}

// Begins to play a sound.
//   In:  r3 sound, or -1; r4 how {bits and place (76 bytes; +3 (byte) where from), +76 filter, +80 object, +84 who gave it, +88 its data,
//        or 0, +92 which recording, or 0, +96 bit 1: +100 counts, +100 a number}
//   Out: r3 = the playing sound, or -1
// (name unconfirmed)
H3_REPLACE_INT(821FDA88, sound_begin, {
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001; a slot
    constexpr uint32_t kBasic = 5, kHasOwner = 0x20, kHasObject = 8, kHasFilter = 0x100, kHasRecording = 0x400;
    const uint32_t sound = ctx.r3.u32, how = ctx.r4.u32;
    if (sound == kNone)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320 - 80);
    const uint32_t definition = TagData(sound);
    // How important it is: as it was given, 3 for a sound from a place that isn't special, otherwise 1
    uint32_t number = 1;
    if ((Load32(how + 96) & 1) != 0)
        number = Load32(how + 100);
    else if ((Load8(how + 3) & 0xF0) != 0 && (Load16(definition) & 0x400) == 0)
        number = 3;
    const uint32_t owner = Load32(how + 84), object = Load32(how + 80), filter = Load32(how + 76);
    const uint32_t request = frame.Address(16), place = request + 12;
    // What the request has in it, and then all of it
    Store32(request, kBasic | (owner != 0 ? kHasOwner : 0) | (object != kNone ? kHasObject : 0) | (filter != kNone ? kHasFilter : 0));
    Store32(request + 4, number);
    Call(ctx, base, memory_copy, place, how, 76u);
    Store32(request + 88, object);
    Store32(request + 96, owner);
    Store32(request + 160, filter);

    // Some classes of sounds are special, but for sounds that say otherwise
    const auto ClassOf = [&] { return Call(ctx, base, sound_class_get, uint32_t(Byte(definition + 2))); };
    if ((Load16(ClassOf() + 10) >> 7 & 1) != 0 && (Load16(definition) & 0x80) == 0)
        Store16(place, Load16(place) | 0x800);
    // 40 bytes about who gave it, or nothing
    if (const uint32_t data = Load32(how + 88); data != 0)
    {
        Copy(request + 100, data, 40);
        Store16(request + 148, 40);
    }
    else
    {
        Call(ctx, base, memory_fill, request + 100, 0u, 48u);
        Store16(request + 148, 0);
    }
    // One certain recording of the sound, if it has such a one
    const uint32_t recording = Load32(how + 92);
    if (recording != 0 && True(Call(ctx, base, sound_permutation_reference_valid, sound, recording)))
    {
        Store32(request, Load32(request) | kHasRecording);
        Store16(request + 164, uint32_t(Byte(recording)));
        Store16(request + 166, uint32_t(Byte(recording + 1)));
    }
    const uint32_t playing = Call(ctx, base, sound_create, sound, request);
    if (playing == kNone)
        return kNone;

    // Speech: nobody else should speak until this is over
    const uint32_t classBits = Load16(ClassOf() + 8);
    if ((classBits & 2) == 0 || (classBits & 4) == 0)
        return playing;
    const uint32_t time = TlsSlot(ctx, kGameTime), placeBits = Load16(place);
    const double seconds = Single(ToReal(Load32(definition + 20)) * Real(kThousandth));
    const double ticksPerSecond = Single(double(Short(time + 4)));
    const int32_t ticks = h3::native::objects::TruncateToInt32(Single(seconds * ticksPerSecond + Real(kHalf)));
    // Until then, and 10 ticks more: only for speech that comes from a place or that is marked
    const uint32_t end = uint32_t(ticks) + Load32(time + 12) + 10;
    if ((placeBits >> 8 & 1) == 0 && (placeBits >> 11 & 1) == 0 && (Load8(place + 3) & 0xF0) != 0)
        return playing;
    const uint32_t state = TlsSlot(ctx, tls::kGameSound);
    Store32(state + 52, uint32_t(std::max(int32_t(end), int32_t(Load32(state + 52)))));
    return playing;
})

// Gives a user another kind of camera.
//   In:  r3 what decides where they look from {.., +4 the camera {its functions, ..}, .., +316 seconds, +320 user}; r4 kind: 0 behind the
//        character, 1 around something, 2 flying, 3 through the character's eyes, 4 at a dead character, 5 stays where it is, 6 a script
//        moves it, 7 follows somebody in a film; r6 (byte) not 0 = also if it is of that kind; f1 seconds for the way there
//   Out: r3 = 1 if it was changed
// (name unconfirmed)
H3_REPLACE_INT(82201690, director_set_camera, {
    constexpr uint32_t kLastKinds = 1412;  // a slot; in it for each user {the game's own camera kind, the kind}, 12 bytes
    constexpr uint32_t kKeepsNobody = 0x82001494;
    enum : uint32_t { kBehind, kAround, kFlying, kEyes, kDead, kStays, kScript, kFollows };
    const uint32_t director = ctx.r3.u32, kind = ctx.r4.u32, camera = director + 4;
    const bool isForced = True(ctx.r6.u32);
    const double seconds = ctx.f1.f64;
    const bool differs = CallMethod(ctx, base, camera, 0) != kind;
    GuestFrame frame(ctx, base, 192 - 80);
    // Which kind of camera each user had last. If it is another one now, their weapon may have to be shown in another way
    const auto NoteKind = [&] {
        const uint32_t gamesKind = Call(ctx, base, director_get_view_kind, director);
        const uint32_t directors = TlsSlot(ctx, tls::kDirectors), last = directors + kLastKinds + Load32(director + 320) * 12;
        if (Load32(last) == gamesKind && Load32(last + 4) == kind)
            return;
        Store32(last, gamesKind);
        Store32(directors + kLastKinds + 4 + Load32(director + 320) * 12, kind);
        const uint32_t hands = Load32(director + 320);
        for (uint32_t hand = 0; hand < 2; ++hand)
            Call(ctx, base, player_weapon_note_animation_events, hands, hand);
    };
    // It is this kind already
    if (!differs && !isForced)
    {
        NoteKind();
        return 0u;
    }

    const uint32_t user = Load32(director + 320);
    const auto Clear = [&](uint32_t first, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i)
            StoreFloat(camera + first + i * 4, Real(kZero));
    };
    // What all of them begin with: {functions, +4 object, +8, +12, ..}
    const auto Begin = [&](uint32_t functions, uint32_t object) {
        Store32(camera + 8, 0);
        Store32(camera + 12, 0);
        Store32(camera, functions);
        Store32(camera + 4, object);
    };
    const auto Character = [&] { return Call(ctx, base, user_get_unit_to_watch, user); };
    const uint32_t view = TlsSlot(ctx, tls::kObservers) + user * kCameraBytes + kView;
    switch (kind)
    {
    // Behind the character: it begins without any turn of its own
    case kBehind:
    {
        const uint32_t character = Character();
        Begin(0x82040E7C, character);
        for (uint32_t at = 44; at <= 47; ++at)
            Store8(camera + at, 0);
        Store16(camera + 48, 0);
        Store32(camera + 40, character);
        Clear(16, 2);
        StoreFloat(camera + 24, Real(kOne));
        Store16(camera + 50, 0xFFFF);
        Copy(camera + 28, kZeroVector, 12);
        break;
    }
    // Around the character: how far away and how wide it sees comes from the settings of the cameras
    case kAround:
    {
        const uint32_t character = Character();
        Begin(0x82040EB0, kNone);
        StoreFloat(camera + 24, Real(kCameraFovScale + 100));
        StoreFloat(camera + 28, Real(kCameraFovScale + 112));
        Store8(camera + 32, 1);
        Store8(camera + 33, 1);
        Store8(camera + 34, 0);
        Clear(16, 2);
        Call(ctx, base, orbiting_camera_set_object, camera, character);
        break;
    }
    case kFlying:
        Call(ctx, base, flying_camera_construct, camera, user);
        break;

    // Through the eyes of the character
    case kEyes:
        Begin(kKeepsNobody, Character());
        Store8(camera + 28, 0);
        Clear(16, 3);
        break;

    // At the dead character of the player whom this user sees through
    case kDead:
    {
        Begin(0x82040F18, kNone);
        Store8(camera + 57, user);
        const uint32_t player = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kSeenThrough + user * 4);
        Store32(camera + 48, player);
        if (player == kNone)
            break;
        // The character that the player moves, or the one before
        uint32_t unit = Load32(Player(ctx, player) + 40);
        if (unit == kNone)
            unit = Load32(Player(ctx, player) + 44);
        if (unit != kNone)
            Call(ctx, base, watching_camera_begin, camera, unit);
        break;
    }
    // It stays exactly where it is now: place, direction, what is up, and how wide it sees
    case kStays:
        Begin(0x82040F4C, kNone);
        Copy(camera + 16, view, 12);
        Copy(camera + 28, view + 40, 12);
        Copy(camera + 40, view + 52, 12);
        StoreFloat(camera + 52, Real(view + 64));
        break;

    case kScript:
        Begin(0x82040DD0, kNone);
        break;

    // In a film: it begins where the camera is now, and has nobody to follow so far
    case kFollows:
        Begin(0x82040F80, kNone);
        Store32(camera + 20, kKeepsNobody);
        Store32(camera + 24, kNone);
        Store32(camera + 28, 0);
        Store32(camera + 32, 0);
        Clear(36, 3);
        Store8(camera + 48, 0);
        Copy(camera + 52, view, 12);
        Copy(camera + 64, view + 40, 12);
        Store8(camera + 16, 0);
        Store8(camera + 17, 0);
        break;
    }

    // The way there takes some time
    StoreFloat(director + 316, seconds);
    NoteKind();
    return 1u;
})

// Theater mode: sets the mark in the list of players to the one that the camera follows.
//   In:  r3 what decides where a user looks from (see director_set_camera; +324 whom the camera follows)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82201E60, film_menu_select_followed, {
    constexpr uint32_t kListType = 5, kPlayerNumber = 8, kFollows = 7;
    const uint32_t director = ctx.r3.u32, user = Load32(director + 320);
    GuestFrame frame(ctx, base, 80);
    const uint32_t controller = Call(ctx, base, signed_in_user_find, user);
    if (controller == kNone)
        return ctx.r3.u32;
    const uint32_t screen = Call(ctx, base, user_find_watching_screen, Load32(kControllerUsers + controller * 4));
    // {.., +216 the widget that is chosen, +220 (byte) it is going away, .., +404 where its lists get their entries from, .., +532 how
    // many}
    if (screen == 0 || Load8(screen + 220) != 0)
        return screen;
    const uint32_t list = Load32(screen + 216);
    if (list == 0 || Load32(list + 8) != kListType)
        return screen;
    const int32_t sources = int32_t(Load32(screen + 532));
    uint32_t source = 0;
    for (int32_t i = 0; i < sources && source == 0; ++i)
        if (const uint32_t one = Load32(screen + 404 + uint32_t(i) * 4); Load32(one + 4) == menu::kCameraListDatasource)
            source = one;

    // A value of an entry: {the value, its kind (2 = a number)}
    const uint32_t value = frame.Address(0);
    Store32(value, kNone);
    Store32(value + 4, 2);
    const auto IsFollowed = [&](uint32_t followed) { return Load32(value + 4) == 2 && Load32(value) == followed; };

    // Is the mark there already?
    const uint32_t functions = Load32(source), chosen = CallMethod(ctx, base, list, 20);
    if (True(CallIndirect(ctx, base, Load32(functions + 40), source, chosen, value, kPlayerNumber)))
    {
        uint32_t followed = Load32(director + 324);
        if (CallMethod(ctx, base, director + 4, 0) == kFollows)
            followed = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kSeenThrough + user * 4);
        if (IsFollowed(followed))
            return ctx.r3.u32;
    }

    // Look for the player in the list
    uint32_t entry = CallMethod(ctx, base, source, 24);
    for (bool isFound = false; entry != kNone && !isFound; entry = CallMethod(ctx, base, source, 28, entry))
    {
        CallMethod(ctx, base, source, 40, entry, value, kPlayerNumber);
        const uint32_t followed =
            CallMethod(ctx, base, director + 4, 0) == kFollows ? Call(ctx, base, user_player_get_followed, user) : Load32(director + 324);
        if (Load32(value) == kNone || !IsFollowed(followed))
            continue;
        const uint32_t itsScreen = Call(ctx, base, widget_find_own_list, list), text = Call(ctx, base, widget_find_own_screen, list);
        Call(ctx, base, list_go_to_data_line, text, itsScreen, entry, 0u, 0u);
        isFound = true;
    }
    return entry;
})

// Works out how much of a sound each speaker plays, by how near its direction is: 1 for the same direction, 0 for the opposite one.
//   In:  r3 direction to the sound {to the front, to the left, up}; r4 where to put the numbers; r6 how many speakers
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82205BF8, speakers_get_shares, {
    constexpr uint32_t kSpeakers = 0x82035CFC, kKnown = 5;  // their directions, 12 bytes each; the last ones have none
    const uint32_t direction = ctx.r3.u32, shares = ctx.r4.u32;
    const int32_t count = int32_t(ctx.r6.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    for (int32_t i = 0; i < count; ++i)
    {
        double distance = Real(kZero);
        if (uint32_t(i) < kKnown)
        {
            // A quarter of the squared distance between the two directions: from 0 (the same) to 1 (opposite)
            const uint32_t speaker = kSpeakers + uint32_t(i) * 12;
            const auto Half = [&](uint32_t at) { return Single(Single(Real(direction + at) - Real(speaker + at)) * Real(kHalf)); };
            const double y = Half(4), z = Half(8), x = Half(0);
            const double squared = Single(x * x + Single(z * z + Single(y * y)));
            distance = !(squared > Real(kZero)) ? Real(kZero) : !(squared < Real(kOne)) ? Real(kOne) : squared;
        }
        StoreFloat(shares + uint32_t(i) * 4, Single(Real(kOne) - distance));
    }
    return direction;
})

// A round of a multiplayer game is won or over: counts it, and decides whether the whole game is over with it.
//   In:  r3 who has won: a team (in a game with teams) or a player, or -1; r4 (byte) not 0 = the game is over; r5 why, 21 and 22 = whatever
//        the settings say about the number of rounds
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82208758, round_end, {
    constexpr uint32_t kRoundsWon = 7, kMostRounds = 31, kGoodScore = 15, kPerfect = 1;
    enum : uint32_t { kAllRounds = 7, kTeamHasWon = 8, kPlayerHasWon = 9, kTooManyRounds = 10, kLeft = 21, kEnded = 22 };
    const uint32_t winner = ctx.r3.u32;
    bool isOver = True(ctx.r4.u32);
    // (see the numbers for the reasons above)
    uint32_t why = ctx.r5.u32;
    GuestFrame frame(ctx, base, 192 - 80);
    const uint32_t walk = frame.Address(16), values = frame.Address(0);
    const auto BeginPlayers = [&] { BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers)); };
    // Go through all entries of the table that are in use and take part
    const auto NextPlayer = [&] { return True(Call(ctx, base, players_iterator_next_active, walk)); };

    // One more for the winner. A player without any deaths and with a good score also gets a medal
    int32_t won = 0;
    if (winner != kNone)
    {
        if (True(Call(ctx, base, engine_has_teams)) && winner <= 7)
        {
            Call(ctx, base, points_add_to_team, Call(ctx, base, game_engine_get_state), winner, kRoundsWon, 1u,
                uint32_t(statistics::number::kRoundsWon));
            BeginPlayers();
            while (NextPlayer())
            {
                // Every player of the team gets the round, too
                if (Load32(Load32(walk) + 312) != winner)
                    continue;
                const uint32_t player = Load32(walk + 8);
                Call(ctx, base, points_add_to_player, Call(ctx, base, game_engine_get_state), player, kRoundsWon, 1u,
                    uint32_t(statistics::number::kRoundsWon), 0u);
                if (Load32(Call(ctx, base, game_get_rules)) != kMultiplayer)
                    continue;
                const uint32_t score = PlayerScore(ctx, base, player);
                // The medal is only for the usual kind of game, without a death, and with 15 kills
                if (Load16(score + 6) != 0 || Short(score + 4) < int32_t(kGoodScore))
                    continue;
                Store32(values, 0);
                Call(ctx, base, give_medal, kPerfect, uint32_t(int32_t(int16_t(player))), player, kNone, values);
            }
            won = Short(TeamScore(ctx, base, winner) + 14);
        }
        else if (Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), winner) != 0)
        {
            Call(ctx, base, points_add_to_player, Call(ctx, base, game_engine_get_state), winner, kRoundsWon, 1u,
                uint32_t(statistics::number::kRoundsWon), 0u);
            const uint32_t score = PlayerScore(ctx, base, winner);
            won = Short(score + 14);
            if (Load32(Settings(ctx)) == kMultiplayer && Load16(score + 6) == 0 && Short(score + 4) >= int32_t(kGoodScore))
            {
                Store32(values, 0);
                Call(ctx, base, give_medal, kPerfect, winner & 0xFFFF, winner, kNone, values);
            }
        }
    }

    // Everybody has played one more round, and every team
    constexpr uint32_t kRoundsPlayed = 4;
    BeginPlayers();
    while (NextPlayer())
        Call(ctx, base, statistics_add, uint32_t(int32_t(int16_t(Load32(walk + 8)))), kNone, kRoundsPlayed, 1u);
    if (True(Call(ctx, base, engine_has_teams)))
        for (uint32_t team = 0; team < 8; ++team)
            if (True(Call(ctx, base, team_is_active, team)))
                Call(ctx, base, statistics_add, kNone, team, kRoundsPlayed, 1u);

    // Is that enough? {.., +262 how many rounds, +263 (bytes) how many somebody has to win}
    const uint32_t rounds = why == kEnded || why == kLeft ? kNone : Load8(Settings(ctx) + 262);
    const int32_t needed = Load8(Settings(ctx) + 263);
    // All rounds are played
    if (int32_t(rounds) > 0 && int32_t(rounds) <= Short(TlsSlot(ctx, tls::kGameEngineGlobals) + kRoundNumber) + 1)
    {
        why = kAllRounds;
        isOver = true;
    }
    if (needed > 0)
    {
        // Has somebody won as many as are needed?
        if (True(Call(ctx, base, game_engine_is_running)) && (Load32(TlsSlot(ctx, tls::kGameEngineGlobals)) & kHasTeams) != 0)
        {
            BeginPlayers();
            while (NextPlayer())
            {
                if (int32_t(Call(ctx, base, team_get_rounds_won, Load32(Load32(walk) + 312))) < needed)
                    continue;
                why = kTeamHasWon;
                isOver = true;
                break;
            }
        }
        else
        {
            why = kPlayerHasWon;
            isOver = won >= needed;
        }
    }
    // There is no room for more rounds in the game's notes
    if (Short(TlsSlot(ctx, tls::kGameEngineGlobals) + kRoundNumber) >= int32_t(kMostRounds))
    {
        why = kTooManyRounds;
        isOver = true;
    }
    Call(ctx, base, game_engine_tell_round_over, isOver ? 1u : 0u);
    if (isOver)
        Call(ctx, base, game_results_write);
    return EndRound(ctx);
})

// Tells the score boards how every player and every team stands, in each tick of a multiplayer game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82209A00, scores_update_places, {
    constexpr uint32_t kPlayerCount = 16, kTeams = 8, kHasLeft = 2;
    GuestFrame frame(ctx, base, 176 - 80);
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const uint32_t highestTeam = hasTeams ? kTeams : 16;
    const bool isTied = True(hasTeams ? Call(ctx, base, teams_are_all_first) : Call(ctx, base, players_are_all_first));
    uint32_t teamsDone = 0;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        // Each player, with the full number that belongs to the entry
        const uint32_t table = TlsSlot(ctx, kPlayers);
        if (int32_t(i) >= int32_t(Load32(table + 56)))
            continue;
        const uint32_t entry = Load32(table + 36) * i + Load32(table + 68), number = Load16(entry);
        if (number == 0 || Load32(entry + 312) >= highestTeam)
            continue;
        const uint32_t player = number << 16 | i, points = uint32_t(Short(PlayerScore(ctx, base, player) + 2));
        Call(ctx, base, statistics_set_player_place, i, points, Call(ctx, base, player_get_place, player));
        const uint32_t team = hasTeams ? Load32(entry + 312) : kNone;
        // The player has played this game to the end, and the first one (or the first team) has won it, unless all are equal
        if ((Load32(entry + 4) & kHasLeft) == 0 && (!hasTeams || team != kNone))
        {
            Call(ctx, base, statistics_set_number, i, team, uint32_t(statistics::number::kGamesCompleted), 1u);
            if (!isTied && Call(ctx, base, hasTeams ? team_get_place : player_get_place, hasTeams ? team : player) == 0)
                Call(ctx, base, statistics_set_number, i, hasTeams ? Load32(entry + 312) : kNone, uint32_t(statistics::number::kGamesWon), 1u);
        }
        if (!hasTeams)
            continue;
        // Each team once
        const uint32_t itsTeam = Load32(entry + 312);
        if (itsTeam >= kTeams || (ShiftBit(itsTeam) & teamsDone) != 0)
            continue;
        const uint32_t teamPoints = uint32_t(Short(TeamScore(ctx, base, itsTeam) + 2)), rank = Call(ctx, base, team_get_place, itsTeam);
        Call(ctx, base, statistics_set_team_place, Load32(entry + 312), teamPoints, rank);
        teamsDone |= ShiftBit(Load32(entry + 312)) & 0xFFFF;
    }
    if (!hasTeams)
        return ctx.r3.u32;

    // Teams that nobody is in any more
    for (uint32_t team = 0; team < kTeams; ++team)
    {
        // Only teams that take part in this match, and only if there are teams
        const uint32_t round = TlsSlot(ctx, tls::kGameEngineGlobals);
        if ((ShiftBit(team) & teamsDone) != 0 || EngineOfMatch(ctx) == 0 || (Load32(round) & kHasTeams) == 0)
            continue;
        if ((Load16(round + 14) & ShiftBit(team)) == 0)
            continue;
        const uint32_t points = uint32_t(Short(TeamScore(ctx, base, team) + 2));
        // The table has two numbers for each place, so half of it is the place
        const uint32_t decidesHere = Load8(TlsSlot(ctx, kGame) + kDecidesHere) != 0 ? 1 : 0;
        const uint32_t teamPlace = Call(ctx, base, leaders_get_team_place, team, decidesHere);
        Call(ctx, base, statistics_set_team_place, team, points, teamPlace == kNone ? kNone : uint32_t(int32_t(teamPlace) / 2));
        teamsDone |= ShiftBit(team);
    }
    return ctx.r3.u32;
})

// Begins a round of a multiplayer game anew: empties the scores and tells the rules of this kind of game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82209F60, round_restart, {
    constexpr uint32_t kRestarts = 32;
    if (EngineOfMatch(ctx) != 0)
        Call(ctx, base, points_begin_round, Call(ctx, base, game_engine_get_state));
    if (const uint32_t engine = EngineOfMatch(ctx); engine != 0)
        CallMethod(ctx, base, engine, kRestarts);
    return EndRound(ctx);
})

// How much a player's damage counts against another player: as the player's abilities say, and nothing against the own team when that is
// switched off.
//   In:  r3 who hurts, or -1; r4 who is hurt, or -1
//   Out: f1 = by how much to multiply the damage
// (name unconfirmed)
H3_REPLACE_FLOAT(8220A038, players_get_damage_scale, {
    constexpr uint32_t kFriendlyFire = 1;  // a bit of the settings' 16 bits at +300
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    if (EngineOfMatch(ctx) == 0 || from == to)
        return Real(kOne);
    const uint32_t settings = Settings(ctx);
    if (from == kNone)
        return Real(kOne);
    const uint32_t entry = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), from);
    if (entry == 0)
        return Real(kOne);
    if ((Load16(settings + 300) & kFriendlyFire) == 0 && to != kNone)
        // Are the two on different sides? The rules of the game say so
        if (!True(Call(ctx, base, game_engine_teams_are_enemies, Load32(entry + 312), Load32(Player(ctx, to) + 312))))
            return Real(kZero);
    Call(ctx, base, player_traits_get_damage, entry + 728);
    return ctx.f1.f64;
})

// Chooses which message about the round a player gets in the middle of the screen.
//   In:  r3 player
//   Out: r3 = its number, or -1: 2 the player will come back in so many seconds, 3 waits, 4 can't come back, 5 to 7 how the player stands (26 to
//        28 if no points are needed to win), 8 to 11 how the round ended, 18 the round is about to end, 19 the game has just begun; or what the
//        rules of this kind of game say
// (name unconfirmed)
H3_REPLACE_INT(8220AC98, player_choose_round_message, {
    constexpr uint32_t kGetMessage = 224, kSecondsLeft = 63884, kRoundBegan = 57612, kIsWaiting = 0x1000;
    enum : uint32_t { kLeads, kTied, kLost, kBehind };
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t mayReplace = frame.Address(0), standing = frame.Address(4);
    Store8(mayReplace, 0);
    // The rules of this kind of game come first
    const uint32_t message = CallMethod(ctx, base, EngineOfMatch(ctx), kGetMessage, player, mayReplace);
    if (Load8(mayReplace) == 0 && message != kNone)
        return message;
    // The round is over: how did it end for this player?
    if (Load8(TlsSlot(ctx, kGame) + kDecidesHere) != 0)
    {
        Call(ctx, base, player_get_lead, player, standing);
        switch (Load32(standing))
        {
        case kLeads: return 8u;
        case kTied: return 10u;
        case kLost: return 11u;
        case kBehind: return 9u;
        default: return message;
        }
    }

    const uint32_t round = TlsSlot(ctx, tls::kGameEngineGlobals), entry = Player(ctx, player);
    const int32_t secondsLeft = Short(round + kSecondsLeft);
    if (Load32(entry + 40) == kNone)
    {
        // The player has no character now
        if (True(Call(ctx, base, player_has_no_lives, player)))
            return 4u;
        if ((Load32(entry + 4) & kIsWaiting) != 0)
            return 3u;
        return int32_t(Load32(entry + 632)) >= 0 ? 2u : message;
    }
    const uint32_t time = TlsSlot(ctx, kGameTime);
    // In the first three seconds the game says what it is about
    const int32_t since = int32_t(Load32(time + 12) - Load32(round + kRoundBegan));
    if (std::max(since, 0) < Short(time + 4) * 3)
        return 19u;
    if (secondsLeft > 0 && secondsLeft < 5)
        return 18u;
    if (secondsLeft < -1)
        return 18u;
    if (message != kNone)
        return message;

    // How the player stands. Without a number of points to win there are other texts, 21 numbers further on
    const uint32_t withoutPoints = int32_t(Call(ctx, base, game_engine_get_points_to_win)) <= 0 ? 21 : 0;
    Call(ctx, base, player_get_lead, player, standing);
    switch (Load32(standing))
    {
    case kLeads: return 5 + withoutPoints;
    case kTied: return 7 + withoutPoints;
    case kBehind: return 6 + withoutPoints;
    default: return message;
    }
})

// Is a thing so low that it has fallen out of the level? Only a few levels have such a height.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220C6A8, object_is_below_level, {
    constexpr uint32_t kWeaponsAndEquipment = 0x0C;
    const uint32_t object = ctx.r3.u32, scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1484)) <= 0)
        return 0u;
    const uint32_t level = Load32(scenario + 1488);
    // A height of 0 means that none was set
    if (Real(level + 8) == Real(kZero))
        return 0u;
    GuestFrame frame(ctx, base, 48);
    const uint32_t place = frame.Address(0), data = Data(ctx, object);
    // Weapons and equipment can be in somebody's hands: then the head of who holds them counts
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kWeaponsAndEquipment) == 0)
        Call(ctx, base, object_get_origin, object, place);
    else if (Load8(data + 353) != 0)
        Call(ctx, base, object_get_head_position, Load32(data + 364), place);  // somebody holds it: their head counts
    else
        Copy(place, data + 32, 12);
    return Real(place + 8) < Real(level + 8) ? 1u : 0u;
})
namespace
{

    // Both switches that show things for people who work on the game
    bool ShowsWorkData() { return Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0; }

    // Asks the console how much memory is left, and keeps that for people who work on the game
    void KeepFreeMemory(PPCContext& ctx, uint8_t* base, uint32_t answer)
    {
        constexpr uint32_t kAnswerBytes = 32;
        for (uint32_t i = 0; i < kAnswerBytes; i += 8)
            Store64(answer + i, 0);
        Store32(answer, kAnswerBytes);
        Call(ctx, base, GlobalMemoryStatus, answer);
        Store32(kMemoryLeft, Load32(answer + 12));
    }
}

// Draws a whole picture that isn't the game itself, such as the one while a level is loaded.
//   In:  r3 which one, 0 to 5 (4 and 5 are drawn in another way); r4 a number for it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220D230, whole_screen_draw, {
    constexpr uint32_t kColors = 0x82035AE0, kSizes = 0x827C5D7C, kFunctions = 0x8203E0CC;  // 36 and 4 bytes for each
    const uint32_t which = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 832 - 80);
    const uint32_t chip = Call(ctx, base, graphics_chip_take), drawing = frame.Address(16);
    Store32(drawing, kFunctions);
    Store32(kDrawingDepth, kNone);  // nothing else is drawn meanwhile
    Call(ctx, base, window_view_set_up, drawing);
    h3::native::render::PushView(ctx, base, drawing);

    // Fill it with its color, then what is in it: {number, two more colors, size}
    const uint32_t colors = kColors + which * 36, picture = frame.Address(0);
    Call(ctx, base, window_clear, colors);
    Store32(picture, number);
    Store32(picture + 4, colors + 12);
    Store32(picture + 8, colors + 24);
    StoreFloat(picture + 12, Real(kSizes + which * 4));
    if (which == 4 || which == 5)
        Call(ctx, base, screen_text_draw_or_measure, picture, 1u);
    if (which == 1)
    {
        Call(ctx, base, window_draw_menus);
        if (ShowsWorkData())
        {
            Call(ctx, base, video_update);
            Call(ctx, base, movie_draw);
        }
    }
    h3::native::render::PopView(ctx, base);
    return Call(ctx, base, graphics_chip_release, chip);
})

// Draws a text on a screen that is otherwise of one color, for example when the game can't go on.
//   In:  r3 text
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220D3D8, message_screen_draw, {
    constexpr uint32_t kFunctions = 0x8203E0CC, kListEnd = 0x82040D9C, kLockEnd = 0x820010B0, kFont = 3, kCentered = 2;
    constexpr uint32_t kWhite = 0x8203AC90, kSolid = 0x8203ACB0;  // colors {how solid, red, green, blue}
    constexpr uint32_t kBackRed = 0x82058AA4, kBackBlue = 0x82058AA0, kTextRed = 0x82058A9C, kTextGreen = 0x82058A98, kTextBlue = 0x82058A94;
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 2944 - 80);
    const uint32_t drawing = frame.Address(48), color = frame.Address(0), textColor = frame.Address(32);
    Store32(drawing, kFunctions);
    Call(ctx, base, window_view_set_up, drawing);
    h3::native::render::PushView(ctx, base, drawing);
    // Fill all of it with a dark blue
    StoreFloat(color, Real(kBackRed));
    StoreFloat(color + 4, Real(0x8203AA44));
    StoreFloat(color + 8, Real(kBackBlue));
    Call(ctx, base, window_clear, color);

    // What draws the text: {its functions, .., +8 font's number, +12 font, .., +20 how it stands, ..}
    const uint32_t list = frame.Address(720), lock = frame.Address(16);
    Call(ctx, base, render_object_list_constructor, list);
    Call(ctx, base, font_lock_holder_create, lock);
    // Font 3, in the middle, with two colors: white, and one that is nearly black
    Store32(list + 8, kFont);
    Copy(color, kWhite, 16);
    Copy(textColor, kSolid, 16);
    for (uint32_t i = 1; i < 4; ++i)
        StoreFloat(color + i * 4, Real(kOne));
    StoreFloat(textColor + 4, Real(kTextRed));
    StoreFloat(textColor + 8, Real(kTextGreen));
    StoreFloat(textColor + 12, Real(kTextBlue));
    Store32(list + 12, Call(ctx, base, font_get, kFont));
    Store32(list + 20, kCentered);
    Call(ctx, base, color_argb_set_clamped, list, color, 1u);
    Call(ctx, base, render_set_color, list, textColor);

    // Where: {top, left, bottom, right}, by the kind of television. All 200 lines further down
    const uint32_t area = frame.Address(0);
    uint32_t top = 36;
    const auto Area = [&](uint32_t left, uint32_t bottom, uint32_t right) {
        Store16(area + 2, left);
        Store16(area + 6, right);
        Store16(area + 4, bottom);
    };
    if (Load32(Call(ctx, base, video_mode_get) + 12) != 0)
    {
        Call(ctx, base, screen_get_sure_area, area);
        top = Load16(area);
    }
    else if (Load32(Call(ctx, base, video_mode_get) + 16) != 0)
    {
        top = 24;
        Area(32, 456, 608);
    }
    else
        Area(48, 444, 592);
    Store16(area, top + 200);
    Call(ctx, base, scissor_set_rectangle, list, area);
    Call(ctx, base, text_draw_all, list, lock, text);

    // Let go of the font, and of the drawing
    Store32(lock, kLockEnd);
    Call(ctx, base, font_lock_release, lock + 4);
    Store32(list, kListEnd);
    h3::native::render::PopView(ctx, base);
    return ctx.r3.u32;
})

// Draws a picture of the game: finds out who looks from where, has the graphics chip move everything small (particles, beams, water), draws
// each player's part of the screen, and then the menus and captions over all of them.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220D7C0, game_draw_picture, {
    constexpr uint32_t kViewBytes = 10720, kIsLast = 10704;
    constexpr uint32_t kThreadsSet = 216, kVertexThreads = 112, kPixelThreads = 16, kThreadsKind = 4;
    constexpr uint32_t kPictureTime = 0x828C4828;
    constexpr uint32_t kWantsCommands = 0x8272CD36;
    constexpr uint32_t kText = 0, kTextBytes = 32;
    GuestFrame frame(ctx, base, 1024 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // From now on only this thread talks to the graphics chip
    const uint32_t chip = Call(ctx, base, graphics_chip_take);
    if (const uint32_t loads = TlsSlot(ctx, tls::kCinematics); loads == 0 || Load8(loads + 5) == 0)
        Call(ctx, base, cameras_take_newest_directions);
    Call(ctx, base, loading_screen_update_for_join);

    // How many views, and how the screen is split
    const uint32_t split = frame.Address(0);
    Call(ctx, base, screen_get_split, split);
    const uint32_t count = Load32(split), how = Load32(split + 4);
    Call(ctx, base, threads_carry_out_requests);
    Call(ctx, base, renderer_begin_picture);
    // With this switch the commands of the picture get a mark at the beginning, to see how far the chip is
    const uint32_t wantsCommands = Load8(kWantsCommands);
    Store8(kWantsCommands + 1, wantsCommands);
    if (wantsCommands != 0)
    {
        Store32(kFrameFence, Call(ctx, base, device_begin_command_list, Load32(kDevice)));
        Store8(kFrameHasFence, 1);
    }
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        // Views without a player show what the first camera sees
        const bool hasPlayer = True(Call(ctx, base, output_user_listener_iterator_next, split));
        const uint32_t user = hasPlayer ? Load32(split + 12) : 0;
        const uint32_t camera = hasPlayer ? Load32(split + 16) : TlsSlot(ctx, tls::kObservers) + kView;
        Call(ctx, base, player_view_prepare, kPlayerViews + i * kViewBytes, i, count, how, user, camera);
    }
    Call(ctx, base, visible_lists_clear);

    // Everything small moves on by the time since the last picture; the chip does that
    const auto Seconds = [&] { return Real(TlsSlot(ctx, tls::kRenderTiming) + 12); };
    ctx.f1.f64 = Seconds();
    Call(ctx, base, effects_update_for_picture);
    const double seconds = Seconds();
    // The chip shares its threads in another way while it moves things
    if (Load32(kWaterMovedSince + kThreadsSet) != kThreadsKind)
    {
        Store32(kShaderThreads, kVertexThreads);
        Store32(kShaderThreads + 4, kPixelThreads);
        Call(ctx, base, device_set_shader_threads, Load32(kDevice), 0u, kVertexThreads, kPixelThreads);
        Store32(kWaterMovedSince + kThreadsSet, kThreadsKind);
    }
    ctx.f1.f64 = seconds;
    Call(ctx, base, beams_update_on_chip);
    Call(ctx, base, contrails_send_new_to_chip);
    ctx.f1.f64 = seconds;
    Call(ctx, base, contrails_update_on_chip);
    ctx.f1.f64 = seconds;
    Call(ctx, base, light_volumes_update_on_chip);
    Call(ctx, base, particles_send_new_to_chip);
    ctx.f1.f64 = seconds;
    Call(ctx, base, particles_update_on_chip);

    // How much it rains, or the like, switches two things on: above one bound both, below another none
    constexpr uint32_t kAmount = 0x828368D4, kMuch = 0x82000960, kLittle = 0x820340AC, kSwitches = 0x8272CD4A;
    const double amount = Real(kAmount);
    const bool isMuch = amount > Real(kMuch), isLittle = !isMuch && amount < Real(kLittle);
    Store8(kSwitches, isMuch ? 1 : 0);
    Store8(kSwitches + 1, isLittle ? 0 : 1);

    // Water: ripples go on for 300 ticks (5 seconds) after the last new one
    constexpr uint32_t kLeastTime = 0x82033B94, kMostRipples = 128, kGoOn = 300;
    if (Load8(kWaterHasRipples) != 0)
    {
        uint32_t ripples = 0;
        if (!(Seconds() < Real(kLeastTime)))
            for (const uint32_t list = TlsSlot(ctx, tls::kRipples) + 36; ripples < kMostRipples && Load32(list + ripples * 40) != kNone;)
                ++ripples;
        // When the last ripple was made
        uint32_t last = Load32(kWaterMovedSince);
        if (ripples != 0)
        {
            last = Load32(TlsSlot(ctx, kGameTime) + 12);
            Store32(kWaterMovedSince, last);
        }
        if (last != kNone && int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - last) < int32_t(kGoOn))
        {
            Call(ctx, base, text_print_list, frame.Address(kText), kTextBytes, 0x8203E0B4u);
            Call(ctx, base, water_ripples_add, ripples);
            Call(ctx, base, water_ripples_update);
        }
    }

    Store8(kNeedsColorPicture, 1);
    StoreFloat(kPictureTime, Seconds());
    if (Load8(kLoadingPicture) == 0)
    {
        // Each player's view
        constexpr uint32_t kSettings = 0x830F5D30;
        // The settings for this picture
        Call(ctx, base, hidden_tests_check_settings);
        Call(ctx, base, detail_settings_choose);
        Call(ctx, base, memory_copy, kRenderSettings, kSettings, 56u);
        Call(ctx, base, video_mode_get);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            Call(ctx, base, text_print_list, frame.Address(kText), kTextBytes, 0x82000E60u, i);
            const uint32_t view = kPlayerViews + i * kViewBytes;
            StoreFloat(kPictureNoise, Real(kZero));
            StoreFloat(kPictureNoise + 4, Real(kZero));
            StoreFloat(kPictureNoise + 8, Real(kOne));
            StoreFloat(kPictureNoise + 12, Real(kOne));
            Store8(view + kIsLast, i == count - 1 ? 1 : 0);
            Call(ctx, base, view_draw_whole, view, i);
        }

        // Over them: the lines between the views, the menus, the captions
        const uint32_t menus = frame.Address(144);
        Store32(menus, 0x82000E70);
        Store8(menus + 660, 0);
        Call(ctx, base, menu_view_begin, menus, 0u, 1u);
        h3::native::render::PushView(ctx, base, menus);
        if (int32_t(count) > 1)
            for (uint32_t i = 0; i < count; ++i)
                Call(ctx, base, picture_draw_whole_view, kPlayerViews + i * kViewBytes);
        Call(ctx, base, device_set_high_precision_blend_0, Load32(kDevice), 1u);
        Call(ctx, base, device_set_high_precision_blend_1, Load32(kDevice), 1u);
        Call(ctx, base, device_set_high_precision_blend_2, Load32(kDevice), 1u);
        Call(ctx, base, device_set_high_precision_blend_3, Load32(kDevice), 1u);
        if (ShowsWorkData())
            Call(ctx, base, movie_draw);
        Call(ctx, base, split_screen_draw_borders);
        Call(ctx, base, screen_draw_film_fade_and_camera_place);
        Call(ctx, base, screen_draw_scene_overlay, 1u, 1u);
        Call(ctx, base, view_draw_cover_picture, menus);
        Call(ctx, base, captions_draw);
        h3::native::render::PopView(ctx, base);
        Call(ctx, base, frame_begin, frame.Address(32), kPlayerViews, TlsSlot(ctx, tls::kRenderGameGlobals) + 228, count);
        Store8(kNeedsColorPicture, 0);
        Store8(kShaderThreads - 1, 0);
    }
    if (Load8(kLoadingPicture) != 0)
        Call(ctx, base, loading_ring_draw_next);
    return Call(ctx, base, graphics_chip_release, chip);
})

// Forgets a piece of memory that somebody else has got, and notes how much is left before and after.
//   In:  r3 its address
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220F4B8, memory_forget_piece, {
    const uint32_t piece = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160 - 80);
    // How much is left before
    KeepFreeMemory(ctx, base, frame.Address(0));
    const int32_t count = int32_t(Load32(kMoviePieceCount));
    for (int32_t i = 0; i < count; ++i)
        // Find it in the list of pieces, and empty its place
        if (Load32(kMoviePieces + uint32_t(i) * 4) == piece)
        {
            Store32(kMoviePieces + uint32_t(i) * 4, 0);
            break;
        }
    KeepFreeMemory(ctx, base, frame.Address(0));
    return ctx.r3.u32;
})

// A movie, such as the one before the main menu: unpacks its next picture into the buffer after the one that is shown.
//   In:  r3 movie {.., +44 what unpacks it {.., +8 pictures, +12 the picture where it is}, from +48 on its buffers: (byte for each) shall
//        it be shown?, .., +436 how many, +456 which one is shown, +504, +556 and on their addresses, .., +628 the picture that is due}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220F578, movie_unpack_next_picture, {
    constexpr uint32_t kIsShown = 360, kDropsNoPicture = 0x200, kAlwaysGoesOn = 1, kKeepsNoTime = 0x100;
    const uint32_t movie = ctx.r3.u32, buffers = movie + 48;
    GuestFrame frame(ctx, base, 128 - 80);
    // The one after the one that is shown; behind the last one the first
    const auto Next = [&] {
        const uint32_t next = Load32(buffers + 456) + 1;
        if (int32_t(next) >= int32_t(Load32(buffers + 436)))
            return 0u;
        return Load32(buffers + (next + 139) * 4) == 0 ? 0u : next;
    };
    const uint32_t next = Next();
    if (next == kNone || Load8(kMovieRuns + kIsShown + next) == 0)
        return ctx.r3.u32;
    if (Call(ctx, base, BinkWait, Load32(movie + 44)) != 0)
        return ctx.r3.u32;

    // The graphics chip may still be reading that buffer
    const uint32_t buffer = Next();
    if (Load32(buffers + (buffer + 139) * 4) != 0 && Load8(buffers + buffer * 216 + 216) != 0)
        Call(ctx, base, device_wait_for, Load32(buffers + buffer * 216 + 212));

    bool isNew = false, unpacks = true;
    if ((Load32(kMovieRuns + 32) & kDropsNoPicture) != 0)
    {
        const uint32_t unpacker = Load32(movie + 44), due = Load32(movie + 628);
        if (due >= Load32(unpacker + 12) + 1)
        {
            // Too late: go to the picture that is due
            Call(ctx, base, BinkGoto, unpacker, due - 1, 0u);
            isNew = true;
            unpacks = false;
        }
        else if (Load32(movie + 628) < Load32(Load32(movie + 44) + 12))
            unpacks = false;  // too early
    }
    if (unpacks)
    {
        Call(ctx, base, BinkDoFrame, Load32(movie + 44));
        // On to the next one, unless the last picture has come and it doesn't begin again
        const uint32_t unpacker = Load32(movie + 44);
        if ((Load32(kMovieRuns + 32) & kAlwaysGoesOn) != 0 || (unpacker != 0 && Load32(unpacker + 12) != Load32(unpacker + 8)))
            Call(ctx, base, BinkNextFrame, unpacker);
        isNew = true;
    }
    if (!isNew)
        return ctx.r3.u32;

    // (The original writes the picture from the processor's cache to the memory here; that needs nothing on other machines.)
    if ((Load32(kMovieRuns + 32) & kKeepsNoTime) == 0)
    {
        const uint32_t time = TlsSlot(ctx, tls::kBinkGameState);
        Store32(time, Load32(movie + 504));
        Store32(time + 4, Load32(Load32(movie + 44) + 12));
    }
    Store8(buffers + next, 0);
    return ctx.r3.u32;
})

// Does somebody press a button that skips a movie?
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220FF60, movie_skip_is_pressed, {
    constexpr uint32_t kOnlyOne = 0x400, kFirst = 10;
    static constexpr uint32_t kButtons[] = {10, 11, 12, 13, 14, 15, 0, 1, 6, 7};
    GuestFrame frame(ctx, base, 144 - 80);
    // Some movies can only be skipped with one button
    if ((Load32(kMovieRuns + 32) & kOnlyOne) != 0)
        return True(Call(ctx, base, controllers_button_is_pressed, kFirst)) ? 1u : 0u;
    // Otherwise with any of these ten
    for (const uint32_t button : kButtons)
        if (True(Call(ctx, base, controllers_button_is_pressed, button)))
            return 1u;
    return 0u;
})

// Turns a hit on a thing into the description that effects and sounds want.
//   In:  r3 hit; r4 where to put the description
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82216C80, hit_make_effect_description, {
    const uint32_t hit = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    Call(ctx, base, player_action_clear, out);
    Copy(out + 12, hit + 8, 8);
    Copy(out + 20, hit + 16, 8);
    Store16(out + 52, Load16(hit + 4));
    Store32(out + 8, Load32(hit));
    Copy(out + 54, hit + 32, 4);  // the material and more
    Store16(out + 58, Load16(hit + 36));
    Store16(out + 60, Load16(hit + 38));
    StoreFloat(out + 44, Real(hit + 24));
    StoreFloat(out + 48, Real(hit + 28));
    Copy(out + 64, hit + 40, 12);
    Store8(out + 28, Load8(hit + 88));
    Copy(out + 32, hit + 92, 8);
    Store16(out + 40, Load16(hit + 100));
    Copy(out + 76, hit + 52, 36);
    // Left over in r3: where the three numbers at +40 were copied from
    return hit + 40;
})

// Finds the special damage that a thing's definition names, for example for what happens when it is destroyed.
//   In:  r3 object
//   Out: r3 = tag, or 0
// (name unconfirmed)
H3_REPLACE_INT(822187F0, object_get_definition_extra, {
    constexpr uint32_t kUnits = 0x1003, kControls = 0x800, kMachines = 0x400;  // bits for the kinds of things
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), kind = ShiftBit(Load8(entry + 3)), data = Load32(entry + 12);
    // {how many, the first one}: only exactly one counts
    if ((kind & kUnits) != 0)
    {
        const uint32_t unit = TagData(Load32(data));
        if (Load32(unit + 256) == 1)
            return Load32(unit + 260);
        const uint32_t actor = Load32(data + 364);
        if (actor == kNone)
            return 0u;
        // Not there: what the one who moves it is, or what that is made from
        uint32_t character = Load32(TlsElement(ctx, kActors, actor, 2700) + 92);
        while (character != kNone)
        {
            const uint32_t definition = TagData(character);
            if (Load32(definition + 444) == 1)
                return Load32(definition + 448);
            character = Load32(definition + 16);
        }
        return 0u;
    }
    if ((kind & (kControls | kMachines)) == 0)
        return 0u;
    const uint32_t extra = TagData(Load32(data)) + ((kind & kControls) != 0 ? 484 : 252);
    return Load32(extra) == 1 ? Load32(extra + 4) : 0u;
})

// Which kind of picture belongs to a button or a text's special letter?
//   In:  r3 (byte) its number: bits 0 and 1 which part, the others which one
//   Out: r3 = 0 to 6, or -1
// (name unconfirmed)
H3_REPLACE_INT(82218940, special_letter_get_kind, {
    constexpr uint32_t kGroups = 0x82033FB0, kLastWithGroup = 60, kFirstSpecial = 39, kSpecials = 0x1F4AF;  // the last one: a bit for each
    const uint32_t letter = ctx.r3.u32 & 0xFF, number = letter >> 2;
    const uint32_t group = number <= kLastWithGroup ? Load32(kGroups + number * 4) : 0;
    switch (letter & 3)
    {
    case 0: return group == 3 ? 2u : kNone;
    case 1: return 1u;
    case 2: return number == 7 ? 6u : group == 4 ? 0u : group == 3 ? 3u : kNone;
    default:
        return number - kFirstSpecial <= 16 && (kSpecials >> (number - kFirstSpecial) & 1) != 0 ? 4u : kNone;
    }
})

// How much something counts after a time, by a list of the level: the first entry whose time isn't over yet.
//   In:  r3 ticks; r4 where to put that entry's time, or 0; it becomes -1 if there is none
//   Out: f1 = the value, 1 without such a list; r3 as it came
// (name unconfirmed)
H3_REPLACE_FLOAT(82218A58, level_get_value_for_time, {
    constexpr uint32_t kMinusOne = 0x82032938, kToMinutes = 0x820586BC;
    const uint32_t ticks = ctx.r3.u32, timeAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
    // The time in minutes
    const double time = Single(Single(secondsPerTick * ToReal(ticks)) * Real(kToMinutes));
    if (timeAt != 0)
        StoreFloat(timeAt, Real(kMinusOne));
    const uint32_t scenario = Load32(kScenario);
    // Does this level have such a list at all? {how many, +4 entries of 8 bytes: until when, the value}
    if (Load32(scenario + 1904) == 0 || Load16(TlsSlot(ctx, kGame) + 334) != 0)
        return Real(kOne);
    const uint32_t list = Load32(scenario + 1908);
    if (list == 0)
        return Real(kOne);
    const int32_t count = int32_t(Load32(list));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = Load32(list + 4) + uint32_t(i) * 8;
        // This entry's time is over already
        if (!(Real(entry) > time))
            continue;
        const double value = Real(entry + 4);
        if (timeAt != 0)
            StoreFloat(timeAt, Real(entry));
        return value;
    }
    return Real(kOne);
})
