// What each player at this console looks at: the camera (behind the character, through its eyes, or around somebody else), the display with
// its symbols, the menus, and the sounds.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);
PPC_EXTERN_FUNC(__imp__KeRaiseIrqlToDpcLevel);
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp__KfLowerIrql);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084AF0, game_is_interrupted);
H3_GAME_FUNCTION(82084D28, loading_update);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B1E0, controller_update_look_setting);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208B370, controller_get_output_user);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(8208B4F8, game_end_should_start);
H3_GAME_FUNCTION(8208B8E8, screen_close_current);
H3_GAME_FUNCTION(8208C860, event_manager_get_input);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8208E208, user_plays_own_music);
H3_GAME_FUNCTION(820993F0, player_get_look_direction);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A3C8, unit_is_seen_in_third_person);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C570, player_find_looked_at);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A08C0, player_is_forge_monitor);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820FB3F8, game_audibility_lookup_new);
H3_GAME_FUNCTION(820FC278, user_next_with_player);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82101518, used_list_begin_round);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(8212A658, controller_is_taken);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(8212ABB8, menu_close_for_controller);
H3_GAME_FUNCTION(8212AC98, director_update_camera);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(8212B9D0, unit_get_zoomed_field_of_view);
H3_GAME_FUNCTION(8212BC50, hud_intro_scale_get);
H3_GAME_FUNCTION(8212DB38, chud_state_collect);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(8212F628, player_has_shields);
H3_GAME_FUNCTION(8212FD70, weapon_get_display_values);
H3_GAME_FUNCTION(821301A8, target_takes_plasma_tracking);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(82130D90, slots_in_use_count);
H3_GAME_FUNCTION(82131118, chud_update_values);
H3_GAME_FUNCTION(82131D00, chud_choose_sounds);
H3_GAME_FUNCTION(82132060, player_profile_hash);
H3_GAME_FUNCTION(821321A8, player_hit_marks_update);
H3_GAME_FUNCTION(82132640, chud_marks_update);
H3_GAME_FUNCTION(82132CD0, chud_marks_add_places);
H3_GAME_FUNCTION(82132DE8, chud_update_friend_marks);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(82133368, chud_marks_find_in_middle);
H3_GAME_FUNCTION(82133470, motion_tracker_update_rules);
H3_GAME_FUNCTION(82133660, motion_tracker_update_objects);
H3_GAME_FUNCTION(82133AE8, motion_sensor_update);
H3_GAME_FUNCTION(821349A8, chud_messages_update);
H3_GAME_FUNCTION(82134F08, display_lines_update);
H3_GAME_FUNCTION(82135258, fading_texts_update);
H3_GAME_FUNCTION(82135490, chud_sign_update);
H3_GAME_FUNCTION(82135740, hud_widget_get_activity);
H3_GAME_FUNCTION(82135FE8, hud_widget_choose_state);
H3_GAME_FUNCTION(82136268, hud_part_get_tag_of_state);
H3_GAME_FUNCTION(82136338, chud_widget_scale_animation);
H3_GAME_FUNCTION(82136D30, player_get_descriptor_value);
H3_GAME_FUNCTION(82137BD8, decoder_get_status);
H3_GAME_FUNCTION(82137D18, decoded_sound_submit_buffer);
H3_GAME_FUNCTION(82137F40, sound_classes_update);
H3_GAME_FUNCTION(82139578, sound_note_free_channels);
H3_GAME_FUNCTION(82139698, sound_class_gains_update);
H3_GAME_FUNCTION(8213A0E0, looping_sounds_update);
H3_GAME_FUNCTION(8213E350, decoded_sounds_feed_all);
H3_GAME_FUNCTION(8213E3B0, file_piece_request);
H3_GAME_FUNCTION(8213E550, voice_submit_buffer);
H3_GAME_FUNCTION(8213EC40, voice_begin);
H3_GAME_FUNCTION(8213EF48, voice_end_of_buffers);
H3_GAME_FUNCTION(8213EFB0, sound_engine_work);
H3_GAME_FUNCTION(8213F6C0, disc_requests_stop);
H3_GAME_FUNCTION(821A2A70, voices_stop_or_restart_all);
H3_GAME_FUNCTION(821A36B8, fading_values_update);
H3_GAME_FUNCTION(821A39E8, world_sound_fade_update);
H3_GAME_FUNCTION(821A41C0, listeners_update);
H3_GAME_FUNCTION(821A4888, sounds_update_playing);
H3_GAME_FUNCTION(821A4C08, sounds_update_channels);
H3_GAME_FUNCTION(821A5B28, sound_channels_advance_all);
H3_GAME_FUNCTION(821A5B98, sound_places_collect);
H3_GAME_FUNCTION(821A5FC0, sounds_update_voices);
H3_GAME_FUNCTION(821A6698, sound_channel_set_place);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821FAD80, sound_messages_receive);
H3_GAME_FUNCTION(821FB3D0, ear_find_sounds_in_rooms);
H3_GAME_FUNCTION(82201588, director_camera_is_free);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(82201C60, director_choose_player);
H3_GAME_FUNCTION(822020D8, sign_in_window_update);
H3_GAME_FUNCTION(82202308, director_find_next_player);
H3_GAME_FUNCTION(822026E8, camera_wish_from_object);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82209018, player_get_follow_target);
H3_GAME_FUNCTION(82209EF0, player_has_no_lives);
H3_GAME_FUNCTION(8220A6C0, players_update_wait_fade);
H3_GAME_FUNCTION(82223098, player_may_be_booted);
H3_GAME_FUNCTION(82293350, camera_choose_for_dead_player);
H3_GAME_FUNCTION(8234BC18, weapon_trigger_get_charge_fraction);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(82351120, weapon_get_recent_target);
H3_GAME_FUNCTION(823511E8, weapon_has_autofire_charge_trigger);
H3_GAME_FUNCTION(82351268, weapon_get_age);
H3_GAME_FUNCTION(82471440, player_display_reset);
H3_GAME_FUNCTION(82472968, tag_get_block_element_pair);
H3_GAME_FUNCTION(82472A10, object_update_attached_sounds);
H3_GAME_FUNCTION(8247AFF0, chud_update_hints);
H3_GAME_FUNCTION(8247BA48, user_find_signed_in);
H3_GAME_FUNCTION(82482628, online_request_get_next);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(82483240, screen_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82486578, screen_get_window);
H3_GAME_FUNCTION(82491048, pause_menu_open);
H3_GAME_FUNCTION(82491AF8, menu_text_get_height);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F5C0, SetEvent);
H3_GAME_FUNCTION(826C01C0, sound_voice_submit_packet);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace vars = h3::native::vars;  // the names that it needs are taken one by one
    using vars::kAudioLock, vars::kButtonSettings, vars::kCameraFovScale, vars::kConsoleUsers, vars::kDisplaySettings, vars::kEngineLock,
        vars::kFilmSpeed, vars::kFilmStates, vars::kFilmTick, vars::kGameEngines, vars::kGameGlobalsTag, vars::kInputState, vars::kLastBetrayal,
        vars::kLocks, vars::kMenus, vars::kNewestDirections, vars::kResourceStore, vars::kScenario, vars::kScenarioTagNumber,
        vars::kSoundChannels, vars::kSoundImpulses, vars::kSoundPieces, vars::kSoundSystem, vars::kSoundVoices, vars::kTagAddresses,
        vars::kWatchedPlayers, vars::kZoneSet;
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

    namespace atomics = h3::native::cseries::atomics;

    constexpr uint32_t kObserverBytes = 968, kDirectorBytes = 352;  // slots; sizes
    constexpr uint32_t kMainMenu = 3, kUserCount = 4;  // a kind of game

    // What a user at this console (0 to 3) plays with; kNone without a user
    uint32_t UserPlayer(const PPCContext& ctx, uint32_t user) { return user == kNone
        ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + 4 * user); }
    uint32_t UserUnit(const PPCContext& ctx, uint32_t user) { return user == kNone
        ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 200 + 4 * user); }

    // The first user with a player, or kNone
    uint32_t FirstUser(const PPCContext& ctx)
    {
        for (uint32_t user = 0; user < kUserCount; ++user)
            if (UserPlayer(ctx, user) != kNone)
                return user;
        return kNone;
    }

    // Is a level running now?
    bool IsPlaying(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // The handle of the next element in use of one of the game's tables, or kNone
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        if (index == kNone)
            return kNone;
        return uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * index)) << 16 | index;
    }

    // Calls one of the functions of a camera {its functions, +4 whom it shows, +8 bits, +12 for how many ticks, ..}
    enum { kGetKind = 0, kUpdate = 8, kGetTarget = 12, kSetTarget = 16, kSetPlace = 24 };
    template <typename... Args>
    uint32_t CallCamera(PPCContext& ctx, uint8_t* base, uint32_t camera, uint32_t function, Args... args)
    {
        return CallMethod(ctx, base, camera, function, args...);
    }

    // Keeps a number between two others; one that isn't a number becomes the smaller one
    double Clamp(double value, double low, double high)
    {
        if (!(value > low))
            return low;
        return value < high ? value : high;
    }
}

// Does something else than the game get what a player does with the controller now, such as a menu?
//   In:  r3 which controller
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8212A658, controller_is_taken, {
    constexpr uint32_t kPageList = 4, kLetsThrough = 188;
    const uint32_t input = Call(ctx, base, event_manager_get_input, kMenus, ctx.r3.u32, 0u);
    const uint32_t page = Call(ctx, base, slot_list_find_last, kMenus, kPageList, menu::kStartMenu);
    const bool isBlocked = page != 0 && !True(CallMethod(ctx, base, page, kLetsThrough));
    // Three kinds of input don't count
    const uint32_t kind = input != 0 ? Load32(input + 64) : 0;
    const bool isForMenu = input != 0 && kind != menu::kObserverCameraListScreen && kind != menu::kObserverCameraListSplitscreen
        && kind != menu::kSavedFilmControlPad;
    const uint32_t isInterrupted = Call(ctx, base, game_is_interrupted) & 0xFF;
    return isInterrupted | (isBlocked ? 1u : 0u) | (isForMenu ? 1u : 0u);
})

// Decides in every tick what the camera of a player shows: the view through the eyes of the character, from behind in a vehicle, or, when
// the player has no character, somebody who can be watched.
//   In:  r3 the director {.., +4 its camera, +8 .., +116 a distance, +124 a place, .., +316 seconds, +320 user}; f1 how much time has
//        passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212A728, director_update, {
    enum { kBehind = 0, kAround = 1, kThroughEyes = 3, kAtDead = 4 };
    constexpr uint32_t kHasView = 1u << 0 | 1u << 1 | 1u << 12;  // slot; bipeds, vehicles, giants
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t director = ctx.r3.u32, camera = director + 4, user = Load32(director + 320);
    const double passed = ctx.f1.f64;
    GuestFrame frame(ctx, base, 160 - 80);
    const uint32_t place = frame.Address(0);
    const auto SetCamera = [&](uint32_t kind, double seconds) {
        ctx.f1.f64 = seconds;
        return True(Call(ctx, base, director_set_camera, director, kind, 0u, 0u));
    };

    const uint32_t player = UserPlayer(ctx, user), unit = UserUnit(ctx, user);
    // The player has no character: shows somebody else
    const auto ShowOther = [&] {
        // Stay with whom the camera shows, as long as they exist
        uint32_t target = CallCamera(ctx, base, camera, kGetTarget);
        bool isGone = target == kNone;
        if (!isGone)
        {
            Call(ctx, base, object_get_root_location, target, place);
            isGone = Load8(place) == 0xFF;
        }
        // The one who was watched is gone: look for another player of the own team who is alive
        if (isGone)
        {
            Call(ctx, base, director_find_next_player, player, kNone, kNone, 1u, 1u, 1u, 0u, place);
            target = Load32(place);
            CallCamera(ctx, base, camera, kSetTarget, target);
            Store32(camera + 12, 5);
            Store32(camera + 8, Load32(camera + 8) | 1);
        }
        // Only characters, vehicles and giants can be watched
        const uint32_t entry = target != kNone ? ObjectEntry(ctx, target) : 0;
        if (target == kNone || (ShiftBit(uint32_t(Load8(entry + 3))) & kHasView) == 0)
        {
            SetCamera(kAtDead, Real(kZero));
            return;
        }
        // It is dead: first the camera that looks at the body
        const bool isDead = Load32(Load32(entry + 12) + 908) != kNone;
        const uint32_t kind = isDead ? Call(ctx, base, camera_choose_for_dead_player, target, user) : uint32_t(kAround);
        if (!SetCamera(kind, Real(kZero)))
            return;
        CallCamera(ctx, base, camera, kSetTarget, target);
        CallCamera(ctx, base, camera, kSetPlace, director + 124);
        if (kind == kAround)
        {
            // Begin as far away as before
            const double distance = Real(director + 116);
            Store8(camera + 34, 1);
            StoreFloat(camera + 24, distance);
        }
    };
    // The player has a character: through its eyes, or from behind when it is seen from outside
    const auto ShowOwn = [&](uint32_t unit) {
        const uint32_t isOutside = Call(ctx, base, unit_is_seen_in_third_person, unit, place);
        Call(ctx, base, observer_set_player, director, player);
        // Another character than the camera has: tell it, and jump there without a flight
        const bool isNew = CallCamera(ctx, base, camera, kGetTarget) != unit;
        if (isNew)
            CallCamera(ctx, base, camera, kSetTarget, unit);
        if (isOutside == 0)
            SetCamera(kThroughEyes, Real(isNew ? kZero : kCameraFovScale + 140));
        else
            SetCamera(kBehind, Real(isNew ? kZero : kCameraFovScale + 136));
        Call(ctx, base, menu_close_for_controller, director);
    };

    if (player != kNone)
        Call(ctx, base, player_is_forge_monitor, player, 0u, 0u);
    // A script that has taken over the cameras, and the main menu, choose the camera themselves
    if (Load8(TlsSlot(ctx, tls::kDirectorScripting)) == 0 && Load32(TlsSlot(ctx, kGame) + 16) != kMainMenu)
    {
        if (unit != kNone)
            ShowOwn(unit);
        else
        {
            ShowOther();
            Call(ctx, base, director_choose_player, director);
            Call(ctx, base, sign_in_window_update, director);
        }
    }
    // Then the chosen camera moves on by the time that has passed
    ctx.f1.f64 = passed;
    return Call(ctx, base, director_update_camera, director);
})

// Gives how a player's view is drawn now, for those parts of the game that need to know whether it is the character's own.
//   In:  r3 the director (see above)
//   Out: r3 = the kind of the camera; 1 instead of 0 while it is still on its way; 3 in a film or when no level is running
// (name unconfirmed)
H3_REPLACE_INT(8212AB00, director_get_view_kind, {
    const uint32_t director = ctx.r3.u32;
    // No level is running
    if (!IsPlaying(ctx))
        return 3u;
    uint32_t kind = CallCamera(ctx, base, director + 4, 4);
    // The camera still flies to the eyes: the character's own hands and weapon aren't drawn yet
    if (kind == 0 && Real(director + 316) > Real(kZero))
        kind = 1;
    return Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu ? 3u : kind;
})

// Lets a player's camera work out what it wants to show, and hands that to the "observer", which moves the view there smoothly.
//   In:  r3 the director {.., +4 its camera, .., +80 what it wants (236 bytes), +316 for how many seconds the view still moves, +320
//        user, +324 whom it watches in a film}; f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212AC98, director_update_camera, {
    enum { kIsGood = 1, kStartsAnew = 8, kThroughEyes = 64 };  // bits of the wish
    constexpr uint32_t kWishBytes = 236, kShort = 0x8203385C, kEyes = 3;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t director = ctx.r3.u32, camera = director + 4, wish = director + 80;
    const double passed = ctx.f1.f64, zero = Real(kZero);
    GuestFrame frame(ctx, base, 368 - 80);
    const uint32_t fresh = frame.Address(0);
    Call(ctx, base, memory_fill, fresh, 0u, kWishBytes);
    CallCamera(ctx, base, camera, kGetTarget);
    ctx.f1.f64 = passed;
    CallCamera(ctx, base, camera, kUpdate, Load32(director + 320), 0u, fresh);

    // A new target counts at once for some ticks
    if ((Load32(camera + 8) & 1) != 0)
    {
        StoreFloat(fresh + 148, zero);
        Store32(camera + 12, Load32(camera + 12) - 1);
        if (Load32(camera + 12) == 0)
            Store32(camera + 8, Load32(camera + 8) & ~1u);
    }

    // Tell the game whose view this is
    if (Load32(director + 324) == kNone)
    {
        const uint32_t followed = Load32(kWatchedPlayers + 4 * Load32(director + 320));
        if (followed != kNone)
        {
            const uint32_t player = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), followed);
            if (player != 0 && (Load32(player + 4) & 2) == 0)
                Call(ctx, base, observer_set_player, director, followed);
        }
    }
    if (Load32(director + 324) == kNone)
        Call(ctx, base, observer_set_player, director, UserPlayer(ctx, Load32(director + 320)));

    if ((Load32(fresh) & kIsGood) != 0)
    {
        if (Real(director + 316) > zero)
        {
            // The view is still on its way
            if (CallCamera(ctx, base, camera, kGetKind) == kEyes && Real(director + 316) < Real(kShort))
            {
                // Nearly there: the rest goes at once
                StoreFloat(director + 316, zero);
                StoreFloat(fresh + 192, zero);
                StoreFloat(fresh + 204, zero);
                Store8(fresh + 184, 3);
                Store8(fresh + 187, 3);
            }
            else
            {
                const double left = Single(Real(director + 316) - passed);
                if (!(Real(fresh + 148) > left))
                    StoreFloat(fresh + 148, left);
                if (CallCamera(ctx, base, camera, kGetKind) == kEyes)
                    Store32(fresh, Load32(fresh) | kThroughEyes);
            }
            const double left = Single(Real(director + 316) - passed);
            StoreFloat(director + 316, left < zero ? zero : left);
        }
        if (True(Call(ctx, base, game_is_playback)))
        {
            // A film can run faster or slower, and so do the things in it
            const double speed = Real(kFilmSpeed);
            for (uint32_t at = 68; at <= 76; at += 4)
                StoreFloat(fresh + at, Single(speed * Real(fresh + at)));
        }
        Call(ctx, base, memory_copy, wish, fresh, kWishBytes);
    }
    else
    {
        Store32(wish, Load32(wish) & ~uint32_t(kIsGood));
    }

    const uint32_t observer = TlsSlot(ctx, tls::kObservers) + Load32(director + 320) * kObserverBytes + 4;
    const uint32_t result = Call(ctx, base, camera_observer_repair, wish);
    Store32(observer + 4, wish);
    const bool isNew = Load8(observer + 245) == 0;
    Store8(observer + 244, 0);
    if (isNew)
    {
        // The first time: be there at once
        Store8(observer + 245, 1);
        StoreFloat(wish + 148, zero);
        Store32(Load32(observer + 4), Load32(Load32(observer + 4)) | kStartsAnew);
        for (uint32_t i = 0; i < 6; ++i)
            Store32(Load32(observer + 4) + 192 + 4 * i, 0);
    }
    return result;
})

// Works out the view through the eyes of a character.
//   In:  r3 the camera {.., +4 the character, .., +16 how wide it saw last, +20 and +24 the angles, +28 (byte) it can be turned here}; r4
//        user, or NONE; r6 where to put what it wants to show (see above); f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212AF98, first_person_camera_update, {
    constexpr uint32_t kPerDegree = 0x82024FD4, kLowest = 0x820018E4, kHighest = 0x82000AB4;  // looking almost straight down and up
    constexpr uint32_t kNarrowest = 0x8276144C, kWidest = 0x82761450, kZoomTime = 0x82035D3C;
    enum { kHasPill = 0x2000, kHasMiddle = 0xC01 };  // bits of the wish
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t camera = ctx.r3.u32, user = ctx.r4.u32, wish = ctx.r6.u32;
    const double passed = ctx.f1.f64;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t direction = frame.Address(0);

    const uint32_t unit = UserUnit(ctx, user);
    if (Load32(camera + 4) != unit)
        CallCamera(ctx, base, camera, kSetTarget, unit);

    // The player may look around here: add what the right stick says, times the setting for how fast that goes
    if (Load8(camera + 28) != 0)
    {
        const uint32_t controller = Call(ctx, base, signed_in_user_find, user);
        if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
        {
            const double perDegree = Real(kPerDegree);
            const double side = Single(Real(kButtonSettings + controller * 52) * perDegree);
            const double up = Single(Real(kButtonSettings + 4 + controller * 52) * perDegree);
            const double sideSpeed = Real(vars::kButtons + controller * 256 + 236), upSpeed = Real(vars::kButtons + controller * 256 + 240);
            StoreFloat(camera + 20, Single(Single(sideSpeed * side) * passed + Real(camera + 20)));
            const double angle = Single(Single(upSpeed * up) * passed + Real(camera + 24));
            StoreFloat(camera + 24, Clamp(angle, Real(kLowest), Real(kHighest)));
        }
    }
    if (Load32(camera + 4) == kNone)
        return Call(ctx, base, camera_observer_repair, wish);

    // Where does it look?
    if (Load8(camera + 28) != 0)
        Call(ctx, base, vector3d_from_angles, direction, camera + 20);
    else
        Call(ctx, base, player_get_look_direction, UserPlayer(ctx, user), TlsSlot(ctx, tls::kPlayerControlGlobals) + (user + 9) * 108, direction);
    Call(ctx, base, camera_wish_from_object, Load32(camera + 4), direction, wish);
    const uint32_t values = Load32(Load32(kGameGlobalsTag) + 264);
    StoreFloat(wish + 28, Real(kOne));
    StoreFloat(wish + 32, Real(values + 28));

    // How wide it sees: from the kind of character, how far it zooms, and while the display appears
    const uint32_t object = Load32(camera + 4), data = Data(ctx, object);
    ctx.f1.f64 = Real(TagData(Load32(data)) + 284);
    Call(ctx, base, unit_get_zoomed_field_of_view, object, 0u, uint32_t(Byte(data + 656)));
    StoreFloat(wish + 40, Single(ctx.f1.f64 * Real(kCameraFovScale)));
    Call(ctx, base, hud_intro_scale_get);
    const double width = Clamp(Single(ctx.f1.f64 * Real(wish + 40)), Real(kNarrowest), Real(kWidest));
    StoreFloat(wish + 40, width);
    if (Real(camera + 16) != width)
    {
        // It zooms: some weapons say how long that takes
        double seconds = Real(kZoomTime);
        const int32_t held = Byte(data + 602);
        const uint32_t weapon = held != -1 ? Load32(data + uint32_t(held + 152) * 4) : kNone;
        if (weapon != kNone)
        {
            const double own = Real(TagData(Load32(Data(ctx, weapon))) + 1268);
            if (own > Real(kZero))
                seconds = own;
        }
        StoreFloat(wish + 208, seconds);
        Store8(wish + 188, 1);
        StoreFloat(camera + 16, width);
    }

    // Things that the view must not go through: the character's own body, and what it sits in
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 1) != 0)
    {
        Store32(wish, Load32(wish) | kHasPill);
        Call(ctx, base, biped_get_collision_pill, object, wish + 164, wish + 176, wish + 180);
    }
    uint32_t outermost = kNone;
    for (uint32_t next = Load32(camera + 4); next != kNone; next = Load32(Data(ctx, next) + 16))
        outermost = next;
    Call(ctx, base, object_get_center_of_mass, outermost, wish + 136);
    Store32(wish, Load32(wish) | kHasMiddle);
    return Call(ctx, base, camera_observer_repair, wish);
})

// Copies for all four users where their view is and in which part of the level, for a second thread that loads what will be needed there.
//   In:  nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212C610, observers_publish, {
    constexpr uint32_t kCopyBytes = 40, kLockNumber = 49;  // slot
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLockNumber);
    for (uint32_t user = 0; user < kUserCount; ++user)
    {
        const uint32_t from = TlsSlot(ctx, tls::kObservers) + user * kObserverBytes + 248, to = kNewestDirections + user * kCopyBytes;
        Store8(to, 0);  // not good while it changes
        Store8(to + 2, Load8(from + 2));
        Store8(to + 1, Load8(from));
        Copy(to + 4, from + 176, 12);
        Copy(to + 16, from + 188, 12);
        Store8(to, 1);
        Store64(to + 32, Load64(TlsSlot(ctx, tls::kMainTiming) + 40));
    }
    // Leave the lock: count down who holds it, then let the next one in
    atomics::Add(base, kLocks + 1772, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kLocks + 1776);
})

// Looks after the pages over each player's screen while the game runs: opens the one for a player who can't play yet or wants to see the
// scores, closes it again, and asks the network for the emblem of somebody who is watched.
//   In:  f1 how much time has passed
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8212C708, users_update_pages, {
    constexpr uint32_t kEmblemPage = 0x8204ECB0;
    constexpr uint32_t kNever = 0x7FFFFFFF, kPlayerBytes = 880;  // slots
    constexpr uint32_t kPageBytes = 76, kNameBytes = 8;
    enum { kIsReady = 1, kHasLeft = 0x1000 };  // bits of a player
    ppc::FlushModeOff flushModeOff(ctx);
    const double passed = ctx.f1.f64;
    GuestFrame frame(ctx, base, 256 - 80);

    // Does the player hold the button for the scores? While something lies over the game, another place says it
    const auto WantsScores = [](uint32_t controller) {
        const uint32_t which = uint32_t(int32_t(int16_t(controller)));
        if (Load8(kInputState + 18 + which) == 0)
            return false;
        const uint32_t buttons = Load8(kInputState + 1) != 0 ? kInputState + 280 : kInputState + 22 + which * 60;
        return Load8(buttons + 11) != 0;
    };
    // Does the page that is open belong to a list? Then it stays
    const auto HasPageOfList = [&](uint32_t controller) {
        const uint32_t page = Call(ctx, base, menu_page_find_for_controller, controller);
        return page != 0 && Call(ctx, base, online_request_get_next, kMenus, Call(ctx, base, screen_get_window, page), page) != 0;
    };
    // Does a film show how the old character died?
    const auto FilmShowsDeath = [&](uint32_t user) {
        if (!True(Call(ctx, base, game_is_playback)))
            return false;
        const uint32_t at = user * kDirectorBytes, director = TlsSlot(ctx, tls::kDirectors) + at;
        return CallMethod(ctx, base, director, 0) == 1 && True(Call(ctx, base, director_camera_is_free, TlsSlot(ctx, tls::kDirectors) + at));
    };
    // Does the player have to see the page with the scores now?
    const auto MustShow = [&](uint32_t user, uint32_t playerHandle, uint32_t player, bool wantsScores, bool hasNoUnit, int32_t perSecond) {
        const bool isFree = Short(TlsSlot(ctx, tls::kPlayerControlGlobals) + 108 * user + 1002) == -1;
        const bool wantsPage = wantsScores && isFree;
        if (Call(ctx, base, multiplayer_engine_get) == 0)
            return wantsPage;
        const int32_t now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12));
        const bool isTimeForScores = now >= int32_t(Load32(TlsSlot(ctx, tls::kLocalGameEngineGlobals)));
        // Also while the player waits for a new character, but not at the beginning
        const bool waits = hasNoUnit && int32_t(Load32(player + 644)) <= 1 && (Load32(player + 4) & kHasLeft) == 0 &&
            !True(Call(ctx, base, player_has_no_lives, playerHandle)) && now > perSecond * 3 && (Load32(player + 4) & kIsReady) != 0;
        return (waits && !FilmShowsDeath(user)) || wantsPage || isTimeForScores;
    };
    // Whom does the player watch? Ask for what that one's emblem looks like, once
    const auto AskForEmblem = [&](uint32_t controller, uint32_t playerHandle, uint32_t player) {
        const uint32_t watched = frame.Address(0);
        Store32(watched, kNone);
        if (!True(Call(ctx, base, player_get_follow_target, playerHandle, watched)) || !True(Call(ctx, base, player_may_be_booted)))
            return;
        if (!True(Call(ctx, base, game_is_playback)) && Load8(kLastBetrayal + 16 + controller) != 0)
            return;
        const uint32_t other = TlsElement(ctx, kPlayers, Load32(watched), kPlayerBytes);
        const uint32_t part = Call(ctx, base, controller_get_output_user, controller);
        // Take memory for it; without memory it is left out
        const uint32_t request = Call(ctx, base, menu_memory_allocate, kPageBytes);
        if (request == 0)
            return;
        const bool isSplit = int32_t(Call(ctx, base, output_user_count_clamped)) > 1;
        Call(ctx, base, screen_request_construct, request, isSplit ? menu::kBootBetrayerSplitscreen : menu::kBootBetrayer, controller, part,
            menu::kTopMost);
        Store32(request, kEmblemPage);
        for (uint32_t i = 0; i < kNameBytes; ++i)
            Store8(request + 60 + i, Load8(player + 8 + i));
        for (uint32_t i = 0; i < kNameBytes; ++i)
            Store8(request + 68 + i, Load8(other + 8 + i));
        Call(ctx, base, menu_message_post, request);
        if (!True(Call(ctx, base, game_is_playback)))
        {
            Store8(kLastBetrayal + 16 + controller, 1);
            Store32(kLastBetrayal + 12, 0);
        }
    };

    const bool isInGame = IsPlaying(ctx) && Load32(TlsSlot(ctx, kGame) + 16) != kMainMenu;
    for (uint32_t user = isInGame ? FirstUser(ctx) : kNone; user != kNone; user = Call(ctx, base, user_next_with_player, user))
    {
        const uint32_t playerHandle = UserPlayer(ctx, user), player = TlsElement(ctx, kPlayers, playerHandle, kPlayerBytes);
        const uint32_t controller = Call(ctx, base, signed_in_user_find, user);
        if (controller == kNone)
            continue;
        const bool wantsScores = WantsScores(controller);

        // In a match with several rounds, the scores come by themselves one second after its end
        const uint32_t time = TlsSlot(ctx, kGameTime), scoreTime = TlsSlot(ctx, tls::kLocalGameEngineGlobals);
        const int32_t perSecond = Short(time + 4);
        const bool hasNoUnit = Load32(player + 40) == kNone;
        if (Call(ctx, base, multiplayer_engine_get) == 0 || True(Call(ctx, base, engine_round_counts)))
            Store32(scoreTime, kNever);
        else if (Load32(scoreTime) == kNever)
            Store32(scoreTime, Load32(time + 12) + uint32_t(perSecond));

        if (True(Call(ctx, base, game_end_should_start, 0u)))
            Call(ctx, base, screen_close_current, controller);
        else if (!HasPageOfList(controller))
        {
            if (MustShow(user, playerHandle, player, wantsScores, hasNoUnit, perSecond))
                Call(ctx, base, pause_menu_open, controller, wantsScores ? 1u : 0u);
            else
                Call(ctx, base, screen_close_current, controller);
        }

        Call(ctx, base, controller_update_look_setting, controller);
        if (Call(ctx, base, multiplayer_engine_get) != 0)
            AskForEmblem(controller, playerHandle, player);
    }
    ctx.f1.f64 = passed;
    return Call(ctx, base, players_update_wait_fade);
})

namespace
{
    // The display ("chud") of a user: slot 220, 10368 bytes for each {8 parts of 12 bytes {definition, how many pieces, weapon}, .., +100
    // which user, +104 for which unit, .., +5504 and +5508 the first pieces of the two chains to draw}
    constexpr uint32_t kDisplayBytes = 10368, kPartCount = 8, kPartBytes = 12, kPieceLists = 680;
    // A piece on the screen: 24 bytes {2 bytes of its handle, (byte) part, (byte) group, (byte) element, (byte) bits, (2 bytes) state, (2
    // bytes) for how long, .., +12 the next one, +16 size, 2 numbers}
    constexpr uint32_t kPieceBytes = 24, kLayers = 16, kScopeLayer = 14, kGoesAway = 6;
    constexpr uint32_t kStateBytes = 520;  // at [kDisplaySettings] + 4: the looks of the display for each kind of character

    double Whole32(uint32_t value) { return Single(double(int32_t(value))); }

    // A display's definition {how many groups, +4 the groups, 80 bytes each {.., +56 how many elements of one kind, +60 these, 84 bytes
    // each, .., +68 how many of another, +72 these, 68 bytes each}}. Gives an element; both kinds have a number at +56
    uint32_t GroupElement(uint32_t group, int32_t element)
    {
        const int32_t first = int32_t(Load32(group + 56));
        return element < first ? Load32(group + 60) + uint32_t(element) * 84 : Load32(group + 72) + uint32_t(element - first) * 68;
    }

    // The pieces that are to be drawn in each of 16 layers, as chains
    struct Layers
    {
        uint32_t first[kLayers], last[kLayers];
        void Clear()
        {
            std::fill(std::begin(first), std::end(first), kNone);
            std::fill(std::begin(last), std::end(last), kNone);
        }
        void Add(uint32_t layer, uint32_t piece, uint32_t handle)
        {
            if (layer >= kLayers)
                return;
            Store32(piece + 12, last[layer]);
            if (first[layer] == kNone)
            {
                first[layer] = handle;
                Store32(piece + 12, kNone);
            }
            last[layer] = handle;
        }
    };

    // A mark over a place or a character in the level: 112 bytes, 20 for each user
    //   {.., +8 for whom, .., +16 bits, .., +24 (2 bytes) kind, .., +32 place, +44 (byte) in use, +48 until when, +52 size, .., +100 color,
    //   +104 for how long that, +108 how visible}
    constexpr uint32_t kMarkBytes = 112, kMarkCount = 20;
    // How far a value has come, between 0 and 1: up while something is chosen, down again afterwards
    double Move(double value, double seconds, bool isChosen, bool hasChosen, uint32_t kind)
    {
        constexpr uint32_t kNormal = 0x8202A1A4, kFast = 0x82026480, kSlow = 0x820242D8;  // 4, 8, 2
        if (isChosen)
            value = Single(seconds * Real(kind == 0 ? kFast : kNormal) + value);
        else
            value = Single(-(seconds * Real(hasChosen ? kNormal : kSlow) - value));
        const double zero = Real(kZero), one = Real(kOne);
        if (!(value > zero))
            return zero;
        return value >= one ? one : value;
    }
}

// Updates a user's whole display for this tick: health and shield, the motion tracker, marks and messages, and which pieces of the display
// are there. A piece comes when its rule says so, runs its animations, and goes when these have ended.
//   In:  r3 the display (see above); r4 user; f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212CDF0, chud_update, {
    constexpr uint32_t kMilliseconds = 0x820336F0, kSignedInBytes = 2512;
    constexpr uint64_t kNobody = 0xCAFEBEEFCAFEBEEFull;
    constexpr uint32_t kStateValues = 448, kSeen = kStateValues + 24, kSeenBytes = 84, kSeenCount = 12, kLongAgo = 10000;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t display = ctx.r3.u32, user = ctx.r4.u32;
    const double passed = ctx.f1.f64;
    GuestFrame frame(ctx, base, 2464 - 80);
    // What is known about the user's character now {.., +20 twelve things with a part of the display {weapon, definition, ..}}
    const uint32_t values = frame.Address(kStateValues), seen = frame.Address(kSeen);
    const int32_t milliseconds = objects::TruncateToInt32(Single(passed * Real(kMilliseconds)));

    // First everything that has its own numbers
    Call(ctx, base, chud_state_collect, values, user, Load32(display + 104), uint32_t(Load8(display + 110)));
    Store8(display + 110, 0);
    std::array<uint32_t, 64> isShown{};  // a bit for each piece: 8 words for each part
    Call(ctx, base, chud_update_values, display, user, values);
    uint32_t sounds = Call(ctx, base, chud_choose_sounds, values);
    const uint32_t look = Load32(Load32(kDisplaySettings) + 4) + Call(ctx, base, output_user_find_state_entry, user) * kStateBytes;
    const uint32_t kind = Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412);
    if ((ShiftBit(kind) & 3) == 0)
        sounds = 0;  // none while the view isn't the character's own
    Call(ctx, base, object_update_attached_sounds, user, sounds, look + 128, display + 10332, display + 10364);

    uint32_t signedIn = Call(ctx, base, signed_in_user_find, user);
    if (signedIn == kNone)
        signedIn = Call(ctx, base, user_find_signed_in);
    if (signedIn != kNone)
    {
        uint64_t key = kNobody;
        if (const uint32_t record = kConsoleUsers + signedIn * kSignedInBytes; record != 0)
        {
            Call(ctx, base, player_profile_hash, record, 30u);
            key = ctx.r3.u64;
        }
        Store64(display + 112, key);
    }
    ctx.f1.f64 = passed;
    Call(ctx, base, player_hit_marks_update, display + 120, user);

    // One value goes towards its goal: {value, goal, how much at once}
    const uint32_t moving = display + 568;
    const double value = Real(moving), goal = Real(moving + 4), step = std::fabs(Real(moving + 8));
    if (value < goal)
    {
        const double next = Single(step + value);
        StoreFloat(moving, next);
        if (next > goal)
        {
            StoreFloat(moving, goal);
            StoreFloat(moving + 8, Real(kZero));
        }
    }
    else if (value > goal)
    {
        const double next = Single(value - step);
        StoreFloat(moving, next);
        if (next < goal)
        {
            StoreFloat(moving, goal);
            StoreFloat(moving + 8, Real(kZero));
        }
    }
    const uint32_t marks = display + 5684, tracker = display + 580, messages = display + 8112;
    Call(ctx, base, chud_marks_update, marks, user);
    Call(ctx, base, motion_tracker_update_rules, tracker);
    Call(ctx, base, motion_tracker_update_objects, tracker);
    Call(ctx, base, motion_sensor_update, tracker, marks);
    Call(ctx, base, chud_update_hints, user);
    Call(ctx, base, chud_messages_update, messages, user);
    Call(ctx, base, display_lines_update, messages);
    Call(ctx, base, fading_texts_update, messages, user);
    const uint32_t displays = TlsSlot(ctx, tls::kChudUserData), own = displays + user * kDisplayBytes;
    Call(ctx, base, chud_sign_update, own + 5208, user);

    Layers layers;
    layers.Clear();
    // Which of the eight parts still belong to something that the character has?
    uint32_t stillUsed = 0;
    for (uint32_t part = 0; part < kPartCount; ++part)
    {
        const uint32_t definition = Load32(own + part * kPartBytes);
        if (definition == kNone)
            continue;
        for (uint32_t i = 0; i < kSeenCount; ++i)
        {
            if (Load32(seen + i * kSeenBytes) == definition)
            {
                stillUsed |= 1u << part;
                break;
            }
        }
    }

    // The pieces that are there already
    const uint32_t threadUser = Load32(ctx.r13.u32) + user * 4, tags = Load32(kTagAddresses);
    const auto Pieces = [&]() { return Load32(threadUser + kPieceLists); };
    const auto Definition = [&](uint32_t tag) { return Load32(tags + ((tag & 0xFFFF) << 3) + 4); };
    const uint32_t flag = frame.Address(0), second = frame.Address(24), first = frame.Address(4), listNumber = frame.Address(1);
    for (uint32_t handle = NextHandle(ctx, base, Pieces(), kNone); handle != kNone; handle = NextHandle(ctx, base, Pieces(), handle))
    {
        const uint32_t piece = Element(Pieces(), handle, kPieceBytes);
        const int32_t partNumber = Byte(piece + 2);
        const uint32_t part = own + uint32_t(partNumber) * kPartBytes;
        uint32_t layer = 3;
        Store8(flag, 0);
        uint32_t activity = 0;
        if ((ShiftBit(uint32_t(partNumber)) & stillUsed) != 0)
        {
            activity = Call(ctx, base, hud_widget_get_activity, values, user, Load32(part), uint32_t(Byte(piece + 3)),
                uint32_t(Byte(piece + 4)), Load32(part + 8), flag);
        }
        const uint32_t state = Call(ctx, base, hud_widget_choose_state, values, Load32(part), uint32_t(Byte(piece + 3)),
            uint32_t(Byte(piece + 4)), Load32(part + 8), activity, uint32_t(Short(piece + 6)), uint32_t(Short(piece + 8)));

        const uint32_t tag = Load32(part), definition = Definition(tag);
        const int32_t groupNumber = Byte(piece + 3);
        bool isGone = true;
        if (groupNumber >= 0 && groupNumber < int32_t(Load32(definition)))
        {
            const uint32_t group = Load32(definition + 4) + uint32_t(groupNumber) * 80;
            const int32_t number = int32_t(Load32(GroupElement(group, Byte(piece + 4)) + 56));
            if (number != -1)
            {
                isShown[size_t(Byte(piece + 2) * 8 + (number >> 5))] |= 1u << (number & 31);
                isGone = state == 0;
            }
        }
        if (isGone)
        {
            // Its last animation has ended. A part without pieces gets free
            const uint32_t entry = own + uint32_t(Byte(piece + 2)) * kPartBytes;
            Store32(entry + 4, Load32(entry + 4) - 1);
            if (Load32(entry + 4) == 0)
            {
                Store32(entry, kNone);
                Store32(entry + 8, kNone);
            }
            Call(ctx, base, datum_delete, Pieces(), handle);
            continue;
        }

        Call(ctx, base, tag_get_block_element_pair, tag, uint32_t(groupNumber), uint32_t(Byte(piece + 4)), second, first, listNumber);
        const uint32_t parent = Load32(first), child = Load32(second);
        if (parent != 0)
        {
            layer = Load8(parent + 7);
            if (layer == kGoesAway)
                layer = Load8(child + 7);  // "as the one below it"
        }
        if (state == kGoesAway)
        {
            const uint32_t numberAt = frame.Address(16);
            if (True(Call(ctx, base, player_get_descriptor_value, user, parent, child, Load32(part + 8), numberAt)))
            {
                Store16(piece + 8, 0);
                StoreFloat(piece + 16, Whole32(Load32(numberAt)));
            }
        }
        if (int32_t(state) == Short(piece + 6))
        {
            // How long it is in this state, up to 32767; animations begin again at their end
            if (!True(Call(ctx, base, game_time_paused)))
            {
                const int32_t before = Short(piece + 8);
                Store16(piece + 8, uint32_t(before + std::min(32767 - before, milliseconds)));
            }
            if (child != 0 && parent != 0)
            {
                const int32_t length = int32_t(Call(ctx, base, hud_part_get_tag_of_state, parent, state, 1u));
                if (length > 0)
                    Store16(piece + 8, uint32_t(Short(piece + 8) % (length * 2)));
            }
        }
        else
        {
            Store16(piece + 8, 0);
            Store16(piece + 6, state);
        }
        Store8(piece + 5, Load8(flag) != 0 ? Load8(piece + 5) | 1 : Load8(piece + 5) & 0xFE);
        if ((Load8(parent + 6) & 2) == 0 || Load16(piece + 6) == 2)
            Call(ctx, base, chud_widget_scale_animation, display, user, piece, values);
        layers.Add(layer * 2 + (Load8(listNumber) != 0 ? 1 : 0), piece, handle);
    }

    // The pieces that are to come: look through everything that the character has now
    for (uint32_t i = 0; i < kSeenCount; ++i)
    {
        if (Load32(seen + i * kSeenBytes) == kNone)
            continue;
        const uint32_t thing = seen - 4 + i * kSeenBytes;  // {weapon, definition}
        uint32_t part = kNone;
        for (uint32_t k = 0; k < kPartCount && part == kNone; ++k)
        {
            if (Load32(display + k * kPartBytes) == Load32(thing + 4) && Load32(display + k * kPartBytes + 8) == Load32(thing))
                part = k;
        }
        const uint32_t definition = Definition(Load32(thing + 4));
        const int32_t groups = int32_t(Load32(definition));
        for (int32_t groupNumber = 0; groupNumber < groups; ++groupNumber)
        {
            const uint32_t group = Load32(definition + 4) + uint32_t(groupNumber) * 80;
            const int32_t elements = int32_t(Load32(group + 56) + Load32(group + 68));
            for (int32_t element = 0; element < elements; ++element)
            {
                if (part != kNone)
                {
                    const int32_t number = int32_t(Load32(GroupElement(group, element) + 56));
                    if ((isShown[size_t(int32_t(part) * 8 + (number >> 5))] & 1u << (number & 31)) != 0)
                        continue;  // it is there
                }
                Store8(flag, 0);
                const uint32_t activity = Call(ctx, base, hud_widget_get_activity, values, user, Load32(thing + 4), uint32_t(groupNumber),
                    uint32_t(element), Load32(thing), flag);
                const uint32_t state = Call(ctx, base, hud_widget_choose_state, values, Load32(thing + 4), uint32_t(groupNumber),
                    uint32_t(element), Load32(thing), activity, 0u, 0u);
                if (state == 0)
                    continue;

                uint32_t layer = 3;
                if (part == kNone)
                {
                    // It needs a free part. Without one, begin the whole display anew
                    const uint32_t weapon = Load32(thing), tag = Load32(thing + 4);
                    part = 0;
                    while (part < kPartCount &&
                        (Load32(display + part * kPartBytes) != kNone || Load32(display + part * kPartBytes + 8) != kNone))
                        ++part;
                    const bool isFull = part == kPartCount;
                    if (isFull)
                    {
                        Call(ctx, base, player_display_reset, display);
                        Call(ctx, base, piece_store_reset, Load32(Load32(ctx.r13.u32) + Load32(display + 100) * 4 + kPieceLists));
                        part = 0;
                    }
                    Store32(display + part * kPartBytes, tag);
                    Store32(display + part * kPartBytes + 8, weapon);
                    if (isFull)
                        layers.Clear();
                }

                const uint32_t entry = TlsSlot(ctx, tls::kChudUserData) + (user * 864 + part) * kPartBytes, childAt = frame.Address(40);
                Call(ctx, base, tag_get_block_element_pair, Load32(entry), uint32_t(groupNumber), uint32_t(element), childAt, second,
                    listNumber);
                const uint32_t parent = Load32(second), child = Load32(childAt);
                if (parent != 0)
                {
                    layer = Load8(parent + 7);
                    if (layer == kGoesAway)
                        layer = Load8(child + 7);
                }
                const uint32_t handle = Call(ctx, base, datum_new, Pieces());
                if (handle == kNone)
                    continue;
                const uint32_t piece = Element(Pieces(), handle, kPieceBytes);
                Store8(piece + 2, part);
                Store8(piece + 3, uint32_t(groupNumber));
                Store8(piece + 4, uint32_t(element));
                Store16(piece + 6, state);
                Store16(piece + 8, 0);
                Store8(piece + 5, Load8(flag) != 0 ? Load8(piece + 5) | 1 : Load8(piece + 5) & 0xFE);
                // A new character's display is there at once
                if ((Load8(parent + 6) & 0x10) != 0 && Load8(values + 1153) != 0)
                    Store16(piece + 8, kLongAgo);
                Store32(piece + 16, 0);
                Store32(piece + 20, 0);
                const uint32_t counter = TlsSlot(ctx, tls::kChudUserData) + user * kDisplayBytes + uint32_t(Byte(piece + 2)) * kPartBytes + 4;
                Store32(counter, Load32(counter) + 1);
                if (state == kGoesAway)
                {
                    const uint32_t numberAt = frame.Address(44);
                    if (True(Call(ctx, base, player_get_descriptor_value, user, parent, child, Load32(entry + 8), numberAt)))
                        StoreFloat(piece + 16, Whole32(Load32(numberAt)));
                }
                Call(ctx, base, chud_widget_scale_animation, display, user, piece, values);
                layers.Add(layer * 2 + (Load8(listNumber) != 0 ? 1 : 0), piece, handle);
            }
        }
    }

    // Hang the layers together: one chain for what a scope covers, one for everything else
    struct Chain { uint32_t last = kNone, first = kNone; } normal, scope;
    for (uint32_t layer = 0; layer < kLayers; ++layer)
    {
        if (layers.last[layer] == kNone)
            continue;
        Chain& chain = (layer & ~1u) == kScopeLayer ? scope : normal;
        if (chain.last == kNone)
            chain.last = layers.last[layer];
        else
            Store32(Element(Pieces(), chain.first, kPieceBytes) + 12, layers.last[layer]);
        chain.first = layers.first[layer];
    }
    const uint32_t result = TlsSlot(ctx, tls::kChudUserData) + Load32(display + 100) * kDisplayBytes;
    Store32(result + 5504, normal.last);
    Store32(result + 5508, scope.last);
    for (uint32_t i = 0; i < 5; ++i)
        Store32(display + 8068 + 24 + 4 * i, 0);
    return threadUser;
})

// Works out what the display shows about one of the weapons that a character has: rounds, heat, how it is held, and how the reticle looks.
//   In:  r3 what is known about the character {.., +20 84 bytes for each weapon, .., +1064 how surely an enemy is aimed at, .., +1136 bits: what is
//        aimed at}
//        r4 the weapon
//        r5 which of the 84 bytes, 0 to 4
//        r6 what is aimed at {.., +4 the object, +8 which part, +12 how surely, 0 to 1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212F920, chud_note_weapon, {
    // The words of the display's tag for its rules: in which hand a weapon is, and what the reticle shows
    enum Hand { kRightHand = 1, kLeftHand = 2, kBackpack = 4 };
    enum Reticle { kNormal = 1, kFriendly = 2, kEnemy = 4, kEnemyHeadshot = 8, kEnemyWeakPoint = 16, kInvincible = 32, kLockAvailable = 64,
                   kPlasmaTrack = 128, kLockUnavailable = 256 };
    enum Lock { kIsLockingOn = 1, kIsLockedOn = 2, kNotLockedOn = 4 };
    enum Flash { kLoadedLow = 1, kLoadedEmpty = 2, kReserveLow = 4, kReserveEmpty = 8, kBatteryLow = 16, kBatteryEmpty = 32, kOverheats = 64 };
    enum Aim { kAimsAtFriend = 1, kAimsAtInvincible = 2, kAimsAtWeakPoint = 4, kAimsAtHead = 16 };  // bits of what is aimed at
    constexpr uint32_t kHundred = 0x82022BA4;                                                       // 100.0
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, weapon = ctx.r4.u32, number = ctx.r5.u32, aim = ctx.r6.u32;
    const uint32_t entry = state + number * 84, out = entry + 28;
    GuestFrame frame(ctx, base, 304 - 80);
    const uint32_t values = frame.Address(32);
    const uint32_t data = Data(ctx, weapon);
    uint32_t leftover = Call(ctx, base, weapon_get_display_values, weapon, values);

    // The numbers as the pieces of the display want them. A weapon without an end of its ammunition has the largest number
    const double endless = Real(kLargest), charge = Real(values + 4);
    Store32(entry + 20, weapon);
    Store32(entry + 24, Load32(TagData(Load32(data)) + 1076));
    StoreFloat(out + 12, Real(values));
    const double battery = charge == endless ? endless : Single(charge * Real(kHundred));
    StoreFloat(out + 24, Real(values + 16));
    StoreFloat(out + 32, Real(values + 8));
    StoreFloat(out + 20, battery);
    const double isOverheated = Single(double(Load8(values + 12))), loaded = Whole32(uint32_t(Short(values + 44)));
    StoreFloat(out + 28, isOverheated);
    StoreFloat(out + 36, loaded);
    StoreFloat(out + 40, Whole32(uint32_t(Short(values + 46))));
    const double reserve = Short(values + 48) == -1 ? endless : Whole32(uint32_t(Short(values + 48)));
    StoreFloat(out + 60, Real(values + 24));
    const uint32_t reloads = Load8(values + 42), canLockOn = Load8(values + 21), isLockingOn = Load8(values + 22), isLockedOn = Load8(values + 23);
    StoreFloat(out + 44, reserve);
    Store8(out + 53, Load8(values + 13));
    Store8(out + 52, reloads);
    for (uint32_t at = 0; at <= 4; at += 2)
        Store16(out + at, 0);
    Store8(out + 54, canLockOn);
    Store8(out + 55, isLockingOn);
    Store8(out + 56, isLockedOn);
    Copy(out + 64, values + 28, 12);
    StoreFloat(out + 48, Whole32(uint32_t(Short(values + 50))));
    if (number <= 4)
        Store16(out + 2, number == 1 ? kLeftHand : number == 2 ? kBackpack : kRightHand);

    // What is aimed at decides how the reticle looks
    const uint32_t aimsAt = Load32(state + 1136);
    uint32_t reticle = kFriendly;
    if ((aimsAt & kAimsAtFriend) == 0)
    {
        // A charged shot of the plasma pistol follows its target, if it is one of the right kind and if the aim is sure enough
        bool isTracked = false;
        if (Load8(values + 20) != 0)
        {
            leftover = Call(ctx, base, target_takes_plasma_tracking, aim);
            isTracked = True(leftover) && !(Real(aim + 12) < Real(kOne));
        }
        if (isTracked)
            reticle = kPlasmaTrack;
        else if ((aimsAt & kAimsAtInvincible) != 0)
            reticle = kInvincible;
        else if ((aimsAt & kAimsAtWeakPoint) != 0)
            reticle = kEnemyWeakPoint;
        else if (canLockOn != 0)
            reticle = kLockAvailable;
        else if ((aimsAt & kAimsAtHead) != 0)
            reticle = kEnemyHeadshot;
        else
            reticle = Real(state + 1064) < Real(kOne) ? kNormal : kEnemy;
    }
    Store16(out + 4, (reticle & kLockAvailable) == 0 ? reticle | kLockUnavailable : reticle & ~uint32_t(kLockUnavailable));

    // How far the lock on the target is
    if (isLockingOn != 0)
        Store16(out + 6, Load16(out + 6) | kIsLockingOn);
    else if (isLockedOn != 0)
        Store16(out + 6, Load16(out + 6) | kIsLockedOn);
    Store16(out + 6, (Load16(out + 6) & kIsLockedOn) == 0 ? Load16(out + 6) | kNotLockedOn : Load16(out + 6) & ~4u);

    // Warnings that make a part of the display flash. The definition of the weapon's display says what counts as low. The original asks for "low"
    // first, so that "empty" is only told if "low" is set below zero there
    if (Load32(entry + 24) != kNone)
    {
        const uint32_t limits = TagData(Load32(entry + 24));
        const double zero = Real(kZero);
        const auto Warn = [&](uint32_t bit) { Store16(out + 8, Load16(out + 8) | bit); };
        if (!(loaded > Whole32(Load32(limits + 12))) && reloads == 0)
            Warn(kLoadedLow);
        else if (loaded == zero && reloads == 0)
            Warn(kLoadedEmpty);
        if (!(reserve > Whole32(Load32(limits + 16))))
            Warn(kReserveLow);
        else if (reserve == zero)
            Warn(kReserveEmpty);
        if (!(battery > Whole32(Load32(limits + 20))))
            Warn(kBatteryLow);
        else if (battery == zero)
            Warn(kBatteryEmpty);
        if (isOverheated != zero)
            Warn(kOverheats);
    }
    return leftover;
})

// Collects everything about a weapon that a display or a counter on it can show.
//   In:  r3 weapon
//        r4 where to put it {heat, +4 charge left, +8 how far the trigger has charged, +12 (byte) it is too hot, +13 another bit, +16 how
//        ready, +20 to +23 (bytes) its charged shot follows, it could lock on, it is locking on, it has locked on, +24 how far that is,
//        +28 the place of the target, +40 how many magazines, +42 10 bytes for each {.., +2 rounds in it, +4 its size, +6 rounds left}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212FD70, weapon_get_display_values, {
    constexpr uint32_t kPerByte = 0x82039294;           // 1/255
    constexpr uint32_t kLocking = 5, kLocked = 6;        // states of a trigger
    constexpr int32_t kLatch = 1, kRocketLauncher = 5;   // how a trigger behaves
    constexpr uint32_t kHumanTracking = 1, kTargetBytes = 32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weapon = ctx.r3.u32, out = ctx.r4.u32, data = Data(ctx, weapon), definition = TagData(Load32(data));
    GuestFrame frame(ctx, base, 368 - 80);
    const double zero = Real(kZero), one = Real(kOne);

    // Where the sign belongs: the marker of that part of the target which was aimed at (a model names such parts, 32 bytes each)
    const auto NotePlaceOfTarget = [&] {
        const uint32_t target = Load32(data + 420);
        const uint32_t targetData = target != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, target, kNone) : 0;
        const int32_t targetNumber = Byte(data + 382);
        if (targetData == 0 || targetNumber < 0)
            return;
        const uint32_t model = Load32(TagData(Load32(targetData)) + 64);
        if (model == kNone || targetNumber >= int32_t(Load32(TagData(model) + 148)))
            return;
        const uint32_t found = frame.Address(32);
        const uint32_t marker = Load32(Load32(TagData(model) + 152) + uint32_t(targetNumber) * kTargetBytes);
        if (int16_t(Call(ctx, base, object_markers_get, target, marker, found, 1u, 0u)) == 1)
            Copy(out + 28, found + 96, 12);
    };
    // It is locking on: how much of the time is over that it needs
    const auto NoteProgress = [&](uint32_t trigger) {
        Store8(out + 22, 1);
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const int32_t ticks = objects::TruncateToInt32(Single(perSecond * Real(trigger + 136) + Real(kHalf)));
        const double left = ticks != 0 ? Single(Single(double(Short(data + 544))) / Single(double(ticks))) : one;
        StoreFloat(out + 24, Single(one - left));
    };
    // Weapons whose rockets follow a target: rocket launcher, missile pod. +540 is how far the trigger is
    const auto NoteTracking = [&] {
        const uint32_t trigger = Load32(definition + 1108), state = Load8(data + 540);
        const int32_t kind = Short(trigger + 6);
        const bool isLauncher = kind == kRocketLauncher, isTracking = kind == kLatch && Load16(definition + 1032) == kHumanTracking;
        if (Short(data + 574) <= 0 || (!isLauncher && !isTracking))
            return;
        if (isLauncher && state == 0)
        {
            // At rest: could it lock on to what it was aimed at just now?
            if (True(Call(ctx, base, weapon_get_recent_target, weapon, frame.Address(8), frame.Address(0))))
                Store8(out + 21, 1);
            return;
        }
        if (state != kLocking && state != kLocked)
            return;
        NotePlaceOfTarget();
        if (Load8(data + 540) == kLocking)
            NoteProgress(trigger);
        else
            Store8(out + 23, 1);
    };

    // Begin with everything 0
    Call(ctx, base, memory_fill, out, 0u, 64u);
    StoreFloat(out, Real(data + 396));
    Call(ctx, base, weapon_get_age, weapon);
    StoreFloat(out + 4, Single(one - ctx.f1.f64));
    Store8(out + 12, uint32_t(Load16(data + 372)) >> 1 & 1);
    StoreFloat(out + 8, zero);
    Store8(out + 13, uint32_t(Load16(data + 374)) >> 1 & 1);
    StoreFloat(out + 16, Single(Single(double(Load8(data + 381))) * Real(kPerByte)));
    const int32_t triggers = int32_t(Load32(definition + 1104));
    // Only the first trigger counts: how far it is charged (plasma pistol, spartan laser)
    if (triggers > 0)
    {
        Call(ctx, base, weapon_trigger_get_charge_fraction, weapon, 0u);
        StoreFloat(out + 8, ctx.f1.f64);
    }

    const int32_t magazines = int32_t(Load32(definition + 1092));
    const uint32_t kinds = Load32(definition + 1096);
    Store16(out + 40, uint32_t(magazines));
    // Each magazine: whether it is being filled, and how many rounds are in it and besides
    for (int32_t i = 0; i < magazines; i = int16_t(i + 1))
    {
        const uint32_t kind = kinds + uint32_t(i) * 128, own = data + uint32_t(i) * 24, to = out + uint32_t(i) * 10;
        const int32_t state = Short(own + 564);
        const uint32_t loaded = Load16(own + 574), size = Load16(kind + 10);
        Store8(to + 42, state >= 1 && state <= 6 ? 1 : 0);  // it is being filled
        Store8(to + 43, state == 0 ? 1 : 0);
        Store16(to + 44, loaded);
        Store16(to + 46, size);
        Store16(to + 48, Call(ctx, base, weapon_ammo_total, weapon, uint32_t(i), 0u));
        Store16(to + 50, Load16(kind + 12));
    }
    if (triggers > 0)
        NoteTracking();

    if (True(Call(ctx, base, weapon_has_autofire_charge_trigger, weapon, 0u)))
        Store8(out + 20, 1);
    const uint32_t isEndless = Call(ctx, base, weapon_has_infinite_ammo, weapon);
    // Without an end of its ammunition: the largest number, or -1 rounds
    if (True(isEndless))
    {
        StoreFloat(out + 4, Real(kLargest));
        Store16(out + 48, 0xFFFF);
    }
    return isEndless;
})

// Collects what the bar of a watched film shows: how long the film is, where it is now, and where the stored states are, to which one can jump.
//   In:  r3 where to put it {seconds in all, +4 seconds until now, +8 how many states are used, +12 how far the bar is filled, +16 how far the film
//        is, both 0 to 1, +20 and +24 always 0, +28 up to 10 fractions: where each state is that is ready}
//   Out: r3 = how many states are used
// (name unconfirmed)
H3_REPLACE_INT(82130BF0, film_get_timeline, {
    constexpr uint32_t kStates = 16, kStateBytes = 24;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32, time = TlsSlot(ctx, kGameTime), all = Load32(kFilmStates + 388);
    const double now = Whole32(Load32(kFilmTick)), length = Whole32(all), zero = Real(kZero);
    StoreFloat(out, Single(length * Real(time + 8)));
    StoreFloat(out + 4, Single(now * Real(time + 8)));
    // How many states are stored, and none of their places so far
    const uint32_t stateCount = Call(ctx, base, slots_in_use_count, kFilmStates + 4);
    Store32(out + 8, stateCount);
    StoreFloat(out + 12, zero);
    for (uint32_t i = 0; i < 10; ++i)
        Store32(out + 28 + 4 * i, 0);

    int32_t notReadyFrom = int32_t(all);
    uint32_t next = out + 28;
    for (uint32_t i = 0; i < kStates; ++i)
    {
        // A stored state {its tick, .., +16 (byte) it is ready, .., +19 (byte) in use}
        const uint32_t stored = kFilmStates + 8 + i * kStateBytes;
        if (Load8(stored + 19) == 0)
            continue;
        if (Load8(stored + 16) != 0)
        {
            StoreFloat(next, Single(Single(Whole32(Load32(stored)) * Real(time + 8)) / Real(out)));
            next += 4;
        }
        if (Load8(stored + 16) == 0)
            notReadyFrom = std::min(notReadyFrom, int32_t(Load32(stored)));
    }
    const double howFar = int32_t(all) > 0 ? Single(now / length) : zero;
    StoreFloat(out + 16, howFar);
    StoreFloat(out + 12, howFar);
    // A state that isn't ready yet: the bar is only filled up to there
    if (notReadyFrom != int32_t(all))
        StoreFloat(out + 12, int32_t(all) > 0 ? Single(Single(Whole32(uint32_t(notReadyFrom)) * Real(time + 8)) / Real(out)) : zero);
    StoreFloat(out + 20, zero);
    Store8(out + 24, 0);
    return stateCount;
})

// Chooses which sounds of the display should run now, one bit for each: about the shield, about weapons that lock on to a target, and for
// players with a special role in a match.
//   In:  r3 what is known about the character (see 8212CDF0)
//   Out: r3 = the bits
// (name unconfirmed)
H3_REPLACE_INT(82131D00, chud_choose_sounds, {
    // The sounds have these names in the definition of the display ("latched to")
    enum Sound { kShieldRecharging = 1, kShieldDamaged = 2, kShieldLow = 4, kShieldEmpty = 8, kRocketLocking = 256, kRocketLocked = 512,
                 kTrackedTarget = 1024, kLockedTarget = 2048, kVip = 4096, kJuggernaut = 8192, kZombie = 16384, kLastManStanding = 32768 };
    enum KindOfMatch { kIsVip = 6, kIsJuggernaut = 7, kIsInfection = 10 };
    constexpr uint32_t kNotKnown = 0x82032938, kQuarter = 0x82033BC0, kCampaign = 1, kMatch = 2;  // -1; 0.25; kinds of games
    constexpr uint32_t kIsRecharging = 10, kIsSupportWeapon = 13, kBlackEye = 1;                  // numbers of bits
    const uint32_t state = ctx.r3.u32, cutscene = TlsSlot(ctx, tls::kCinematics);
    // Silence in a cutscene, and for a player without a character
    if ((cutscene != 0 && Load8(cutscene + 5) != 0) || Load32(state + 8) == kNone)
        return 0u;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t sounds = 0;
    // The shield, compared with the one that was shown last
    const double before = Real(TlsSlot(ctx, tls::kChudUserData) + Load32(state) * kDisplayBytes + 10312);
    if (before != Real(kNotKnown) && True(Call(ctx, base, player_has_shields, Load32(state + 4))))
    {
        const double shield = Real(state + 1076), zero = Real(kZero);
        sounds = Load32(state + 1120) >> kIsRecharging & kShieldRecharging;
        if (before > shield)
            sounds |= kShieldDamaged;
        // With the skull Black Eye the shield never fills by itself: no use to warn all the time
        const uint32_t game = TlsSlot(ctx, kGame);
        const uint32_t skulls = Load32(game + 16) == kCampaign ? Load32(game + 340) : 0;
        if ((skulls >> kBlackEye & 1) == 0)
        {
            if (shield < Real(kQuarter) && shield > zero)
                sounds |= kShieldLow;
            if (shield == zero)
                sounds |= kShieldEmpty;
        }
    }

    // The weapon in the hand: is it locking on to a target, or has it done so?
    const uint32_t unit = Data(ctx, Load32(state + 8));
    const int32_t held = Byte(unit + 602);
    const uint32_t weapon = held != -1 ? Load32(unit + uint32_t(held + 152) * 4) : kNone;
    if (weapon != kNone)
    {
        // Support weapons (large ones, carried with both hands) are noted in the fourth place instead of the first
        const uint32_t entry = state + ((Load32(TagData(Load32(Data(ctx, weapon))) + 428) >> kIsSupportWeapon & 1) != 0 ? 3u * 84 : 0u);
        if (Load8(entry + 83) != 0)
            sounds |= kRocketLocking;
        if (Load8(entry + 84) != 0)
            sounds |= kRocketLocked;
    }
    // Somebody else's weapon is locking on to this player, or has done so
    if (Load8(state + 1140) != 0)
        sounds |= kTrackedTarget;
    if (Load8(state + 1141) != 0)
        sounds |= kLockedTarget;

    const uint32_t game = TlsSlot(ctx, kGame);
    if (Load32(game + 16) != kMatch)
        return sounds;
    // Some kinds of matches have their own, for a player with a special role
    const uint32_t kind = Load32(game + 568), notes = Load32(state + 1576);
    if (kind == kIsVip && (notes & 1) != 0)
        sounds |= kVip;
    if (kind == kIsJuggernaut && (notes & 1) != 0)
        sounds |= kJuggernaut;
    if (kind == kIsInfection && (notes & 1) != 0)
        sounds |= kZombie;
    if (kind == kIsInfection && (notes & 2) != 0)
        sounds |= kLastManStanding;
    // An extra shield that slowly gets less doesn't count as damage, as long as the usual one is full
    if (!(Real(state + 1076) < Real(kOne)))
        sounds &= ~uint32_t(kShieldDamaged);
    return sounds;
})

// Updates the marks over places and characters on a user's screen: which ones there are, how large and how visible each is, and the name
// or the distance beside the one that the user looks at.
//   In:  r3 the marks (see above) {20 of them, +2240 whose name is shown, +2244 the name, +2280 how visible, +2284 how wide, +2288 at
//        which mark, +2292 how visible the distance is, +2296 the distance, +2316 how wide, +2320 at which mark or -1}; r4 user, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82132640, chud_marks_update, {
    constexpr uint32_t kCampaign = 1, kPlayerBytes = 880;  // slot
    constexpr uint32_t kDistanceText = 0x8204ED88, kTwoTexts = 0x82001328, kDash = 0x82021308, kNoText = 0x82000A74;
    constexpr uint32_t kFont = 6, kMetersPerUnit = 0x82000A4C, kNear = 0x82032900, kNotShown = 0x82032938;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t marks = ctx.r3.u32, user = ctx.r4.u32, now = Load32(TlsSlot(ctx, kGameTime) + 12);
    GuestFrame frame(ctx, base, 368 - 80);
    const auto Seconds = [&]() { return Real(TlsSlot(ctx, kGameTime) + 8); };

    // Whom does the user look at?
    uint32_t lookedAt = kNone;
    bool isKnown = false;
    if (const uint32_t player = UserPlayer(ctx, user); player != kNone)
    {
        const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 40);
        if (unit != kNone && Load32(Data(ctx, unit) + 536) != kNone && Load32(Data(ctx, unit) + 532) != kNone)
        {
            lookedAt = Load32(Data(ctx, unit) + 532);
            isKnown = true;
        }
    }
    if (!isKnown)
        lookedAt = Call(ctx, base, player_find_looked_at, user);

    // New marks: from the rules of the match, the level, and the campaign
    if (EngineOfMatch(ctx) != 0 && UserPlayer(ctx, user) != kNone)
    {
        const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
        CallMethod(ctx, base, engine, 88, user, lookedAt);
    }
    Call(ctx, base, chud_marks_add_places, marks, user);
    if (Load32(TlsSlot(ctx, kGame) + 16) == kCampaign)
        Call(ctx, base, chud_update_friend_marks, marks, user, lookedAt);
    const uint32_t nearest = Call(ctx, base, chud_marks_find_in_middle, marks, user);

    // The mark of the one that is looked at
    uint32_t chosen = kNone;
    if (lookedAt != kNone)
    {
        for (uint32_t i = 0; i < kMarkCount && chosen == kNone; ++i)
            if (Load8(marks + i * kMarkBytes + 44) != 0 && (Load32(marks + i * kMarkBytes + 16) & 0x20) != 0)
                chosen = i;
    }

    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t i = 0; i < kMarkCount; ++i)
    {
        const uint32_t mark = marks + i * kMarkBytes, inUse = mark + 44;
        const auto ForgetName = [&]() {
            Store32(marks + 2240, kNone);
            Store32(marks + 2288, kNone);
        };
        const auto DistanceSquared = [&](uint32_t view, bool zFirst) {
            const double x = Single(Real(mark + 32) - Real(view + 272)), y = Single(Real(mark + 36) - Real(view + 276));
            const double z = Single(Real(mark + 40) - Real(view + 280));
            const double both = zFirst ? Single(x * x + Single(z * z)) : Single(z * z + Single(x * x));
            return Single(y * y + both);
        };

        // Its time is over: it fades
        if (Load8(inUse) != 0)
        {
            if (int32_t(now - Load32(mark + 48)) <= 0)
            {
                StoreFloat(mark + 108, one);
            }
            else
            {
                const double visible = Single(-(Seconds() * Real(0x8202A1A4) - Real(mark + 108)));  // 4 per second
                StoreFloat(mark + 108, visible);
                if (!(visible > zero))
                {
                    Store8(inUse, 0);
                    if (i == Load32(marks + 2288))
                        ForgetName();
                }
            }
        }

        // The name
        if (Load8(inUse) != 0)
        {
            if (lookedAt != kNone && i == chosen && Load32(marks + 2288) == kNone)
            {
                const uint32_t dash = Load16(mark + 24) == 0 ? kNoText : kDash, name = marks + 2244;
                Call(ctx, base, wide_text_print, name, 17u, kTwoTexts, TlsElement(ctx, kPlayers, lookedAt, kPlayerBytes) + 280, dash);
                Call(ctx, base, menu_text_get_height, kFont, name);
                StoreFloat(marks + 2284, ctx.f1.f64);
                if (ctx.f1.f64 > zero)
                {
                    StoreFloat(marks + 2280, zero);
                    Store32(marks + 2240, lookedAt);
                    Store32(marks + 2288, i);
                }
            }
            if (i == Load32(marks + 2288))
            {
                StoreFloat(marks + 2280, Move(Real(marks + 2280), Seconds(), chosen == i, chosen != kNone, Load16(mark + 24)));
                if (Real(marks + 2280) == zero)
                    ForgetName();
            }
        }

        // How far away it is, in meters
        if (Load8(inUse) != 0)
        {
            const double number = Whole32(i);
            if (i == nearest && Real(marks + 2320) == Real(kNotShown))
            {
                StoreFloat(marks + 2292, zero);
                StoreFloat(marks + 2320, number);
            }
            if (number == Real(marks + 2320))
            {
                const double visible = Move(Real(marks + 2292), Seconds(), nearest == i, nearest != kNone, Load16(mark + 24));
                StoreFloat(marks + 2292, visible);
                const uint32_t view = TlsSlot(ctx, tls::kObservers) + user * kObserverBytes, text = marks + 2296;
                const double meters = Single(Single(std::sqrt(DistanceSquared(view, false))) * Real(kMetersPerUnit));
                ctx.f1.f64 = meters;
                Call(ctx, base, wide_text_print, text, 10u, kDistanceText, Whole{std::bit_cast<uint64_t>(meters)});
                Call(ctx, base, menu_text_get_height, kFont, text);
                StoreFloat(marks + 2316, ctx.f1.f64);
                if (Real(marks + 2292) == zero)
                    StoreFloat(marks + 2320, Real(kNotShown));
            }
        }

        // Its size: smaller further away, between two limits
        if (Load8(inUse) != 0)
        {
            const uint32_t state = Call(ctx, base, output_user_find_state_entry, user);
            const uint32_t look = Load32(Load32(kDisplaySettings) + 4) + state * kStateBytes;
            const double smallest = Real(look + 512), biggest = Real(look + 516);
            const double distance = Single(std::sqrt(DistanceSquared(TlsSlot(ctx, tls::kObservers) + user * kObserverBytes, true)));
            double size = biggest;
            if (distance > Real(kAlmostNothing))
            {
                const double wanted = Single(Real(kNear) / distance);
                size = wanted > smallest ? wanted : smallest;
                if (!(size < biggest))
                    size = biggest;
            }
            StoreFloat(mark + 52, size);

            // Its color stays for half a second after what it stands for has ended
            const uint32_t bits = Load32(mark + 16);
            uint32_t color = 0;
            if ((bits & 0x10) != 0)
                color = 4;
            else if ((bits & 4) != 0)
                color = 2;
            else if ((bits & 8) != 0)
                color = 3;
            else if ((bits & 2) != 0)
                color = 1;
            if (color != 0)
            {
                Store32(mark + 100, color);
                Store32(mark + 104, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4) / 2));
            }
            else if (int32_t(Load32(mark + 104)) > 0)
            {
                Store32(mark + 104, Load32(mark + 104) - 1);
                if (Load32(mark + 104) == 0)
                    Store32(mark + 100, kNone);
            }
            if (Load32(mark + 100) == 4 && Load32(mark + 8) == kNone)
                Store32(mark + 8, 0);
        }
    }
    return ctx.r3.u32;
})

// Puts a mark over each place of the level that a script has asked for.
//   In:  r3 the marks {.., +2328 which places (2 bytes each), +2344 how high over each, .., +2376 how many}; r4 user, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82132CD0, chud_marks_add_places, {
    constexpr uint32_t kPlaceBytes = 28, kByScript = 2, kBits = 193;
    const uint32_t marks = ctx.r3.u32, user = ctx.r4.u32;
    // Nobody plays there
    if (UserPlayer(ctx, user) == kNone)
        return marks;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224 - 80);
    const uint32_t record = frame.Address(0), level = Load32(kScenario);
    // A record for each place that is asked for {number, +4 kind, .., +16 its bits, +20 how much of it is seen, .., +32 where}
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(marks + 2376)); ++i)
    {
        const int32_t which = Short(marks + 2328 + 2 * i);
        if (which == -1)
            continue;
        // The level's own list of such places (28 bytes each, +8 where)
        const uint32_t place = Load32(level + 1076) + uint32_t(which) * kPlaceBytes;
        const double height = Real(marks + 2344 + 4 * i), none = Single(height * Real(kZero));  // straight up: nothing to the side
        StoreFloat(record + 20, Real(kOne));
        Store32(record, i);
        Store32(record + 4, kByScript);
        Store32(record + 8, kNone);
        Store32(record + 12, 0);
        Store32(record + 16, kBits);
        Store16(record + 24, 0);
        StoreFloat(record + 40, Single(Real(place + 16) + height));
        StoreFloat(record + 32, Single(Real(place + 8) + none));
        StoreFloat(record + 36, Single(Real(place + 12) + none));
        Call(ctx, base, keyed_record_store, marks, record);
    }
    return ctx.r3.u32;
})

// Finds the mark that is nearest to the middle of the user's view, at most 10 degrees away.
//   In:  r3 the marks (see above); r4 user
//   Out: r3 = its number, or -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(82133368, chud_marks_find_in_middle, {
    constexpr uint32_t kTenDegrees = 0x82001470, kShowsDistance = 0x80;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t marks = ctx.r3.u32, view = TlsSlot(ctx, tls::kObservers) + ctx.r4.u32 * kObserverBytes + 272;
    GuestFrame frame(ctx, base, 176 - 80);
    const uint32_t direction = frame.Address(0), forward = frame.Address(16);
    // Where the camera is, and in which direction it looks (+40)
    const double x = Real(view), y = Real(view + 4), z = Real(view + 8);
    Copy(forward, view + 40, 12);
    // Compare the angles between that direction and the one to each mark
    double best = Real(kTenDegrees);
    uint32_t found = kNone;
    for (uint32_t i = 0; i < kMarkCount; ++i)
    {
        const uint32_t mark = marks + i * kMarkBytes;
        // Only marks that are in use, and that also show how far away they are
        if (Load8(mark + 44) == 0 || (Load32(mark + 16) & kShowsDistance) == 0)
            continue;
        StoreFloat(direction, Single(Real(mark + 32) - x));
        StoreFloat(direction + 4, Single(Real(mark + 36) - y));
        StoreFloat(direction + 8, Single(Real(mark + 40) - z));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, direction);
        Call(ctx, base, vector3d_angle_between_any, direction, forward);
        if (ctx.f1.f64 < best)
        {
            best = ctx.f1.f64;
            found = i;
        }
    }
    return found;
})

namespace
{
    // A sound in the console's decoder {(2 bytes) bits: the upper four how far it is, 6 to 8 which buffer the program fills, 3 to 5 which
    // one plays (3-bit numbers with sign), +2 (2 bytes) more bits, .., +8 its buffers .., +12 the decoder's part}
    constexpr uint32_t kVoiceBytes = 40;
    int32_t FilledBuffer(uint32_t sound) { return int32_t(uint32_t(Load16(sound)) << 23) >> 29; }
    int32_t PlayedBuffer(uint32_t sound) { return int32_t(uint32_t(Load16(sound)) << 26) >> 29; }
}

// Does everything about sound for one picture: moves the loops and the classes of sounds on, works out how loud everything is for each
// listener, and starts and stops what has to.
//   In:  nothing
//   Out: r3 is what the last function left, or as it came when there is no sound
// (name unconfirmed)
H3_REPLACE_INT(82137470, sound_update, {
    constexpr uint32_t kImpulseBytes = 28, kIsMuffled = 0x8272FB77;
    constexpr uint32_t kListenerBytes = 80, kSourceBytes = 36, kClasses = 196;
    const auto Sound = [&]() { return Load32(kSoundSystem); };
    // The sound hasn't been set up, or is switched off
    if (Load8(Sound() + 152) == 0 || Load8(Sound() + 153) == 0 || Load8(Sound() + 154) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 22400 - 80);
    // Another thread may still be busy with the sounds of the last picture
    if (const uint32_t waiting = Load32(kLocks + 2208))
        Call(ctx, base, wait_for_object, waiting, kNone, 0u);
    Store8(Sound() + 157, 1);
    Call(ctx, base, sound_messages_receive);
    Call(ctx, base, sound_classes_update);

    if (Load8(Sound() + 154) != 0)
    {
        // Nothing while the game is paused
        // After a pause everything that was held goes on
        if (Load8(Sound() + 155) != 0 && Load8(Sound() + 158) != 0 && !True(Call(ctx, base, game_time_paused)))
            Call(ctx, base, voices_stop_or_restart_all, 1u, 0u);
        const uint32_t sound = Sound();
        Call(ctx, base, sound_note_free_channels, sound);
        if (Load8(sound + 155) == 0)
        {
            // The sounds of the world get quieter or louder, such as at the beginning of a level
            if (Load8(sound + 612) != 0)
                Call(ctx, base, world_sound_fade_update);
            else
                Store32(Sound() + 164, Call(ctx, base, system_milliseconds));
            Call(ctx, base, fading_values_update);
        }
        const uint32_t isOwnMusic = Call(ctx, base, user_plays_own_music);
        ctx.f1.f64 = Real(Sound() + 608);
        Store8(Sound() + 159, isOwnMusic);
        // Then how loud each class of sounds is (with the user's own music those of the game's music are silent)
        Call(ctx, base, sound_class_gains_update);
        Call(ctx, base, listeners_update, 1u);

        // Each sound has a random number of its own, which changes with every picture
        for (uint32_t handle = Call(ctx, base, data_next_handle, Load32(kSoundImpulses), kNone); handle != kNone;
             handle = NextHandle(ctx, base, Load32(kSoundImpulses), handle))
            NextRandom(Element(Load32(kSoundImpulses), handle, kImpulseBytes) + 8);
        Call(ctx, base, looping_sounds_update, uint32_t(Load8(Sound() + 158)));
        Call(ctx, base, sound_channels_advance_all);
        Call(ctx, base, sounds_update_playing);
        Call(ctx, base, loading_update, Load32(kResourceStore + 8));
        Call(ctx, base, sounds_update_channels);

        // How loud each class of sounds is
        const uint32_t count = frame.Address(1744), first = frame.Address(176), second = frame.Address(960);
        Store32(count, 0);
        for (uint32_t i = 0; i < kClasses; ++i)
            Store32(first + 4 * i, 0);
        for (uint32_t i = 0; i < kClasses; ++i)
            Store32(second + 4 * i, 0);
        Call(ctx, base, sound_places_collect, count, first, second);

        // What each listener hears through walls
        const uint32_t lookup = frame.Address(32), listener = frame.Address(0);
        if (Load8(kIsMuffled) != 0)
        {
            Call(ctx, base, game_audibility_lookup_new, lookup, Load32(kScenarioTagNumber), Load32(kZoneSet));
            if (Load32(lookup) != 0)
            {
                for (uint32_t user = FirstUser(ctx); user != kNone; user = Call(ctx, base, user_next_with_player, user))
                {
                    // Where this user's ears are {.., +4 the room, .., +52 the place}
                    const uint32_t record = Sound() + user * kListenerBytes + 172;
                    if (Load8(record + 4) == 0xFF)
                        continue;  // outside the level
                    // Look from room to room which sounds can be heard there, and how well
                    Store32(listener, user);
                    Store32(listener + 16, Load32(record + 4));
                    Copy(listener + 4, record + 52, 12);
                    Call(ctx, base, ear_find_sounds_in_rooms, lookup, listener, count);
                }
            }
        }
        // Tell it to the channels: each belongs to one sound (+14), or to a class (+12)
        for (int32_t i = 0; i < Short(Sound() + 656); ++i)
        {
            const uint32_t number = uint32_t(int32_t(int16_t(i))), source = Load32(kSoundChannels) + number * kSourceBytes;
            if (Load32(source) == kNone || Load8(source + 9) != 0)
                continue;
            if (Short(source + 14) != -1)
                Call(ctx, base, sound_channel_set_place, number, Load32(first + uint32_t(Short(source + 14)) * 4));
            else if (Short(source + 12) != -1)
                Call(ctx, base, sound_channel_set_place, number, Load32(second + uint32_t(Short(source + 12)) * 4));
        }
        Call(ctx, base, sounds_update_voices);
        if (Load8(Sound() + 158) != 0)
            Store8(Sound() + 160, uint32_t(Load8(Sound() + 160)) + 1);
        Call(ctx, base, sound_messages_receive);
        Call(ctx, base, decoded_sounds_feed_all);
        Call(ctx, base, sound_engine_work);
        // Sounds that were needed from the disc and aren't any more
        Call(ctx, base, disc_requests_stop, 0u);
        const uint32_t last = Sound();
        Store8(last + 158, 0);
        Store8(last + 157, 0);
    }
    Call(ctx, base, used_list_begin_round, Load32(kSoundPieces + 8));
    return Call(ctx, base, SetEvent, Load32(kLocks + 2196));
})

// Fills the decoder's buffers of a sound for as long as it wants more.
//   In:  r3 the sound (see above)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82137B38, decoded_sound_feed, {
    constexpr uint32_t kRunning = 0x3C, kIsStopping = 4, kWantsMore = 0x20;  // states 2 to 5; bits
    const uint32_t sound = ctx.r3.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t status = frame.Address(0);
    while (true)
    {
        // The upper four bits tell how far the sound is
        const uint32_t state = uint32_t(int32_t(uint32_t(Load16(sound)) << 16) >> 28);
        bool wantsMore = false;
        if ((Load16(sound + 2) & kIsStopping) == 0 && (ShiftBit(state) & kRunning) != 0)
            wantsMore = int32_t(Call(ctx, base, decoder_get_status, Load32(sound + 12), status)) >= 0 && (Load8(status) & kWantsMore) != 0;
        // No more sound to decode, or no room for it
        if (!wantsMore || !True(Call(ctx, base, decoded_sound_submit_buffer, sound)))
            break;
    }
    return ctx.r3.u32;
})

// Asks a part of the decoder how it is, while no other thread can change it.
//   In:  r3 the part (its own functions; number 12 answers); r4 where to put the answer
//   Out: r3 = below 0 when that didn't work
// (name unconfirmed)
H3_REPLACE_INT(82137BD8, decoder_get_status, {
    const uint32_t part = ctx.r3.u32, out = ctx.r4.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, part, 48, out);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// The same for a voice that has bits of its own, with the lock of the sound hardware. A thread that has this lock already may take it
// again.
//   In:  r3 the voice {.., +61 (byte) its bits, .., +76 the decoder's part}; r4 where to put the bits of both
//   Out: r3 = below 0 when that didn't work
// (name unconfirmed)
H3_REPLACE_INT(82137C30, voice_get_status, {
    const uint32_t voice = ctx.r3.u32, out = ctx.r4.u32, self = ctx.r13.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t status = frame.Address(0);
    // No other thread of this processor may come between while the lock is held
    const uint32_t level = Call(ctx, base, __imp__KeRaiseIrqlToDpcLevel);
    if (Load32(kAudioLock + 4) == 0 || self != Load32(kAudioLock + 8))
    {
        Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, kAudioLock);
        Store32(kAudioLock + 8, self);
        Store8(kAudioLock + 12, level);
    }
    Store32(kAudioLock + 4, Load32(kAudioLock + 4) + 1);

    const uint32_t part = Load32(voice + 76);
    // Function +44 of the decoder's part tells its own bits
    const uint32_t result = CallMethod(ctx, base, part, 44, status);
    if (int32_t(result) >= 0)
        Store8(out, Load8(voice + 61) | Load8(status));

    // Give it back when it was taken once
    if (Load32(kAudioLock + 4) != 0 && self == Load32(kAudioLock + 8))
    {
        Store32(kAudioLock + 4, Load32(kAudioLock + 4) - 1);
        if (Load32(kAudioLock + 4) == 0)
        {
            const uint32_t before = Load8(kAudioLock + 12);
            Store8(kAudioLock + 12, 0);
            Store32(kAudioLock + 8, 0);
            Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, kAudioLock);
            Call(ctx, base, __imp__KfLowerIrql, before);
        }
    }
    return result;
})

// Hands the next filled buffer of a sound to the decoder.
//   In:  r3 the sound (see above)
//   Out: r3 = 1 if that worked, 0 when there is no filled buffer
// (name unconfirmed)
H3_REPLACE_INT(82137D18, decoded_sound_submit_buffer, {
    enum { kIsLast = 8, kWasLent = 16, kHasEnded = 32, kStartsAnew = 64 };  // the second bits of the sound
    const uint32_t sound = ctx.r3.u32;
    GuestFrame frame(ctx, base, 208 - 80);
    // {how many formats, +4 the data as the decoder wants it}
    const uint32_t packet = frame.Address(0);
    for (uint32_t i = 0; i < 92; i += 4)
        Store32(packet + i, 0);
    if (FilledBuffer(sound) <= PlayedBuffer(sound) || !True(Call(ctx, base, file_piece_request, sound, packet)))
        return 0u;

    uint32_t error;
    if (Load32(packet) != 0)
    {
        const bool isEnd = FilledBuffer(sound) <= PlayedBuffer(sound) && (Load16(sound + 2) & kIsLast) != 0;
        error = Call(ctx, base, voice_submit_buffer, Load32(sound + 12), packet + 4, isEnd ? 1u : 0u);
    }
    else
    {
        error = Call(ctx, base, sound_voice_submit_packet, Load32(sound + 12), packet + 4, 0u);
    }
    if (error == 0)
    {
        // The next buffer plays now
        const bool startsAnew = (Load16(sound + 2) & kStartsAnew) != 0;
        Store32(sound + 20, 0);
        const uint32_t next = uint32_t(PlayedBuffer(sound) + 1);
        Store16(sound, (Load16(sound) & ~0x38u) | (next << 3 & 0x38));
        if (startsAnew)
        {
            Call(ctx, base, voice_begin, Load32(sound + 12), 1u);
            Store16(sound + 2, Load16(sound + 2) & ~uint32_t(kStartsAnew));
        }
        if (FilledBuffer(sound) <= PlayedBuffer(sound) && (Load16(sound + 2) & kIsLast) != 0)
        {
            Call(ctx, base, voice_end_of_buffers, Load32(sound + 12));
            Store16(sound + 2, Load16(sound + 2) | kHasEnded);
        }
        Store16(sound + 2, Load16(sound + 2) & ~uint32_t(kWasLent));
        return 1u;
    }
    // It didn't take it: give the buffer back
    const uint32_t buffer = Load32(Load32(sound + uint32_t(PlayedBuffer(sound) + 1) * 4) + 8) & 0xFFFF;
    const uint32_t voice = Load32(Load32(kSoundPieces) + 68) + buffer * kVoiceBytes;
    if (Load8(voice + 3) != 0)
        Store8(voice + 3, uint32_t(Load8(voice + 3)) - 1);
    Store16(sound + 2, Load16(sound + 2) & ~uint32_t(kWasLent));
    return 0u;
})
