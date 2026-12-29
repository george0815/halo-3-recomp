// Commands of the level scripts for the camera and the cinematics.
//
// script_commands.h explains how these functions work. The names and descriptions come from the script language itself, whose words are
// known; what the called functions do is known only where they have a name.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "scripts/script_commands.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(821A9DA8, main_reason_bit_set);
H3_GAME_FUNCTION(821A9E28, cinematic_zone_activate_for_debugging);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821FD468, scripted_sound_play);
H3_GAME_FUNCTION(82200768, sound_looping_stop);
H3_GAME_FUNCTION(82201398, cameras_set_free);  // camera_control
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(8220F220, movie_end);  // stop_bink_movie
H3_GAME_FUNCTION(82210130, play_bink_movie_from_tag);
H3_GAME_FUNCTION(82210208, predict_bink_movie_from_tag);
H3_GAME_FUNCTION(822103A0, film_begin_loading);
H3_GAME_FUNCTION(82210598, movie_begin);
H3_GAME_FUNCTION(8223E7E0, screen_fade_start);  // fade_in
H3_GAME_FUNCTION(8223E908, blend_start_mode_1);
H3_GAME_FUNCTION(8223F5E0, film_scene_begin);  // cinematic_start
H3_GAME_FUNCTION(8223F728, film_scene_end);  // cinematic_stop
H3_GAME_FUNCTION(8223F9F8, delayed_index_add);
H3_GAME_FUNCTION(8223FAA8, cinematic_clone_players_weapon);
H3_GAME_FUNCTION(8223FE10, cinematic_move_attached_objects);
H3_GAME_FUNCTION(82240830, cinematic_subtitle);
H3_GAME_FUNCTION(82240A28, cinematic_object_create);
H3_GAME_FUNCTION(82240B88, cinematic_object_find);  // cinematic_object_get
H3_GAME_FUNCTION(82240CF8, cinematic_object_get_unit);
H3_GAME_FUNCTION(82240DC8, cinematic_object_get_scenery);
H3_GAME_FUNCTION(82240EA0, team_object_clear);  // cinematic_object_destroy
H3_GAME_FUNCTION(82240F28, cinematic_get_shot_music);
H3_GAME_FUNCTION(82240FE8, film_scene_forget);  // cinematic_destroy
H3_GAME_FUNCTION(82241058, cinematic_clips_initialize_for_shot);
H3_GAME_FUNCTION(822411E8, cinematic_clips_destroy);
H3_GAME_FUNCTION(822412C0, cinematic_object_create_cinematic_anchor);
H3_GAME_FUNCTION(82291198, scripted_camera_play_animation);
H3_GAME_FUNCTION(82291370, camera_set_to_point);
H3_GAME_FUNCTION(82291630, camera_set_pan);
H3_GAME_FUNCTION(82291770, camera_pan);
H3_GAME_FUNCTION(82291948, camera_set_field_of_view);
H3_GAME_FUNCTION(82292EE8, cinematic_camera_set_easing_in);
H3_GAME_FUNCTION(822930E8, cinematic_camera_set_easing_out);
H3_GAME_FUNCTION(822B9030, cinematic_lighting_rebuild_all);
H3_GAME_FUNCTION(822B91E0, cinematic_light_object);
H3_GAME_FUNCTION(822B94C0, cinematic_lights_destroy);
H3_GAME_FUNCTION(822B95D0, cinematic_light_object_off);
H3_GAME_FUNCTION(822BB8F8, effect_new_on_object_marker);
H3_GAME_FUNCTION(82301180, cinematic_get_scene);
H3_GAME_FUNCTION(82301278, cinematic_scripting_object_coop_flags_valid);
H3_GAME_FUNCTION(82301330, cinematic_scripting_create_object);
H3_GAME_FUNCTION(82301498, cinematic_scripting_create_cinematic_object);
H3_GAME_FUNCTION(823015A0, cinematic_scripting_start_animation);
H3_GAME_FUNCTION(823016C8, cinematic_create_and_animate);
H3_GAME_FUNCTION(823018E0, cutscene_prepare_object);  // cinematic_scripting_destroy_object
H3_GAME_FUNCTION(823019F0, cinematic_scripting_start_music);
H3_GAME_FUNCTION(8244D308, view_object_note);  // texture_camera_attach_to_object
H3_GAME_FUNCTION(8244D370, texture_camera_set_field_of_view);  // texture_camera_set_fov
H3_GAME_FUNCTION(8244D3C8, texture_camera_set_object_marker);
H3_GAME_FUNCTION(82472788, chud_show_objective);
H3_GAME_FUNCTION(824878C8, script_menu_end);
H3_GAME_FUNCTION(82487930, play_cortana_effect);

namespace
{
    using namespace h3::native::scripts;
    using namespace h3::native::cseries::vectors;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;

    // Where the addresses of some of the game's tables are

    // The lists that a cinematic's scripts use. The script gives {a cinematic, +4 one of its scenes, +8 one of the scene's shots or objects, ..} as
    // numbers, and each number is checked.
    bool IsInList(uint32_t number, uint32_t count) { return int32_t(number) >= 0 && int32_t(number) < int32_t(count); }
    // The level's list of cinematics: 16 bytes each, the tag at +12
    uint32_t CinematicTag(uint32_t arguments) { return Load32(Load32(Load32(kScenario) + 1872) + Load32(arguments) * 16 + 12); }
    // The cinematic's scenes: +124 how many, +128 where, 16 bytes each, the tag at +12
    uint32_t CinematicSceneTag(uint32_t arguments)
    {
        const uint32_t cinematic = CinematicTag(arguments), scene = Load32(arguments + 4);
        if (cinematic == kNone || !IsInList(scene, Load32(TagData(cinematic) + 124)))
            return kNone;
        return Load32(Load32(TagData(cinematic) + 128) + scene * 16 + 12);
    }
    // The scene's shots: +72 how many, +76 where, 164 bytes each. 0 if there is none with this number
    uint32_t CinematicShot(uint32_t arguments)
    {
        constexpr uint32_t kShotBytes = 164;
        const uint32_t sceneTag = CinematicSceneTag(arguments), shot = Load32(arguments + 8);
        if (sceneTag == kNone || !IsInList(shot, Load32(TagData(sceneTag) + 72)))
            return 0;
        return Load32(TagData(sceneTag) + 76) + shot * kShotBytes;
    }
}

// Puts the camera whose picture is shown on screens in the level at a marked place of an object.
// In scripts: "texture_camera_set_object_marker".
//   The script gives: {an object, +4 a name, +8 a fraction}
H3_REPLACE_INT(822C0350, hs_texture_camera_set_object_marker, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    Call(ctx, base, texture_camera_set_object_marker, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Puts the camera whose picture is shown on screens in the level at a place.
// In scripts: "texture_camera_set_position".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C03C8, hs_texture_camera_set_position, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const Vector place = ReadVector(arguments);
    const double zero = Real(kZero);
    // {.., +8 what the camera follows: 1 a place, .., +28 the place, +40 how far from that place it is: not at all}
    const uint32_t camera = TlsSlot(ctx, tls::kTextureCamera);
    Store32(camera + 8, 1);
    WriteVector(camera + 28, place);
    WriteVector(camera + 40, {zero, zero, zero});
    return Answer(ctx, base, thread, 0);
})

// Lets the camera whose picture is shown on screens in the level look at a place.
// In scripts: "texture_camera_set_target".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C0470, hs_texture_camera_set_target, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double z = Real(arguments + 8);
    const double y = Real(arguments + 4);
    const double x = Real(arguments);
    // {+12 what it looks at: 1 a place, 0 an object, +52 which}
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 12, 1);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 52, x);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 56, y);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 60, z);
    return Answer(ctx, base, thread, 0);
})

// Hangs the camera whose picture is shown on screens in the level on an object.
// In scripts: "texture_camera_attach_to_object".
//   The script gives: {an object, +4 a name}
H3_REPLACE_INT(822C0500, hs_texture_camera_attach_to_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, view_object_note, Load32(arguments), Load32(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// The camera for pictures on screens in the level looks at an object's named place.
// In scripts: "texture_camera_target_object".
//   The script gives: {an object, +4 a name}
H3_REPLACE_INT(822C0570, hs_texture_camera_target_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    const uint32_t name = Load32(arguments + 4);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    // Is there such an object still? {+12 what it looks at: 1 a place, 0 an object, +52 which, +56 the name}
    if (data != 0)
    {
        Store32(TlsSlot(ctx, tls::kTextureCamera) + 12, 0);
        Store32(TlsSlot(ctx, tls::kTextureCamera) + 52, object);
        Store32(TlsSlot(ctx, tls::kTextureCamera) + 56, name);
    }
    return Answer(ctx, base, thread, 0);
})

// Moves the camera whose picture is shown on screens in the level by this much.
// In scripts: "texture_camera_position_world_offset".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction}
H3_REPLACE_INT(822C0610, hs_texture_camera_position_world_offset, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // How far along x, y and z of the level; from +40 on
    const double y = Real(arguments + 4);
    const double z = Real(arguments + 8);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 40, Real(arguments));
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 44, y);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 48, z);
    return Answer(ctx, base, thread, 0);
})

// Turns the camera whose picture is shown on screens in the level on.
// In scripts: "texture_camera_on".
H3_REPLACE_INT(822C0698, hs_texture_camera_on, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kTextureCamera), 1);
    return Answer(ctx, base, thread, 0);
})

// Lets the screens in the level show a film instead of the camera's picture.
// In scripts: "texture_camera_bink".
H3_REPLACE_INT(822C06B8, hs_texture_camera_bink, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kTextureCamera), 1);
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 1, 1);
    return Answer(ctx, base, thread, 0);
})

// Turns the camera whose picture is shown on screens in the level off.
// In scripts: "texture_camera_off".
H3_REPLACE_INT(822C06E0, hs_texture_camera_off, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kTextureCamera), 0);
    Store8(TlsSlot(ctx, tls::kTextureCamera) + 1, 0);
    return Answer(ctx, base, thread, 0);
})

// Sets the width and height of the picture that is shown on screens in the level.
// In scripts: "texture_camera_set_resolution".
//   The script gives: {a number, +4 a number}
H3_REPLACE_INT(822C0780, hs_texture_camera_set_resolution, {
    const uint32_t thread = ctx.r4.u32;
    constexpr int32_t kLeast = 1, kMost = 384;  // points
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t width = Load32(arguments), height = Load32(arguments + 4);
    const auto Limit = [&](uint32_t points) { return int32_t(points) <= kLeast ? kLeast : int32_t(points) >= kMost ? kMost : int32_t(points); };
    // {.., +96 the width, +100 the height, ..}
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 96, Limit(width));
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 100, Limit(height));
    return Answer(ctx, base, thread, 0);
})

// Sets how the picture for screens in the level is drawn.
// In scripts: "texture_camera_render_mode".
//   The script gives: {a number}
H3_REPLACE_INT(822C0840, hs_texture_camera_render_mode, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t wanted = Load32(arguments);
    uint32_t mode = 0;
    // There are only two ways: 0 and 1
    if (int32_t(wanted) > 0)
    {
        mode = int32_t(wanted) >= 1 ? 1 : wanted;
    }
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 4, mode);
    return Answer(ctx, base, thread, 0);
})

// Sets how wide the camera whose picture is shown on screens in the level sees.
// In scripts: "texture_camera_set_fov".
//   The script gives: {a fraction}
H3_REPLACE_INT(822C08D8, hs_texture_camera_set_fov, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, texture_camera_set_field_of_view);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera whose picture is shown on screens in the level see just so wide that something fills its picture.
// In scripts: "texture_camera_set_fov_frame_target".
//   The script gives: {a fraction}
H3_REPLACE_INT(822C0948, hs_texture_camera_set_fov_frame_target, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const double fraction = Real(arguments);
    Store32(TlsSlot(ctx, tls::kTextureCamera) + 24, 1);
    StoreFloat(TlsSlot(ctx, tls::kTextureCamera) + 88, fraction);
    return Answer(ctx, base, thread, 0);
})

// Gives the camera to the scripts, or back to the players.
// In scripts: "camera_control".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D3628, hs_camera_control, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cameras_set_free, uint32_t(Load8(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Moves the camera to a camera point, over some ticks.
// In scripts: "camera_set".
//   The script gives: {a camera point, +4 a number}
H3_REPLACE_INT(822D3698, hs_camera_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, camera_set_to_point, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)), kNone);
    return Answer(ctx, base, thread, 0);
})

// Moves the camera to a camera point, as seen from an object, over some ticks.
// In scripts: "camera_set_relative".
//   The script gives: {a camera point, +4 a number, +8 an object}
H3_REPLACE_INT(822D3710, hs_camera_set_relative, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, camera_set_to_point, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation from a marked place on.
// In scripts: "camera_set_animation".
//   The script gives: {a set of animations, +4 a name}
H3_REPLACE_INT(822D3788, hs_camera_set_animation, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), kNone, kNone, 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation, as seen from an object.
// In scripts: "camera_set_animation_relative".
//   The script gives: {a set of animations, +4 a name, +8 a character or vehicle, +12 a marked place}
H3_REPLACE_INT(822D3818, hs_camera_set_animation_relative, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation from a marked place on, this fast.
// In scripts: "camera_set_animation_with_speed".
//   The script gives: {a set of animations, +4 a name, +8 a fraction}
H3_REPLACE_INT(822D38A8, hs_camera_set_animation_with_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 8);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), kNone, kNone, 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation this fast, as seen from an object.
// In scripts: "camera_set_animation_relative_with_speed".
//   The script gives: {a set of animations, +4 a name, +8 a character or vehicle, +12 a marked place, +16 a fraction}
H3_REPLACE_INT(822D3930, hs_camera_set_animation_relative_with_speed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 16);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation this fast again and again, as seen from an object.
// In scripts: "camera_set_animation_relative_with_speed_loop".
//   The script gives: {a set of animations, +4 a name, +8 a character or vehicle, +12 a marked place, +16 a fraction, +20 yes or no}
H3_REPLACE_INT(822D39B8, hs_camera_set_animation_relative_with_speed_loop, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 16);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), 0u, uint32_t(Load8(arguments + 20)));
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow an animation this fast again and again, from this frame on, as seen from an object.
// In scripts: "camera_set_animation_relative_with_speed_loop_offset".
//   The script gives: {a set of animations, +4 a name, +8 a character or vehicle, +12 a marked place, +16 a fraction, +20 yes or no, +24 a
//   fraction}
H3_REPLACE_INT(822D3A40, hs_camera_set_animation_relative_with_speed_loop_offset, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 16);
    ctx.f2.f64 = Real(arguments + 24);
    Call(ctx, base, scripted_camera_play_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), 0u, uint32_t(Load8(arguments + 20)));
    return Answer(ctx, base, thread, 0);
})

// Lets the camera look through somebody's eyes.
// In scripts: "camera_set_first_person".
//   The script gives: {a character or vehicle}
H3_REPLACE_INT(822D3AC8, hs_camera_set_first_person, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Load32(arguments);
    if (unit != kNone)
    {
        Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 4);
        Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
        Store32(TlsSlot(ctx, tls::kScriptedCamera) + 60, unit);
    }
    return Answer(ctx, base, thread, 0);
})

// Gives the camera to the cinematic.
// In scripts: "camera_set_cinematic".
H3_REPLACE_INT(822D3B58, hs_camera_set_cinematic, {
    const uint32_t thread = ctx.r4.u32;
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 64, kNone);
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 96, 0);
    Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 5);
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + 92, 0);
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + 84, 0);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera follow a shot of a cinematic's scene.
// In scripts: "camera_set_cinematic_scene".
//   The script gives: {a scene, +4 a number, +8 a marked place}
H3_REPLACE_INT(822D3B98, hs_camera_set_cinematic_scene, {
    constexpr uint32_t kZeroVectorY = 0x8203AA94, kZeroVectorZ = 0x8203AA98;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t scene = Load32(arguments);
    const uint32_t flagPlace = Load16(arguments + 8);
    const uint32_t shot = Load32(arguments + 4);
    // Only while the camera follows a cinematic already (state 5)
    if (scene != kNone && Load16(TlsSlot(ctx, tls::kScriptedCamera) + 2) == 5)
    {
        const uint32_t definition = TagData(scene);
        // Has the scene shots (+72), and does this shot (164 bytes each) have pictures (+152)?
        if (int32_t(Load32(definition + 72)) > 0 && int32_t(Load32(shot * 164 + Load32(definition + 76) + 152)) > 0)
        {
            Store16(TlsSlot(ctx, tls::kScriptedCamera) + 2, 5);
            // From the beginning: {+64 scene, +68 shot, +72 and +76 how far it is, +80 at which marked place, +172 no speed}
            Store8(TlsSlot(ctx, tls::kScriptedCamera) + 1, 1);
            Store8(TlsSlot(ctx, tls::kScriptedCamera) + 92, 0);
            Store8(TlsSlot(ctx, tls::kScriptedCamera) + 84, 0);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 64, scene);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 80, Signed16(flagPlace));
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 68, shot);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 72, kNone);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 76, 0);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 96, 0);
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 172, Load32(kZeroVector));
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 176, Load32(kZeroVectorY));
            Store32(TlsSlot(ctx, tls::kScriptedCamera) + 180, Load32(kZeroVectorZ));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// How many ticks does the camera still need to its next place?
// In scripts: "camera_time".
//   The script gets: a number
H3_REPLACE_INT(822D3CC0, hs_camera_time, {
    constexpr uint32_t kScriptTicksPerSecond = 0x8202AF7C;  // 30.0
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const double scriptTicksPerSecond = Real(kScriptTicksPerSecond);
    // The game's ticks x seconds per tick x 30: the scripts count 30 ticks per second; and a half, so that it is rounded
    const uint32_t ticks = Load32(TlsSlot(ctx, tls::kScriptedCamera) + 20);
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8);
    const double half = Real(kHalf);
    return Answer(ctx, base, thread,
        ShortAsWord(uint32_t(ppc::Fctiwz(Single((Single(Single(double(int32_t(ticks))) * secondsPerTick)) * scriptTicksPerSecond + half)))));
})

// Lets the camera see this wide, over some ticks.
// In scripts: "camera_set_field_of_view".
//   The script gives: {a fraction, +4 a number}
H3_REPLACE_INT(822D3D50, hs_camera_set_field_of_view, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, camera_set_field_of_view, arguments, uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Sets how softly the camera's next movement begins.
// In scripts: "cinematic_camera_set_easing_in".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a fraction, +16 a fraction, +20 a fraction}
H3_REPLACE_INT(822D3DC0, hs_cinematic_camera_set_easing_in, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Six numbers, handed on as they are: three for the place and three for the direction, as it seems
    ctx.f1.f64 = Real(arguments);
    ctx.f2.f64 = Real(arguments + 4);
    ctx.f3.f64 = Real(arguments + 8);
    ctx.f4.f64 = Real(arguments + 12);
    ctx.f5.f64 = Real(arguments + 16);
    ctx.f6.f64 = Real(arguments + 20);
    Call(ctx, base, cinematic_camera_set_easing_in);
    return Answer(ctx, base, thread, 0);
})

// Sets how softly the camera's next movement ends.
// In scripts: "cinematic_camera_set_easing_out".
//   The script gives: {a fraction}
H3_REPLACE_INT(822D3E40, hs_cinematic_camera_set_easing_out, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    Call(ctx, base, cinematic_camera_set_easing_out);
    return Answer(ctx, base, thread, 0);
})

// Lets the camera glide from one camera point to another.
// In scripts: "camera_set_pan".
//   The script gives: {a camera point, +4 a number}
H3_REPLACE_INT(822D3EB0, hs_camera_set_pan, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, camera_set_pan, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)));
    return Answer(ctx, base, thread, 0);
})

// Lets the camera glide between camera points, with a soft beginning and end.
// In scripts: "camera_pan".
//   The script gives: {a camera point, +4 a camera point, +8 a number, +12 a number, +16 a fraction, +20 a number, +24 a fraction}
H3_REPLACE_INT(822D3F20, hs_camera_pan, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 16);
    ctx.f2.f64 = Real(arguments + 24);
    Call(ctx, base, camera_pan, uint32_t(Load16(arguments)), uint32_t(Load16(arguments + 4)), uint32_t(Load16(arguments + 8)),
        uint32_t(Load16(arguments + 12)), 0u, uint32_t(Load16(arguments + 20)));
    return Answer(ctx, base, thread, 0);
})

// The game works out what can be seen from an object, too.
// In scripts: "pvs_set_object".
//   The script gives: {an object}
H3_REPLACE_INT(822D40F8, hs_pvs_set_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments);
    // +65082 of the game's data says from where else the game looks: 0 nothing more, 1 the object at +65084
    if (object == kNone)
    {
        Store16(TlsSlot(ctx, kGame) + 65082, 0);
        return Answer(ctx, base, thread, 0);
    }
    Store16(TlsSlot(ctx, kGame) + 65082, 1);
    Store32(TlsSlot(ctx, kGame) + 65084, object);
    return Answer(ctx, base, thread, 0);
})

// The game works out what can be seen from a camera point, too.
// In scripts: "pvs_set_camera".
//   The script gives: {a camera point}
H3_REPLACE_INT(822D41B0, hs_pvs_set_camera, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t cameraPoint = SignedShort(arguments);
    // Without a point, or when the point lies outside of the level: from nowhere else (0)
    if (cameraPoint == kNone)
    {
        Store16(TlsSlot(ctx, kGame) + 65082, 0);
        return Answer(ctx, base, thread, 0);
    }
    Call(ctx, base, cluster_reference_from_point, frame.Address(0), (cameraPoint << 6) + Load32(Load32(kScenario) + 1088) + 40);
    if (Load8(frame.Address(0)) == 255)
    {
        Store16(TlsSlot(ctx, kGame) + 65082, 0);
        return Answer(ctx, base, thread, 0);
    }
    // 2: from a fixed room, and which one that is (BSP and number)
    const uint32_t room = Load16(frame.Address(0));
    Store16(TlsSlot(ctx, kGame) + 65082, 2);
    Store16(TlsSlot(ctx, kGame) + 65084, room);
    return Answer(ctx, base, thread, 0);
})

// The game works out what can be seen from the players again, and not from another object.
// In scripts: "pvs_clear".
H3_REPLACE_INT(822D42A8, hs_pvs_clear, {
    const uint32_t thread = ctx.r4.u32;
    Store16(TlsSlot(ctx, kGame) + 65082, 0);
    return Answer(ctx, base, thread, 0);
})

// Fades the picture in from a color, over some ticks.
// In scripts: "fade_in".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a number}
H3_REPLACE_INT(822D5430, hs_fade_in, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    ctx.f2.f64 = Real(arguments + 4);
    ctx.f3.f64 = Real(arguments + 8);
    Call(ctx, base, screen_fade_start, arguments, 0u, 0u, uint32_t(Load16(arguments + 12)));
    return Answer(ctx, base, thread, 0);
})

// Fades the picture out to a color, over some ticks.
// In scripts: "fade_out".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a number}
H3_REPLACE_INT(822D54A8, hs_fade_out, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments);
    ctx.f2.f64 = Real(arguments + 4);
    ctx.f3.f64 = Real(arguments + 8);
    Call(ctx, base, blend_start_mode_1, arguments, 0u, 0u, uint32_t(Load16(arguments + 12)));
    return Answer(ctx, base, thread, 0);
})

// A cinematic begins.
// In scripts: "cinematic_start".
H3_REPLACE_INT(822D5520, hs_cinematic_start, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, film_scene_begin);
    return Answer(ctx, base, thread, 0);
})

// A cinematic is over.
// In scripts: "cinematic_stop".
H3_REPLACE_INT(822D5558, hs_cinematic_stop, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, film_scene_end);
    return Answer(ctx, base, thread, 0);
})

// From here on players can skip the cinematic.
// In scripts: "cinematic_skip_start_internal".
H3_REPLACE_INT(822D5590, hs_cinematic_skip_start_internal, {
    const uint32_t thread = ctx.r4.u32;
    Store8(TlsSlot(ctx, tls::kCinematics) + 6, 1);
    return Answer(ctx, base, thread, 0);
})

// Shows a title on the screen.
// In scripts: "cinematic_set_title".
//   The script gives: {a title}
H3_REPLACE_INT(822D56E0, hs_cinematic_set_title, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, delayed_index_add, uint32_t(Load16(arguments)));
    return Answer(ctx, base, thread, 0);
})

// Shows a title on the screen, some seconds later.
// In scripts: "cinematic_set_title_delayed".
//   The script gives: {a title, +4 a fraction}
H3_REPLACE_INT(822D5758, hs_cinematic_set_title_delayed, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, delayed_index_add, uint32_t(Load16(arguments)));
    return Answer(ctx, base, thread, 0);
})

// During a cinematic, the parts of the level make no objects when they become active, or do again.
// In scripts: "cinematic_suppress_bsp_object_creation".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D57C8, hs_cinematic_suppress_bsp_object_creation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kCinematics) + 7, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Shows a subtitle for some seconds.
// In scripts: "cinematic_subtitle".
//   The script gives: {a name, +4 a fraction}
H3_REPLACE_INT(822D5840, hs_cinematic_subtitle, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(arguments + 4);
    Call(ctx, base, cinematic_subtitle, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Chooses the cinematic that the next commands are about.
// In scripts: "cinematic_set".
//   The script gives: {a cinematic}
H3_REPLACE_INT(822D58B0, hs_cinematic_set, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store32(TlsSlot(ctx, tls::kCinematicNow), Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Begins a shot of a scene.
// In scripts: "cinematic_set_shot".
//   The script gives: {a scene, +4 a number}
H3_REPLACE_INT(822D5928, hs_cinematic_set_shot, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments + 4);
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 4, Load32(arguments));
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 8, number);
    return Answer(ctx, base, thread, 0);
})

// Notes whether the cinematic ends early.
// In scripts: "cinematic_set_early_exit".
//   The script gives: {a number}
H3_REPLACE_INT(822D59A8, hs_cinematic_set_early_exit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 12, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Does the cinematic end early?
// In scripts: "cinematic_get_early_exit".
//   The script gets: a number
H3_REPLACE_INT(822D5A20, hs_cinematic_get_early_exit, {
    const uint32_t thread = ctx.r4.u32;
    return Answer(ctx, base, thread, Load32(TlsSlot(ctx, tls::kCinematicNow) + 12));
})

// Chooses the camera of the scene, by name.
// In scripts: "cinematic_set_active_camera".
//   The script gives: {a name}
H3_REPLACE_INT(822D5A38, hs_cinematic_set_active_camera, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 88, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Makes an object for a cinematic.
// In scripts: "cinematic_object_create".
//   The script gives: {a text}
H3_REPLACE_INT(822D5AB0, hs_cinematic_object_create, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_object_create, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Makes an object for a cinematic, at the cinematic's own place.
// In scripts: "cinematic_object_create_cinematic_anchor".
//   The script gives: {a text, +4 a marked place}
H3_REPLACE_INT(822D5B20, hs_cinematic_object_create_cinematic_anchor, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_object_create_cinematic_anchor, Load32(arguments), SignedShort(arguments + 4));
    return Answer(ctx, base, thread, 0);
})

// Removes an object of the cinematic, by name.
// In scripts: "cinematic_object_destroy".
//   The script gives: {a text}
H3_REPLACE_INT(822D5B98, hs_cinematic_object_destroy, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t text = Load32(arguments), cinematic = TlsSlot(ctx, tls::kCinematicNow);
    // The cinematic's objects: +16 how many, from +20 on 40 bytes for each, first the name. The name may come more than once
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(cinematic + 16)); ++i)
    {
        if (CompareTexts(text, cinematic + 20 + i * 40) == 0)
            Call(ctx, base, team_object_clear, i);
    }
    return Answer(ctx, base, thread, 0);
})

// Takes away everything that a cinematic has made.
// In scripts: "cinematic_destroy".
H3_REPLACE_INT(822D5C68, hs_cinematic_destroy, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, film_scene_forget);
    return Answer(ctx, base, thread, 0);
})

// Gets the shapes ready that cut off a part of the picture in a shot.
// In scripts: "cinematic_clips_initialize_for_shot".
//   The script gives: {a number}
H3_REPLACE_INT(822D5CA0, hs_cinematic_clips_initialize_for_shot, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_clips_initialize_for_shot, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Takes away the shapes that cut off a part of the picture.
// In scripts: "cinematic_clips_destroy".
H3_REPLACE_INT(822D5D10, hs_cinematic_clips_destroy, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, cinematic_clips_destroy);
    return Answer(ctx, base, thread, 0);
})

// Takes away the lights of a cinematic.
// In scripts: "cinematic_lights_destroy".
H3_REPLACE_INT(822D5DB8, hs_cinematic_lights_destroy, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, cinematic_lights_destroy);
    return Answer(ctx, base, thread, 0);
})

// Lights an object in a cinematic, with a light that was made for it.
// In scripts: "cinematic_light_object".
//   The script gives: {an object, +4 a name, +8 a light, +12 a camera point}
H3_REPLACE_INT(822D5DF0, hs_cinematic_light_object, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t cameraPoint = Load16(arguments + 12);
    const uint32_t name = Load32(arguments + 4);
    const uint32_t object = Load32(arguments);
    const uint32_t scenario = Load32(kScenario);
    const uint32_t light = Load32(arguments + 8);
    // The level's list of lights for cinematics (+1884) has 20 bytes for each, the tag at +16
    if (scenario != 0 && light != kNone)
    {
        const uint32_t lightTag = Load32(Load32(scenario + 1884) + light * 20 + 16);
        if (lightTag != kNone && object != kNone)
        {
            const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
            // The camera point gives the direction: 64 bytes for each point, three angles from +52 on
            if (data != 0 && int16_t(cameraPoint) >= 0 && int16_t(cameraPoint) < int32_t(Load32(scenario + 1084)))
            {
                const uint32_t points = Load32(scenario + 1088);
                const uint32_t offset = Signed16(cameraPoint) << 6;
                const uint32_t point = offset + points;
                ctx.f1.f64 = Real(point + 52);
                ctx.f2.f64 = Real(point + 56);
                ctx.f3.f64 = Real(point + 60);
                Call(ctx, base, matrix4x3_from_angles, frame.Address(0));
                Call(ctx, base, cinematic_light_object, object, name, lightTag, frame.Address(0));
            }
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Turns off a light that a cinematic has on an object.
// In scripts: "cinematic_light_object_off".
//   The script gives: {an object}
H3_REPLACE_INT(822D5EF8, hs_cinematic_light_object_off, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_light_object_off, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Works out the light of all objects of a cinematic anew.
// In scripts: "cinematic_lighting_rebuild_all".
H3_REPLACE_INT(822D5F68, hs_cinematic_lighting_rebuild_all, {
    constexpr uint32_t kObjectBytes = 708;
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto Lights = [&] { return TlsSlot(ctx, tls::kCinematicLights); };
    if (int32_t(Load32(Lights() + 132)) > 0)
    {
        // Each object has 708 bytes: {.., +540 how strong, +544 how light comes from all sides: nine numbers for red, for green and for blue, ..,
        // +652 the object, +656 ..}
        const double full = Real(kOne);
        const uint32_t first = Lights() + 136;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(Lights() + 132)); ++i)
        {
            // Set to nothing, and worked out again from the object's lights
            const uint32_t entry = first + i * kObjectBytes;
            StoreFloat(entry + 540, full);
            SetToZero(entry + 544, 3 * 9 * 4);
            Call(ctx, base, cinematic_lighting_rebuild_all, entry, Load32(entry + 652), entry + 656);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Gives an object of the cinematic, by name.
// In scripts: "cinematic_object_get".
//   The script gives: {a text}
//   The script gets: an object
H3_REPLACE_INT(822D6038, hs_cinematic_object_get, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, cinematic_object_find, Load32(arguments));
    return Answer(ctx, base, thread, result);
})

// Gives a character of the cinematic, by name.
// In scripts: "cinematic_object_get_unit".
//   The script gives: {a text}
//   The script gets: a character or vehicle
H3_REPLACE_INT(822D60A8, hs_cinematic_object_get_unit, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t unit = Call(ctx, base, cinematic_object_get_unit, Load32(arguments));
    return Answer(ctx, base, thread, unit);
})

// Gives a scenery object of the cinematic, by name.
// In scripts: "cinematic_object_get_scenery".
//   The script gives: {a text}
//   The script gets: a scenery object
H3_REPLACE_INT(822D6118, hs_cinematic_object_get_scenery, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t scenery = Call(ctx, base, cinematic_object_get_scenery, Load32(arguments));
    return Answer(ctx, base, thread, scenery);
})

// Gives an effect of the cinematic (a scenery object that is only an effect), by name.
// In scripts: "cinematic_object_get_effect_scenery".
//   The script gives: {a text}
//   The script gets: an effect object
H3_REPLACE_INT(822D6188, hs_cinematic_object_get_effect_scenery, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    constexpr uint32_t kEffectScenery = 0x65667363;  // "efsc"
    const uint32_t text = Load32(arguments), cinematic = TlsSlot(ctx, tls::kCinematicNow);
    const int32_t count = int32_t(Load32(cinematic + 16));
    uint32_t found = kNone;
    for (int32_t i = 0; i < count && found == kNone; ++i)
    {
        // The cinematic's objects, 40 bytes each: first the name, +32 the object, +36 its kind, which has to be right too
        const uint32_t entry = cinematic + 20 + uint32_t(i) * 40;
        if (CompareTexts(text, entry) == 0 && Load32(entry + 36) == kEffectScenery)
            found = Load32(entry + 32);
    }
    return Answer(ctx, base, thread, found);
})

// Puts the camera into the state for a briefing, or out of it.
// In scripts: "camera_set_briefing".
//   The script gives: {yes or no}
H3_REPLACE_INT(822D6280, hs_camera_set_briefing, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + 84, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Gives a cinematic from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_cinematic".
//   The script gives: {a number}
//   The script gets: a cinematic
H3_REPLACE_INT(822D62F8, hs_cinematic_tag_reference_get_cinematic, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, CinematicTag(arguments));
})

// Gives a scene from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_scene".
//   The script gives: {a number, +4 a number}
//   The script gets: a scene
H3_REPLACE_INT(822D6378, hs_cinematic_tag_reference_get_scene, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    return Answer(ctx, base, thread, CinematicSceneTag(arguments));
})

// Gives an effect from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_effect".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
//   The script gets: an effect
H3_REPLACE_INT(822D6440, hs_cinematic_tag_reference_get_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The shot's effects: +80 how many, +84 where, 28 bytes each, the tag at +12
    const uint32_t effect = Load32(arguments + 12), shot = CinematicShot(arguments);
    const uint32_t found = shot != 0 && IsInList(effect, Load32(shot + 80)) ? Load32(Load32(shot + 84) + effect * 28 + 12) : kNone;
    return Answer(ctx, base, thread, found);
})

// Gives a spoken line from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_dialogue".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
//   The script gets: a sound
H3_REPLACE_INT(822D6568, hs_cinematic_tag_reference_get_dialogue, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The shot's spoken lines: +56 how many, +60 where, 36 bytes each, the sound at +12
    const uint32_t line = Load32(arguments + 12), shot = CinematicShot(arguments);
    const uint32_t found = shot != 0 && IsInList(line, Load32(shot + 56)) ? Load32(Load32(shot + 60) + line * 36 + 12) : kNone;
    return Answer(ctx, base, thread, found);
})

// Gives a piece of music from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_music" and "cinematic_tag_reference_get_music_looping".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
//   The script gets: a sound
H3_REPLACE_INT(822D6698, hs_cinematic_tag_reference_get_music_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t shotMusic = Call(ctx, base, cinematic_get_shot_music, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        Load32(arguments + 12));
    return Answer(ctx, base, thread, shotMusic);
})

// Gives a set of animations from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_animation".
//   The script gives: {a number, +4 a number, +8 a number}
//   The script gets: a set of animations
H3_REPLACE_INT(822D6710, hs_cinematic_tag_reference_get_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // The scene's objects: +60 how many, +64 where, 116 bytes each, the animations at +52
    const uint32_t object = Load32(arguments + 8), sceneTag = CinematicSceneTag(arguments);
    uint32_t found = kNone;
    if (sceneTag != kNone && IsInList(object, Load32(TagData(sceneTag) + 60)))
        found = Load32(Load32(TagData(sceneTag) + 64) + object * 116 + 52);
    return Answer(ctx, base, thread, found);
})

// Belongs an object to a cinematic with this many players?
// In scripts: "cinematic_scripting_object_coop_flags_valid".
//   The script gives: {a number, +4 a number, +8 a number}
//   The script gets: yes or no
H3_REPLACE_INT(822D6810, hs_cinematic_scripting_object_coop_flags_valid, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t result = Call(ctx, base, cinematic_scripting_object_coop_flags_valid, Load32(arguments), Load32(arguments + 4),
        Load32(arguments + 8));
    return Answer(ctx, base, thread, FlagAsWord(result));
})

// Fades the picture out at the end of a shot, as the scene says.
// In scripts: "cinematic_scripting_fade_out".
//   The script gives: {a fraction, +4 a fraction, +8 a fraction, +12 a number}
H3_REPLACE_INT(822D6890, hs_cinematic_scripting_fade_out, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    // Not if a script has said "early exit" with the number 2 (+12). Else: the color as red, green and blue, then for how long
    if (Load32(TlsSlot(ctx, tls::kCinematicNow) + 12) != 2)
    {
        ctx.f1.f64 = Real(arguments);
        ctx.f2.f64 = Real(arguments + 4);
        ctx.f3.f64 = Real(arguments + 8);
        Call(ctx, base, blend_start_mode_1, arguments, 0u, 0u, uint32_t(Load16(arguments + 12)));
    }
    return Answer(ctx, base, thread, 0);
})

// Makes an object of a scene.
// In scripts: "cinematic_scripting_create_object".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object of the level}
H3_REPLACE_INT(822D6920, hs_cinematic_scripting_create_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_scripting_create_object, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)));
    return Answer(ctx, base, thread, 0);
})

// Makes an object of a scene that only the cinematic uses.
// In scripts: "cinematic_scripting_create_cinematic_object".
//   The script gives: {a number, +4 a number, +8 a number}
H3_REPLACE_INT(822D6998, hs_cinematic_scripting_create_cinematic_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_scripting_create_cinematic_object, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Plays the animation of an object in a shot.
// In scripts: "cinematic_scripting_start_animation".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object, +16 a name}
H3_REPLACE_INT(822D6A10, hs_cinematic_scripting_start_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_scripting_start_animation, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        Load32(arguments + 12), Load32(arguments + 16));
    return Answer(ctx, base, thread, 0);
})

// Takes away an object of a scene.
// In scripts: "cinematic_scripting_destroy_object".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object}
H3_REPLACE_INT(822D6A90, hs_cinematic_scripting_destroy_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cutscene_prepare_object, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), Load32(arguments + 12));
    return Answer(ctx, base, thread, 0);
})

// Starts an effect of a cinematic's shot.
// In scripts: "cinematic_scripting_start_effect".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number, +16 an object}
H3_REPLACE_INT(822D6B08, hs_cinematic_scripting_start_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments + 16);
    const uint32_t effect = Load32(arguments + 12);
    const uint32_t shot = Load32(arguments + 8);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, Load32(arguments), Load32(arguments + 4));
    // The scene's shots: +72 how many, +76 where, 164 bytes each
    if (scene != 0 && int32_t(shot) >= 0 && int32_t(shot) < int32_t(Load32(scene + 72)))
    {
        const uint32_t shots = Load32(scene + 76);
        const uint32_t offset = shot * 164;
        const uint32_t shotData = offset + shots;
        // The shot's effects: +80 how many, +84 where, 28 bytes each {.., +12 the tag, .., +20 the marker's name}
        if (shotData != 0 && int32_t(effect) >= 0 && int32_t(effect) < int32_t(Load32(shotData + 80)))
        {
            const uint32_t effects = Load32(shotData + 84);
            const uint32_t effectOffset = effect * 28;
            const uint32_t effectData = effects + effectOffset;
            Call(ctx, base, effect_new_on_object_marker, Load32(effectData + 12), object, Load32(effectData + 20));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Begins a piece of music of a shot.
// In scripts: "cinematic_scripting_start_music".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
H3_REPLACE_INT(822D6BF0, hs_cinematic_scripting_start_music, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_scripting_start_music, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        Load32(arguments + 12));
    return Answer(ctx, base, thread, 0);
})

// Starts a line that is spoken in a cinematic's shot.
// In scripts: "cinematic_scripting_start_dialogue".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number, +16 an object}
H3_REPLACE_INT(822D6C68, hs_cinematic_scripting_start_dialogue, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t object = Load32(arguments + 16);
    const uint32_t line = Load32(arguments + 12);
    const uint32_t shot = Load32(arguments + 8);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, Load32(arguments), Load32(arguments + 4));
    // The scene's shots: +72 how many, +76 where, 164 bytes each
    if (scene != 0 && int32_t(shot) >= 0 && int32_t(shot) < int32_t(Load32(scene + 72)))
    {
        const uint32_t shots = Load32(scene + 76);
        const uint32_t offset = shot * 164;
        const uint32_t shotData = offset + shots;
        // The shot's lines: +56 how many, +60 where, 36 bytes each {.., +12 the sound, .., +20 loudness, .., +28 a name, +32 the text}
        if (shotData != 0 && int32_t(line) >= 0 && int32_t(line) < int32_t(Load32(shotData + 56)))
        {
            const uint32_t lines = Load32(shotData + 60);
            const uint32_t lineOffset = line * 36;
            const uint32_t lineData = lines + lineOffset;
            const uint32_t subtitle = Load32(lineData + 32);
            ctx.f1.f64 = Real(lineData + 20);
            Call(ctx, base, scripted_sound_play, Load32(lineData + 12), object, 0u, 0u, 0u, Load32(lineData + 28), frame.Address(0));
            // The written text stays as long as the sound lasts
            ctx.f1.f64 = Real(frame.Address(0));
            Call(ctx, base, cinematic_subtitle, subtitle);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Stops a piece of music of a cinematic's shot.
// In scripts: "cinematic_scripting_stop_music".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
H3_REPLACE_INT(822D6D78, hs_cinematic_scripting_stop_music, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t music = Load32(arguments + 12);
    const uint32_t shot = Load32(arguments + 8);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, Load32(arguments), Load32(arguments + 4));
    // The scene's shots: +72 how many, +76 where, 164 bytes each
    if (scene != 0 && int32_t(shot) >= 0 && int32_t(shot) < int32_t(Load32(scene + 72)))
    {
        const uint32_t shots = Load32(scene + 76);
        const uint32_t offset = shot * 164;
        const uint32_t shotData = offset + shots;
        // The shot's pieces of music: +68 how many, +72 where, 24 bytes each {.., +4 the kind of the tag, .., +16 the tag}
        if (shotData != 0 && int32_t(music) >= 0 && int32_t(music) < int32_t(Load32(shotData + 68)))
        {
            const uint32_t pieces = Load32(shotData + 72);
            const uint32_t pieceOffset = music * 24;
            const uint32_t pieceData = pieces + pieceOffset;
            // Only a long sound ("lsnd") has to be stopped; others end by themselves
            if (Load32(pieceData + 4) == 0x6C736E64)
                Call(ctx, base, sound_looping_stop, Load32(pieceData + 16), 0u);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Makes an object of a scene and plays its animation.
// In scripts: "cinematic_scripting_create_and_animate_object".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object of the level, +16 an object, +20 a name, +24 yes or no}
H3_REPLACE_INT(822D6E68, hs_cinematic_scripting_create_and_animate_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_create_and_animate, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), Load32(arguments + 16), Load32(arguments + 20), uint32_t(Load8(arguments + 24)));
    return Answer(ctx, base, thread, 0);
})

// Makes an object that only the cinematic uses, and plays its animation.
// In scripts: "cinematic_scripting_create_and_animate_cinematic_object".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object, +16 a name, +20 yes or no}
H3_REPLACE_INT(822D6EF0, hs_cinematic_scripting_create_and_animate_cinematic_object, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_create_and_animate, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), kNone,
        Load32(arguments + 12), Load32(arguments + 16), uint32_t(Load8(arguments + 20)));
    return Answer(ctx, base, thread, 0);
})

// Makes an object of a scene that doesn't move by itself.
// In scripts: "cinematic_scripting_create_and_animate_object_no_animation".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object of the level, +16 an object, +20 yes or no}
H3_REPLACE_INT(822D6F78, hs_cinematic_scripting_create_and_animate_object_no_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_create_and_animate, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        uint32_t(Load16(arguments + 12)), Load32(arguments + 16), 0u, uint32_t(Load8(arguments + 20)));
    return Answer(ctx, base, thread, 0);
})

// Makes an object that only the cinematic uses and that doesn't move by itself.
// In scripts: "cinematic_scripting_create_and_animate_cinematic_object_no_animation".
//   The script gives: {a number, +4 a number, +8 a number, +12 an object, +16 yes or no}
H3_REPLACE_INT(822D7000, hs_cinematic_scripting_create_and_animate_cinematic_object_no_animation, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_create_and_animate, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8), kNone,
        Load32(arguments + 12), 0u, uint32_t(Load8(arguments + 16)));
    return Answer(ctx, base, thread, 0);
})

// Starts one of Cortana's appearances in a cinematic's shot.
// In scripts: "cinematic_scripting_play_cortana_effect".
//   The script gives: {a number, +4 a number, +8 a number, +12 a number}
H3_REPLACE_INT(822D7088, hs_cinematic_scripting_play_cortana_effect, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t appearance = Load32(arguments + 12);
    const uint32_t shot = Load32(arguments + 8);
    const uint32_t scene = Call(ctx, base, cinematic_get_scene, Load32(arguments), Load32(arguments + 4));
    // The scene's shots: +72 how many, +76 where, 164 bytes each
    if (scene != 0 && int32_t(shot) >= 0 && int32_t(shot) < int32_t(Load32(scene + 72)))
    {
        const uint32_t shots = Load32(scene + 76);
        const uint32_t offset = shot * 164;
        const uint32_t shotData = offset + shots;
        // The shot's appearances: +104 how many, +108 where, 20 bytes each, the tag at +12
        if (shotData != 0 && int32_t(appearance) >= 0 && int32_t(appearance) < int32_t(Load32(shotData + 104)))
        {
            Call(ctx, base, play_cortana_effect, Load32(Load32(shotData + 108) + appearance * 20 + 12));
            Store8(TlsSlot(ctx, tls::kTextureCamera), 1);
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Plays a film.
// In scripts: "play_bink_movie_from_tag".
//   The script gives: {a film}
H3_REPLACE_INT(822DA2C0, hs_play_bink_movie_from_tag, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, play_bink_movie_from_tag, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Gives an object of a cinematic the same weapon as a player has.
// In scripts: "cinematic_clone_players_weapon".
//   The script gives: {an object, +4 a name, +8 a name}
H3_REPLACE_INT(822DB1B0, hs_cinematic_clone_players_weapon, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_clone_players_weapon, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8));
    return Answer(ctx, base, thread, 0);
})

// Lets the things that hang on an object move with it, for a cinematic.
// In scripts: "cinematic_move_attached_objects".
//   The script gives: {an object, +4 a name, +8 a name, +12 a name}
H3_REPLACE_INT(822DB228, hs_cinematic_move_attached_objects, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_move_attached_objects, Load32(arguments), Load32(arguments + 4), Load32(arguments + 8),
        Load32(arguments + 12));
    return Answer(ctx, base, thread, 0);
})

// The closing cinematic begins.
// In scripts: "cinematic_outro_start".
// (name unconfirmed)
H3_REPLACE_INT(822DB3C0, hs_cinematic_outro_start, {
    const uint32_t thread = ctx.r4.u32;
    if (int32_t(Load32(TlsSlot(ctx, tls::kGameSave))) < 4)
    {
        Store32(TlsSlot(ctx, tls::kGameSave), 4);
        Store32(TlsSlot(ctx, tls::kGameSave) + 4, 0);
        Store32(TlsSlot(ctx, tls::kGameSave) + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store32(TlsSlot(ctx, tls::kGameSave) + 12, 0);
    }
    return Answer(ctx, base, thread, 0);
})

// Turns the small sounds of the surroundings on or off in a cinematic.
// In scripts: "cinematic_enable_ambience_details".
//   The script gives: {yes or no}
// (name unconfirmed)
H3_REPLACE_INT(822DB428, hs_cinematic_enable_ambience_details, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Store8(TlsSlot(ctx, tls::kGameSound) + 336, Load8(arguments));
    return Answer(ctx, base, thread, 0);
})

// Turns the shadows of the level's own light on in a cinematic.
// In scripts: "cinematic_lightmap_shadow_enable".
// (name unconfirmed)
H3_REPLACE_INT(822DBAD0, hs_cinematic_lightmap_shadow_enable, {
    const uint32_t thread = ctx.r4.u32;
    Store8(kLightmapShadowsAreOff, 0);
    return Answer(ctx, base, thread, 0);
})

// Does a player see through a camera behind the character?
// In scripts: "get_camera_third_person".
//   The script gives: {a number}
//   The script gets: yes or no
H3_REPLACE_INT(822DC818, hs_get_camera_third_person, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t number = Load32(arguments);
    const uint32_t value = Load32(number * 12 + TlsSlot(ctx, tls::kDirectors) + 1412);
    return Answer(ctx, base, thread, FlagAsWord(((value - 1) == 0 ? 1u : 0u)));
})

// Loads a film that will be needed soon.
// In scripts: "predict_bink_movie_from_tag".
//   The script gives: {a film}
H3_REPLACE_INT(822DCA28, hs_predict_bink_movie_from_tag, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, predict_bink_movie_from_tag, kPlace, Load32(arguments), 4096u);
    return Answer(ctx, base, thread, 0);
})

// Chooses how a player's camera works.
// In scripts: "camera_set_mode".
//   The script gives: {a number, +4 a number}
H3_REPLACE_INT(822DCAA8, hs_camera_set_mode, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, director_set_camera, Load32(arguments) * 352 + TlsSlot(ctx, tls::kDirectors), Load32(arguments + 4), 0u, 0u);
    return Answer(ctx, base, thread, 0);
})

// Puts the camera that flies freely at a camera point.
// In scripts: "camera_set_flying_cam_at_point".
//   The script gives: {a number, +4 a camera point}
H3_REPLACE_INT(822DCB38, hs_camera_set_flying_cam_at_point, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t cameraPoint = SignedShort(arguments + 4);
    // The level's camera points: 64 bytes each, the place at +40, three angles at +52
    if (cameraPoint != kNone)
    {
        const uint32_t player = Load32(arguments);
        const uint32_t points = Load32(Load32(kScenario) + 1088);
        const uint32_t offset = cameraPoint << 6;
        const uint32_t point = points + offset;
        // The angles become two directions: forward and up
        Call(ctx, base, angles_to_forward_and_up, frame.Address(0), frame.Address(16), point + 52);
        ctx.f1.f64 = Real(kZero);
        const uint32_t cameraOffset = player * 352;
        const uint32_t director = cameraOffset + TlsSlot(ctx, tls::kDirectors);
        // Each player has 352 bytes for the camera. Kind 2 is the one that flies freely
        Call(ctx, base, director_set_camera, director, 2u, 0u, 0u);
        const uint32_t camera = director + 4;
        // The camera's own functions: first where it is, then where it looks
        CallIndirect(ctx, base, Load32(Load32(director + 4) + 20), camera, point + 40);
        CallIndirect(ctx, base, Load32(Load32(director + 4) + 24), camera, frame.Address(0));
    }
    return Answer(ctx, base, thread, 0);
})

// Loads what a cinematic needs.
// In scripts: "cinematic_zone_activate".
//   The script gives: {a number}
H3_REPLACE_INT(822DD2A8, hs_cinematic_zone_activate, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Work out the command's arguments; 0 = they aren't ready yet, and the script waits
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t cinematic = Load32(arguments);
    const uint32_t setNumber = Load32(kZoneSet);
    // Only those that belong to the loaded set of parts (36 bytes for each set, one bit for each cinematic at +24)
    const uint32_t cinematicsOfSet = setNumber != kNone ? Load32(Load32(Load32(kScenario) + 88) + setNumber * 36 + 24) : 0;
    const uint32_t bit = ShiftBit(cinematic);
    // Notes it as "to be added", and it isn't "to be removed" any more
    if ((bit & cinematicsOfSet) != 0 && (bit & Load32(kActiveCinematics)) == 0)
    {
        const uint32_t oldAdd = Load32(kMainCinematicsToAdd);
        Store32(kMainCinematicsToAdd, bit | oldAdd);
        const uint32_t oldRemove = Load32(kMainCinematicsToRemove);
        const uint32_t newRemove = oldRemove & ~bit;
        Store32(kMainCinematicsToRemove, newRemove);
        // If there is anything left to do, the main loop shall do it
        const uint32_t nothingToDo = Load32(kMainZonesToRemove) != 0 || Load32(kMainZonesToAdd) != 0 || newRemove != 0 || (bit | oldAdd) != 0
            ? 0u : 1u;
        Store8(kMainWishZones, (nothingToDo == 0 ? 1u : 0u));
    }
    return Answer(ctx, base, thread, 0);
})

// Lets go of what a cinematic has loaded.
// In scripts: "cinematic_scripting_clean_up" and "cinematic_zone_deactivate".
//   The script gives: {a number}
H3_REPLACE_INT(822DD3D0, hs_cinematic_zone_deactivate_etc, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, main_reason_bit_set, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Loads what a cinematic needs, for the developers.
// In scripts: "cinematic_zone_activate_for_debugging".
//   The script gives: {a number}
H3_REPLACE_INT(822DD6A0, hs_cinematic_zone_activate_for_debugging, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    Call(ctx, base, cinematic_zone_activate_for_debugging, Load32(arguments));
    return Answer(ctx, base, thread, 0);
})

// Gives a film from the list that a cinematic's scripts use.
// In scripts: "cinematic_tag_reference_get_bink".
//   The script gives: {a number}
//   The script gets: a film
H3_REPLACE_INT(822DDA98, hs_cinematic_tag_reference_get_bink, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t cinematic = CinematicTag(arguments);
    return Answer(ctx, base, thread, cinematic != kNone ? Load32(TagData(cinematic) + 100) : kNone);
})

// Gives a scene from the list of Cortana's appearances.
// In scripts: "cortana_tag_reference_get_scene".
//   The script gives: {a number}
//   The script gets: a scene
H3_REPLACE_INT(822DDD80, hs_cortana_tag_reference_get_scene, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t value = Load32(TlsSlot(ctx, tls::kCortanaEffect));
    const uint32_t chosen = value != kNone ? Load32(TagData(value) + 72) : kNone;
    return Answer(ctx, base, thread, chosen);
})

// Shows a new objective as a title during the game.
// In scripts: "cinematic_set_chud_objective".
//   The script gives: {a title}
H3_REPLACE_INT(822DDF10, hs_cinematic_set_chud_objective, {
    const uint32_t thread = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 544);
    const uint32_t arguments = ScriptArguments(ctx, base, ctx.r3.u32, thread, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t title = SignedShort(arguments);
    const uint32_t scenario = Load32(kScenario);
    // The level's titles: +1096 how many, +1100 where, 40 bytes each; their texts are in the list at +1136
    if (int32_t(title) >= 0 && int32_t(title) < int32_t(Load32(scenario + 1096)))
    {
        const uint32_t texts = Load32(scenario + 1136);
        const uint32_t titles = Load32(scenario + 1100);
        if (texts != kNone)
        {
            const uint32_t offset = title * 40;
            const uint32_t titleData = offset + titles;
            const uint32_t name = Load32(titleData);
            Store16(frame.Address(0), 0);
            // Looks the text up in the player's language, and shows it for as long as the title says (+32)
            Call(ctx, base, text_list_find, texts, name, frame.Address(0));
            ctx.f1.f64 = Real(titleData + 32);
            Call(ctx, base, chud_show_objective, frame.Address(0));
        }
    }
    return Answer(ctx, base, thread, 0);
})

// Ends one of Cortana's appearances.
// In scripts: "cortana_effect_kill".
// (name unconfirmed)
H3_REPLACE_INT(822DE380, hs_cortana_effect_kill, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, script_menu_end);
    return Answer(ctx, base, thread, 0);
})

// Ends a film.
// In scripts: "stop_bink_movie".
H3_REPLACE_INT(822DE688, hs_stop_bink_movie, {
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, movie_end);
    return Answer(ctx, base, thread, 0);
})

// Plays the credits; they can't be skipped.
// In scripts: "play_credits_unskippable".
H3_REPLACE_INT(822DE6C0, hs_play_credits_unskippable, {
    constexpr uint32_t kCredits = 0x8204E01C, kFileName = 0x8204E048;
    const uint32_t thread = ctx.r4.u32;
    GuestFrame frame(ctx, base, 288);
    Store8(frame.Address(0), 0);
    // The file's name: d:\\bink\\credits_60.bik
    Call(ctx, base, text_print_256, frame.Address(0), kFileName, kCredits, 60u);
    const uint32_t isThere = Call(ctx, base, predict_bink_movie_from_tag, frame.Address(0), kNone, 1052u);
    // Only if the file is there
    if (True(isThere))
    {
        Call(ctx, base, film_begin_loading);
        Store32(kMovieIsWanted, 1);
        Call(ctx, base, movie_begin, 1052u);
    }
    Store8(kMovieCantBeSkipped, 1);
    return Answer(ctx, base, thread, 0);
})
