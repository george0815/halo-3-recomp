// Functions for the catalogue of stored files, for sounds and their effects, for the cameras (of scripts, of films, and those that
// follow a player), for teleporters, and for the notes that players see during a match.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cache/stored_file.h"
#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_objects.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"
#include "types/motor_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088CD0, player_mapping_get_appearance);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(82089490, latched_value_get_word);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208B418, output_user_count_clamped);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E468, breakable_surface_set_get);
H3_GAME_FUNCTION(8209E520, structure_bsp_get_breakable_surface_set_count);
H3_GAME_FUNCTION(8209E7E0, place_is_blocked);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B0B70, thread_hash_table_add);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(82102AC0, animation_state_seconds_get);
H3_GAME_FUNCTION(8210FC30, orientation_interpolate);
H3_GAME_FUNCTION(82122D90, structure_summary_get);
H3_GAME_FUNCTION(8212A658, controller_is_taken);
H3_GAME_FUNCTION(8212AC98, director_update_camera);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(8212B8F8, vector3d_in_world_bounds);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(82134490, list_line_set_text);
H3_GAME_FUNCTION(82139C80, voice_set_effect_values);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(8219A608, ascii_strnicmp);
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BF918, text_list_find);
H3_GAME_FUNCTION(821BF968, string_list_get_text);
H3_GAME_FUNCTION(821E5090, allocation_is_live);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821EC210, data_make_without_entries);
H3_GAME_FUNCTION(821EC3F8, data_connect);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(822063D8, game_engine_note_teams);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(8220C140, multiplayer_text_get);
H3_GAME_FUNCTION(8220C4A0, rules_player_set_state);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(82211CF8, latched_value_get_real);
H3_GAME_FUNCTION(82215358, game_counts_and_is_shown);
H3_GAME_FUNCTION(82226918, point_push_out_of_camera_walls);
H3_GAME_FUNCTION(822472F8, match_get_rounds_completed);
H3_GAME_FUNCTION(8224EF98, text_fill_in_parts);
H3_GAME_FUNCTION(82250160, game_get_rules);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(82278360, engine_choose_teams);
H3_GAME_FUNCTION(82278530, match_update_teams);
H3_GAME_FUNCTION(8227B730, match_players_may_spawn_bits);
H3_GAME_FUNCTION(82282838, content_catalogue_ready);
H3_GAME_FUNCTION(82282F70, content_kind_from_file_name);
H3_GAME_FUNCTION(822847D0, content_file_let_go);
H3_GAME_FUNCTION(82284EF0, stored_file_works_end);
H3_GAME_FUNCTION(82285448, stored_file_get_entry);
H3_GAME_FUNCTION(82285770, content_catalogue_give_entries_back);
H3_GAME_FUNCTION(82285AA0, shared_heap_free);
H3_GAME_FUNCTION(82285DD0, heap_allocate);
H3_GAME_FUNCTION(82286040, offset_list_unlink);
H3_GAME_FUNCTION(82286E08, cache_delete_entry);
H3_GAME_FUNCTION(82287AD0, sound_make_wall_effects);
H3_GAME_FUNCTION(8228AAF0, level_ball_touches_shape);
H3_GAME_FUNCTION(8228B3E8, solid_things_collect);
H3_GAME_FUNCTION(8228C3C0, ball_move_until_hit);
H3_GAME_FUNCTION(8228CD58, collision_surfaces_collect);
H3_GAME_FUNCTION(8228CF50, surfaces_get_way_out);
H3_GAME_FUNCTION(8228DA88, loudspeaker_say);
H3_GAME_FUNCTION(82290EE0, matrix_apply_scenario_camera_point);
H3_GAME_FUNCTION(82293A08, director_change_camera);
H3_GAME_FUNCTION(82296420, camera_angles_make_valid);
H3_GAME_FUNCTION(8229AE90, points_take_from_results);
H3_GAME_FUNCTION(8229D638, teleporter_lets_through);
H3_GAME_FUNCTION(8229DA00, teleporter_exit_is_blocked);
H3_GAME_FUNCTION(8229E060, teleporters_initialize);
H3_GAME_FUNCTION(822A0928, note_play_sound);
H3_GAME_FUNCTION(822A2F60, bomb_match_find_goal);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822E3F48, flag_show_sudden_death);
H3_GAME_FUNCTION(822F61F8, content_file_note);
H3_GAME_FUNCTION(822F6640, content_entry_close);
H3_GAME_FUNCTION(822F6900, content_entry_get_reference);
H3_GAME_FUNCTION(822F69B8, content_entry_get_file);
H3_GAME_FUNCTION(822F6AC8, content_entry_get_root);
H3_GAME_FUNCTION(822F6CB0, content_entry_check_head);
H3_GAME_FUNCTION(822F7A00, sound_effect_functions_find);
H3_GAME_FUNCTION(822F7D08, sound_effect_library_load);
H3_GAME_FUNCTION(822F8A40, frame_block_ring_make);
H3_GAME_FUNCTION(822F9058, sound_mix_settings_clear);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FC740, animation_graph_find_keyed_entry);
H3_GAME_FUNCTION(822FCBB8, animation_get_bone_matrix);
H3_GAME_FUNCTION(82301B60, pose_mix_animation);
H3_GAME_FUNCTION(82351E38, player_is_in_area);
H3_GAME_FUNCTION(8239D880, multiplayer_color_get);
H3_GAME_FUNCTION(823A96C0, game_engine_share_rules);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9970, game_statistics_share);
H3_GAME_FUNCTION(823A9ED0, game_player_state_share);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8247AB80, ui_message_store);
H3_GAME_FUNCTION(8247ACD0, chud_note_medal);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(826C0648, XAudioRegisterEffects);
H3_GAME_FUNCTION(826C06D8, XAudioCreateSourceVoice);
H3_GAME_FUNCTION(826C0738, XAudioCreateSubmixVoice);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace actions = h3::native::actions;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::atomics;
    namespace stored_file = h3::native::cache::stored_file;
    using stored_file::ReleaseCatalogues;
    using stored_file::TakeCatalogues;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNumber0_36 = 0x820009D8;  // 0.36
    constexpr uint32_t kMinusQuarterTurn = 0x82000A18;  // -1.5708
    constexpr uint32_t kMostInByte = 0x82000A2C;  // 255
    constexpr uint32_t kMostInSignedByte = 0x82000A40;  // 127
    constexpr uint32_t kLeastInSignedByte = 0x82000A88;  // -127
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // 1.5708
    constexpr uint32_t kNumber1_49226 = 0x82000AB4;  // 1.49226
    constexpr uint32_t kPerWholeWord = 0x82000B34;  // 0.000015259022: 1.5259e-05
    constexpr uint32_t kSixth = 0x82000B5C;  // 0.166667
    constexpr uint32_t kData00C80 = 0x82000C80;  // numbers at a fixed place
    constexpr uint32_t kSquareRoot = 0x82000CE0;  // 0.5 (a double): to the power of a half
    constexpr uint32_t kSixteenth = 0x82001094;  // 0.0625
    constexpr uint32_t kNumberMinus1_49226 = 0x820018E4;  // -1.49226
    constexpr uint32_t kFunctions01F90 = 0x82001F90;  // the functions of a kind of object
    constexpr uint32_t kNumber1_1 = 0x820224F4;  // 1.1
    constexpr uint32_t kThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kThreeTenths = 0x82022518;  // 0.3
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kHundred = 0x82022BA4;  // 100
    constexpr uint32_t kFive = 0x82024264;  // 5
    constexpr uint32_t kTwoThousand = 0x82024904;  // 2000
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kDegree = 0x82024FD4;  // 0.0174533
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kNineTenths = 0x820265BC;  // 0.9
    constexpr uint32_t kNumber1_4 = 0x82028EF4;  // 1.4
    constexpr uint32_t kThirtieth = 0x8202AED4;  // 0.0333333
    constexpr uint32_t kThirty = 0x8202AF7C;  // 30
    constexpr uint32_t kThreeTwentieths = 0x8202B10C;  // 0.15
    constexpr uint32_t kTwenty = 0x82032900;  // 20
    constexpr uint32_t kFilmCameraSpeeds = 0x82032EB4;  // 1, 5, 20, 40, 100: the speeds that one can choose for the camera of a film
    constexpr uint32_t k256 = 0x820332B0;  // 256
    constexpr uint32_t kTextMixL360 = 0x82033384;  // the text "mix_l360"
    constexpr uint32_t kTextObstrQn = 0x82033390;  // the text "obstr_qn"
    constexpr uint32_t kTextOcclQn = 0x8203339C;  // the text "occl_qn"
    constexpr uint32_t kTextRadioQn = 0x820333A4;  // the text "radio_qn"
    constexpr uint32_t kHundredth = 0x820334A8;  // 0.01
    constexpr uint32_t kFifty = 0x82033B90;  // 50
    constexpr uint32_t kQuarter = 0x82033BC0;  // 0.25
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // 0, the second number of the vector 0 0 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;  // 0, the third number of the vector 0 0 0
    constexpr uint32_t kNoTurn = 0x8203AAA8;  // the four numbers of a rotation that turns nothing: 0 0 0 1
    constexpr uint32_t kUp = 0x8203AAE4;  // the direction 0 0 1
    constexpr uint32_t kDownwards = 0x8203AB18;  // 0, 0, -1
    constexpr uint32_t kFlatAxes = 0x8203AB30;  // which two axes are left without each of them, in both orders: 6 times 3 numbers of 16 bits
    constexpr uint32_t kData3E030 = 0x8203E030;  // numbers at a fixed place
    constexpr uint32_t kText0D = 0x8203E038;  // the text "0%d"
    constexpr uint32_t kTextSS = 0x8203E040;  // the text "%s:%s"
    constexpr uint32_t kCatalogueName = 0x82040CDC;  // the name of the list of entries, "content items"
    constexpr uint32_t kData587A8 = 0x820587A8;  // numbers at a fixed place
    constexpr uint32_t kOneAndThreeQuarters = 0x82058A54;  // 1.75
    constexpr uint32_t kNumber0_0005 = 0x82058B88;  // 0.0005
    constexpr uint32_t kNumberMinus0_08 = 0x82058B8C;  // -0.08
    constexpr uint32_t kNumber0_970874 = 0x82058B90;  // 0.970874
    constexpr uint32_t kNumber1_03 = 0x82058B94;  // 1.03
    constexpr uint32_t kNumber1_26 = 0x82058C68;  // 1.26
    constexpr uint32_t kNumber0_88 = 0x82058C6C;  // 0.88
    constexpr uint32_t kNumber0_54 = 0x82058C70;  // 0.54
    constexpr uint32_t kNumberMinus0_33 = 0x82058C74;  // -0.33
    constexpr uint32_t kNumber0_57 = 0x82058C78;  // 0.57
    constexpr uint32_t kCameraKinds = 0x82744618;  // the two kinds of cameras of a film: 2 it flies, 0 it is with a player
    constexpr uint32_t kResourceKinds = 0x82746030;  // the kinds of resources, with the functions that belong to them
    constexpr uint32_t kUsualPictureWidth = 0x82761454;  // 1.22173 (70 degrees): how wide the camera usually sees
    constexpr uint32_t kNarrowestPicture = 0x827939DC;  // 0.0174533 (1 degree)
    constexpr uint32_t kWidestPicture = 0x827939E0;  // 2.61799 (150 degrees)
    constexpr uint32_t kSoundEffectE3774 = 0x827E3774;  // data of the effects for sounds
    constexpr uint32_t kFilmCameraSpeed = 0x828C4298;  // which one is chosen
    constexpr uint32_t kCameraRiseCurve = 0x828C4300;  // along which curve the camera gets faster while it rises or sinks
    constexpr uint32_t kDataC43BB = 0x828C43BB;  // numbers at a fixed place
    constexpr uint32_t kSharedHeapLockDepth = 0x82949E80;  // how many times its lock is taken
    constexpr uint32_t kSharedHeapLock = 0x82949E84;  // the lock for that memory
    constexpr uint32_t kSoundE1604 = 0x829E1604;  // data of the sounds
    constexpr uint32_t kSoundE4B18 = 0x829E4B18;  // data of the sounds
    constexpr uint32_t kFilteredMix = 0x829E4B98;  // the mix of four channels with a filter
    constexpr uint32_t kSoundE4BA0 = 0x829E4BA0;  // data of the sounds
    constexpr uint32_t kSoundE4BA4 = 0x829E4BA4;  // data of the sounds
    constexpr uint32_t kRadioVoiceMix = 0x829E4BA8;  // the mix that distorts a voice from the radio
    constexpr uint32_t kRadioMix = 0x829E4BAC;  // the mix that sends it to the left, the right and the middle
    constexpr uint32_t kSoundE4BC8 = 0x829E4BC8;  // data of the sounds
    constexpr uint32_t kSoundE4BD0 = 0x829E4BD0;  // data of the sounds
    constexpr uint32_t kSoundE4BD8 = 0x829E4BD8;  // data of the sounds
    // for each controller: how fast it turns up and down, in degrees per second (the next one is 52 bytes further)
    constexpr uint32_t kTurnUpSpeeds = 0x829E74A4;
    constexpr uint32_t kRightTrigger = 0x829E757C;  // the right trigger
    constexpr uint32_t kArrowDown = 0x829E7594;  // down on the cross
    constexpr uint32_t kLeftShoulder = 0x829E7618;  // the left button at the front
    constexpr uint32_t kRightShoulder = 0x829E7624;  // the right button at the front
    constexpr uint32_t kStickAhead = 0x829E7654;  // the stick for walking: ahead and back, -1 to 1
    constexpr uint32_t kStickAside = 0x829E7658;  // the same: to the side
    constexpr uint32_t kStickAround = 0x829E765C;  // the stick for looking: to the side
    constexpr uint32_t kStickUp = 0x829E7660;  // the same: up and down
    constexpr uint32_t kLineTestCameraHow = 0x82F03B70;  // the second word that says what stops the line of a camera

    // For the two functions with which the camera of scripts moves softly
    // The first user of this console who plays, or NONE
    uint32_t FirstUserWhoPlays(const PPCContext& ctx)
    {
        const uint32_t players = TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184;
        for (uint32_t user = 0; user < 4; ++user)
            if (Load32(players + user * 4) != kNone)
                return user;
        return kNone;
    }
    // Where the player's view is and how it is turned (a quaternion, four numbers), at two places of the scripted camera's data. Without a
    // view (0): the middle of the level, not turned. scratch has room for a matrix {the size, +4 how it is turned, +40 the place}
    uint32_t NoteView(PPCContext& ctx, uint8_t* base, uint32_t view, uint32_t scratch, uint32_t placeAt, uint32_t turnAt)
    {
        const auto Camera = [&](uint32_t at) { return TlsSlot(ctx, tls::kScriptedCamera) + at; };
        if (view == 0)
        {
            Copy(Camera(turnAt), kNoTurn, 16);
            Copy(Camera(placeAt), kZeroVector, 12);
            return view;
        }
        Copy(Camera(placeAt), view, 12);
        Call(ctx, base, matrix4x3_from_forward_and_up, scratch, view + 40, view + 52);
        Copy(scratch + 40, kZeroVector, 12);
        return Call(ctx, base, matrix3x3_to_quaternion, scratch + 4, Camera(turnAt));
    }
    // Notes how long the camera's way takes, in ticks of the game, and which way it is. (The numbers go through the stack, as in the original)
    void NoteWay(PPCContext& ctx, uint32_t scratch, double seconds, uint32_t way)
    {
        const uint32_t rate = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(scratch, uint64_t(int64_t(int32_t(rate))));
        Store32(scratch, ToWhole(Single(ToReal(rate) * seconds + Real(kHalf))));
        const uint32_t ticks = Load32(scratch);
        Store64(scratch, uint64_t(int64_t(int32_t(ticks))));
        StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 108, ToReal(ticks));
        Store16(TlsSlot(ctx, tls::kScriptedCamera) + 104, way);
    }
    constexpr uint32_t kFromPlayerToScene = 1, kBackToPlayer = 2;  // the two ways

    // Does something with a stored file while no other thread may change the catalogue. use(entry) gets what the catalogue knows about the file.
    // Gives back what it gives, or 0 if the catalogue isn't in use any more or doesn't know the file
    template <class Use>
    uint32_t UseStoredFile(PPCContext& ctx, uint8_t* base, uint32_t catalogue, uint32_t file, const Use& use)
    {
        TakeCatalogues(ctx, base);
        uint32_t answer = 0;
        if (True(Call(ctx, base, allocation_is_live, catalogue)))
            if (const uint32_t entry = Call(ctx, base, stored_file_get_entry, catalogue, file); entry != 0)
                answer = use(entry);
        ReleaseCatalogues(ctx, base);
        return answer;
    }
}

// Gives the path of a stored file.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 path: gets the path
//   Out: r3 = 1 if it has one, else 0
H3_REPLACE_INT(82284CC0, content_file_get_path, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, path = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    Store8(path, 0);
    return UseStoredFile(ctx, base, catalogue, file, [&](uint32_t entry) {
        Call(ctx, base, content_entry_get_root, entry, path, 0u, 1u);
        return Load8(path) != 0 ? 1u : 0u;
    });
})

// Gives the reference to a stored file, with which it can be opened.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//        r5 place: gets the reference
//   Out: r3 = 1 if it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(82284D70, content_file_get_place, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32, place = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    return UseStoredFile(ctx, base, catalogue, file, [&](uint32_t entry) { return Call(ctx, base, content_entry_get_file, entry, place); });
})

// Closes a user's catalogue: ends the work that goes on, gives the entries back, and has it read again when its turn comes.
//   In:  r3 the catalogue
//   Out: r3 = what the list of the work gives
// (name unconfirmed)
H3_REPLACE_INT(82284FF0, content_catalogue_close, {
    const uint32_t catalogue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Bit 1 off: it isn't read any more
    Store32(catalogue + 664, Load32(catalogue + 664) & 0xFFFFFFFD);
    const uint32_t isLive = Call(ctx, base, allocation_is_live, catalogue);
    if (!True(isLive))
        return 0;
    // End what is being done with its files, and wait for it
    Call(ctx, base, stored_file_works_end, catalogue, 0u, 1u);
    // From here on, no other thread may change it
    TakeCatalogues(ctx, base);
    Call(ctx, base, content_catalogue_give_entries_back, catalogue);
    const uint32_t user = Load32(catalogue);
    uint32_t mark = 0;
    // The number of the user's sign-in now (40 bytes for each of the four): it tells later whether it is still the same user
    const uint32_t memoryOffset = user * 40;
    if (user <= 3 && (memoryOffset + kSignInWork) != 0)
        mark = Load32(kSignInWorkMark + memoryOffset);
    else
        mark = 0xCACACACA;
    // Describe the work
    Store32(catalogue + 628, catalogue);
    Store32(catalogue + 632, user);
    Store32(catalogue + 636, 0);
    Store32(catalogue + 640, mark);
    Store32(catalogue + 648, 0);
    Store32(catalogue + 652, 0);
    // The list of work reads the catalogue again when its turn comes
    const uint32_t wasAdded = Call(ctx, base, shared_places_add, catalogue + 616);
    ReleaseCatalogues(ctx, base);
    return wasAdded;
})

// Lets go of all levels in a catalogue that aren't in a list.
//   In:  r3 the catalogue
//        r4 campaigns: the campaigns of the levels in the list
//        r5 maps: the levels in the list
//        r6 count: how many they are
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82285110, content_catalogue_let_others_go, {
    const uint32_t catalogue = ctx.r3.u32, campaigns = ctx.r4.u32, maps = ctx.r5.u32, count = ctx.r6.u32;
    GuestFrame frame(ctx, base, 608);
    constexpr uint32_t kPathSize = 256;
    // {the entry, +4 the table, +8 its number, +12 ..}, and the names of two files
    const uint32_t search = frame.Address(0), itsName = frame.Address(16), mapName = frame.Address(272);
    // From here on, no other thread may change it
    TakeCatalogues(ctx, base);
    if (True(Call(ctx, base, allocation_is_live, catalogue)) && True(Call(ctx, base, content_catalogue_ready, catalogue)))
    {
        // Does a file belong to one of these levels? Then its name is a part of the name of the level's file
        const auto IsInList = [&] {
            for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            {
                Call(ctx, base, map_get_file_name, Load32(campaigns + i * 4), Load32(maps + i * 4), mapName, kPathSize);
                if (Call(ctx, base, csstrstr, mapName, itsName) != 0)
                    return true;
            }
            return false;
        };
        // Go through all entries of the table that are in use
        const auto FindNext = [&] {
            Store32(search, Call(ctx, base, data_iterator_next, search + 4));
            return Load32(search);
        };
        Store32(search + 4, Load32(catalogue + 4));
        Store32(search + 12, kNone);
        Store32(search + 8, kNone);
        for (uint32_t entry = FindNext(); entry != 0; entry = FindNext())
        {
            // Only files that nobody uses
            if (Load32(entry + 8) != 0)
                continue;
            Call(ctx, base, content_entry_get_root, entry, itsName, 0u, 0u);
            if (!IsInList())
                Call(ctx, base, content_file_let_go, catalogue, Load32(search + 8), 1u);
        }
    }
    return ReleaseCatalogues(ctx, base);
})

// Fills a user's catalogue with the files that were found on the storages.
//   In:  r3 the catalogue
//        r4 found: what was found: first the ones with 308 bytes each
//        r5 firstCount: how many files of the first kind there are
//        r6 secondCount: how many there are of the second kind
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82285260, content_catalogue_load, {
    constexpr uint32_t kLock = 21, kPlaces = 151, kEntrySize = 576, kFoundSize = 308, kKinds = 14;
    constexpr uint32_t kIsEmpty = 1 << 1;  // a bit of the list of the entries
    const uint32_t catalogue = ctx.r3.u32, found = ctx.r4.u32, firstCount = ctx.r5.u32, count = firstCount + ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    Call(ctx, base, lock_take, kLock);
    // The files take the place of what was found: their entries are made in the same memory
    const uint32_t list = Load32(catalogue + 4);
    Store32(catalogue + 8, found);
    if (list == 0)
        Store32(catalogue + 4, Call(ctx, base, data_make_without_entries, kCatalogueName, kPlaces, kEntrySize, 0u, kContentMemory));
    else if (const uint32_t bits = Load16(list + 42); (bits & kIsEmpty) == 0)
    {
        // Empty the old list
        Store32(list + 68, 0);
        Store32(list + 76, 0);
        Store8(list + 41, 0);
        Store16(list + 42, bits | kIsEmpty);
    }

    if (True(Call(ctx, base, allocation_is_live, catalogue)) && Load32(catalogue + 4) != 0)
    {
        // Make an entry for each file. An entry is bigger than what was found about the file, so it begins with the last one: that way
        // nothing is overwritten before it was read
        for (uint32_t i = count; int32_t(i) > 0;)
        {
            --i;
            const uint32_t file = found + i * kFoundSize, entry = Load32(catalogue + 8) + i * kEntrySize;
            if (int32_t(i) >= int32_t(firstCount))
                Call(ctx, base, content_file_note, entry, 0u, catalogue, file);
            else if (const uint32_t kind = Call(ctx, base, content_kind_from_file_name, file + 264); kind <= kKinds)
                Call(ctx, base, content_file_note, entry, kind, catalogue, file);
            Store16(entry, kNone);
        }
        // The places behind them stay empty
        if (int32_t(count) > 0 && int32_t(kPlaces - count) > 0)
            Call(ctx, base, memory_fill, Load32(catalogue + 8) + count * kEntrySize, 0u, (kPlaces - count) * kEntrySize);
        if (const uint32_t newList = Load32(catalogue + 4); newList != 0)
            Call(ctx, base, data_connect, newList, kPlaces, Load32(catalogue + 8));
    }
    return ReleaseCatalogues(ctx, base);
})

// Looks for the file that belongs to a reference to a file.
//   In:  r3 the catalogue
//        r4 wanted: the reference {.., +4 (2 bytes) bits, +6 (2 bytes) the place, +8 the name}
//        r5 file: gets the handle, or kNone
//   Out: r3 = the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(822854A0, content_catalogue_find_reference, {
    constexpr uint32_t kBits = 4, kPlace = 6, kName = 8, kIsByPath = 1 << 0;  // a reference (256 bytes)
    constexpr uint32_t kWholePath = 13, kPathSize = 256;
    const uint32_t catalogue = ctx.r3.u32, wanted = ctx.r4.u32, file = ctx.r5.u32;
    GuestFrame frame(ctx, base, 864);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4), reference = frame.Address(16);
    const uint32_t path = frame.Address(288), wantedPath = frame.Address(544);
    const bool isByPath = (Load16(wanted + kBits) & kIsByPath) != 0;
    Store32(file, kNone);
    if (!True(Call(ctx, base, allocation_is_live, catalogue)) || !True(Call(ctx, base, content_catalogue_ready, catalogue)))
        return 0;

    const auto IsWanted = [&] {
        if (isByPath)
        {
            // Compare the whole paths, as far as the entry's one goes
            Call(ctx, base, file_reference_get_path, reference, kWholePath, path);
            uint32_t length = 0;
            while (length < kPathSize && Load8(path + length) != 0)
                ++length;
            return Call(ctx, base, ascii_strnicmp, path, wantedPath, length) == 0;
        }
        // Compare the place and the name
        if (Short(reference + kPlace) != Short(wanted + kPlace))
            return false;
        uint32_t i = 0;
        while (Load8(reference + kName + i) != 0 && Load8(reference + kName + i) == Load8(wanted + kName + i))
            ++i;
        return Load8(reference + kName + i) == Load8(wanted + kName + i);
    };
    // Go through all entries of the table that are in use
    Call(ctx, base, file_reference_get_path, wanted, kWholePath, wantedPath);
    BeginTableSearch(search, Load32(catalogue + 4));
    while (true)
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(entryAt, entry);
        if (entry == 0)
            return 0;
        if (stored_file::IsUsed(entry) && True(Call(ctx, base, content_entry_get_reference, entry, reference)) && IsWanted())
        {
            Store32(file, Load32(search + 4));  // its handle
            return entry;
        }
    }
})

// Checks the beginning of a stored file, which says what it is, and writes a new one if it can't be read.
//   In:  r3 the catalogue
//        r4 file: the handle of the file
//   Out: r3 = what the entry says, or 0
// (name unconfirmed)
H3_REPLACE_INT(822856E0, content_file_check_head, {
    const uint32_t catalogue = ctx.r3.u32, file = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    return UseStoredFile(ctx, base, catalogue, file, [&](uint32_t entry) { return Call(ctx, base, content_entry_check_head, entry); });
})

// Lets go of all files of a catalogue and gives the memory of its entries back.
//   In:  r3 catalogue: the catalogue {.., +8 its entries, 576 bytes each}
//   Out: r3 = a leftover
H3_REPLACE_INT(82285770, content_catalogue_give_entries_back, {
    const uint32_t catalogue = ctx.r3.u32;
    constexpr uint32_t kEntryBytes = 576;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // From here on, no other thread may change it
    TakeCatalogues(ctx, base);
    if (const uint32_t entries = Load32(catalogue + 8); entries != 0)
    {
        // The number of entries stands in front of the first one, as C++ does it for arrays of objects
        const uint32_t memory = entries - 8;
        for (uint32_t i = 0; i < Load64(memory); ++i)
            Call(ctx, base, content_entry_close, entries + i * kEntryBytes, 1u);
        Call(ctx, base, shared_heap_free, memory);
        Store32(catalogue + 8, 0);
    }
    return ReleaseCatalogues(ctx, base);
})

// Takes a piece of the memory that many parts of the game share.
//   In:  r3 size: how many bytes
//   Out: r3 = where it is, or 0 if there isn't enough
H3_REPLACE_INT(822859E8, shared_heap_allocate, {
    const uint32_t size = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 25u);
    const uint32_t heap = Load32(kSharedHeap);
    // The heap gives how far behind its own beginning the memory lies
    const uint32_t offset = Call(ctx, base, heap_allocate, heap, 0u, size);
    if (offset != 0)
    {
        const uint32_t memory = offset + heap;
        Add(base, kSharedHeapLockDepth, -1);
        Call(ctx, base, __imp__RtlLeaveCriticalSection, kSharedHeapLock);
        return memory;
    }
    // Not enough
    const uint32_t nothing = 0;
    Add(base, kSharedHeapLockDepth, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kSharedHeapLock);
    return nothing;
})

// Gives a piece of the shared memory back.
//   In:  r3 memory: the piece, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(82285AA0, shared_heap_free, {
    const uint32_t memory = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, 25u);
    const uint32_t heap = Load32(kSharedHeap);
    const uint32_t offset = memory == 0 ? 0 : memory - heap;
    Call(ctx, base, offset_list_unlink, heap, offset);
    Add(base, kSharedHeapLockDepth, -1);
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, kSharedHeapLock, offset);
})

// Takes all entries out of a cache.
//   In:  r3 cache: the cache {.., +112 the table of its entries}
//   Out: r3 = 0
H3_REPLACE_INT(82286810, cache_delete_all_entries, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t foundAt = frame.Address(0), walk = frame.Address(4);
    BeginTableSearch(walk, Load32(cache + 112));
    while (true)
    {
        const uint32_t found = Call(ctx, base, data_iterator_next, walk);
        Store32(foundAt, found);
        if (found == 0)
            return 0;
        Call(ctx, base, cache_delete_entry, cache, Load32(walk + 4), 0u);
    }
})

// A resource is taken out of memory: lets the graphics chip forget its pictures and buffers.
//   In:  r3 resource: what is known about the resource
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82287878, resource_forget_interop_parts, {
    const uint32_t resource = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint64_t memory = Load64(resource + 24);
    const uint32_t count = Load32(resource + 32);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(16), kFunctions01F90);
    Store64(frame.Address(20), memory);
    uint32_t last = 0;
    // Go through the parts that the graphics chip uses
    if (int32_t(count) <= 0)
        return resource;
    uint32_t size = Load32(frame.Address(8));
    for (uint32_t index = 0; int32_t(index) < int32_t(count); ++index)
    {
        const uint32_t offset = index * 8;
        const uint64_t memoryNow = Load64(resource);
        const uint32_t parts = Load32(resource + 36);
        const uint32_t part = offset + parts;
        const uint32_t address = Load32(part);
        uint32_t data = 0;
        const uint32_t which = address >> 29;
        // In which of the two pieces of memory is it?
        if (which == 0)
            data = address & 0x1FFFFFFF;
        // Of which kind is it?
        else if (which == 1)
            data = uint32_t(memoryNow >> 32) + (address & 0x1FFFFFFF);
        const uint32_t kind = Load32(part + 4);
        if (!(int32_t(kind) < 0 || kind >= 4))
            size = Load32(Load32(kResourceKinds + (kind << 2)) + 36);
        const uint32_t function = Load32(Load32(kResourceKinds + (kind << 2)) + 44);
        if (function != 0)
        {
            // Each kind has its own function
            CallIndirect(ctx, base, function, data);
        }
        const uint32_t result = CallMethod(ctx, base, frame.Address(16), 4, Load32(data + 4), size);
        Store32(data + 4, 0);
        last = result;
    }
    return last;
})

// Makes the voices of the sound library through which sounds go that are behind a wall: one voice for each of the six channels, with an
// effect that makes the sound duller, and one in front of them that shares out the channels.
//   In:  r3 where to put the voice in front
//        r4 to r6 room for the six voices, 4 bytes each; what is in it doesn't matter
//        r7 output: the voice to which the six send their sound
//        r8 kind: what kind of effect
//   Out: r3 = the answer of the sound library
// (name unconfirmed)
H3_REPLACE_INT(82287AD0, sound_make_wall_effects, {
    constexpr uint32_t kChannels = 6, kPairSize = 8, kSamplesPerSecond = 48000, kVoiceSize = 28;
    const uint32_t frontVoiceAt = ctx.r3.u32, output = ctx.r7.u32, kind = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The six voices come in registers; the original puts them into the caller's part of the stack
    const uint32_t voices = ctx.r1.u32 + 32;
    Store64(voices, ctx.r4.u64);
    Store64(voices + 8, ctx.r5.u64);
    Store64(voices + 16, ctx.r6.u64);
    GuestFrame frame(ctx, base, 336);

    // What the library wants to know. Its lists are all alike: {(byte) how many, +4 where they are}
    const uint32_t ways = frame.Address(0);         // for each channel {(byte) from which one, (byte) to which one, +4 how loud}
    const uint32_t targets = frame.Address(48);     // list of the voices that get the sound: {voice, +4 list of ways}
    const uint32_t voice = frame.Address(64);       // the new voice: {.., +1 and +8 (bytes) channels, +4 samples in a second, .., +12 list of
                                                    // effects, +16 list of targets, ..}
    const uint32_t effects = frame.Address(96);     // list of effects: {where its settings are}
    const uint32_t settings = frame.Address(104);   // {(byte) kind, +4 its name}
    const double one = Real(kOne);
    const auto SetWay = [&](uint32_t which, uint32_t from, uint32_t to) {
        Store8(ways + which * kPairSize, from);
        Store8(ways + which * kPairSize + 1, to);
        StoreFloat(ways + which * kPairSize + 4, one);
    };
    const auto SetList = [&](uint32_t list, uint32_t count, uint32_t entries) {
        Store8(list, count);
        Store32(list + 4, entries);
    };
    // Orders a voice from the sound library: all other settings are 0
    const auto MakeVoice = [&](uint32_t channels, uint32_t setting10, uint32_t itsEffects, uint32_t resultAt) {
        Call(ctx, base, memory_fill, voice + 1, 0u, kVoiceSize - 1);
        Store8(voice, 0);
        Store8(voice + 1, channels);
        Store32(voice + 4, kSamplesPerSecond);
        Store8(voice + 8, channels);
        Store8(voice + 9, 1);
        Store8(voice + 10, setting10);
        Store32(voice + 12, itsEffects);
        Store32(voice + 16, targets);
        return Call(ctx, base, XAudioCreateSubmixVoice, voice, resultAt);
    };

    // One voice for each channel. It has only one channel itself, and sends it to the right one of the output
    const uint32_t effect = frame.Address(92), target = frame.Address(112), itsWays = frame.Address(120);
    Store8(settings, kind);
    Store32(settings + 4, kTextObstrQn);
    Store32(effect, settings);
    SetList(effects, 1, effect);
    Store32(target, output);
    Store32(target + 4, itsWays);
    SetList(targets, 1, target);
    for (uint32_t i = 0; i < kChannels; ++i)
        SetWay(i, 0, i);
    for (uint32_t i = 0; i < kChannels; ++i)
    {
        SetList(itsWays, 1, ways + i * kPairSize);
        MakeVoice(1, 2, effects, voices + i * 4);
    }

    // The voice in front of them has all six channels, and sends each one to another voice. It has no effect
    const uint32_t eachWays = frame.Address(128), eachTarget = frame.Address(176);
    for (uint32_t i = 0; i < kChannels; ++i)
    {
        SetWay(i, i, 0);
        SetList(eachWays + i * kPairSize, 1, ways + i * kPairSize);
        Store32(eachTarget + i * kPairSize, Load32(voices + i * 4));
        Store32(eachTarget + i * kPairSize + 4, eachWays + i * kPairSize);
    }
    SetList(targets, kChannels, eachTarget);
    return MakeVoice(kChannels, 1, 0, frontVoiceAt);
})

// Makes all effects for sounds when the game begins, such as echo, the sound of a radio, and filters.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82287CF8, sound_effects_begin, {
    // The functions of the effects. Each kind has one that says how much memory it needs, and one that makes it
    constexpr uint32_t kSoundEffectGetSize = 0x82288660, kSoundEffectMake = 0x82288690, kSoundFilterGetSize = 0x8228A5C8,
        kSoundFilterMakeLow = 0x8228A5D8, kSoundFilterMakeHigh = 0x8228A670, kSoundMemoryAllocate = 0x822F7B10,
        kSoundMemoryFree = 0x822F7B20, kSoundMemoryResize = 0x822F7B30, kSoundEffectGetSize64 = 0x822F81C0,
        kSoundEffectCreateLowPass = 0x822F81D0, kSoundEffectCreateEqualizer1 = 0x822F8258, kSoundEffectCreateEqualizer4 = 0x822F82E0,
        kSoundEffectGetSize24 = 0x822F8E88, kSoundMeterCreateKind0 = 0x822F8E98, kSoundMeterCreateKind1 = 0x822F8F38;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 432);

    // Take the memory, and tell the library of the console (XAudio) how to get it
    Call(ctx, base, sound_effect_functions_find);
    if (Load8(kSoundMemoryHasBegun) == 0)
        Call(ctx, base, game_stop_for_bad_disc);
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, sound_effect_library_load, i);
    Store8(kDataC43BB, 1);
    CallIndirect(ctx, base, Load32(kSoundEffectsBegin), kSoundMemoryAllocate, kSoundMemoryFree, kSoundMemoryResize);

    // The library wants many small structures that point to each other. A list is {how many (one byte), where}
    auto setList = [](uint32_t at, uint32_t count, uint32_t items) {
        Store8(at, count);
        Store32(at + 4, items);
    };

    // Tells the library which effects there are. It gives a number to each one, and writes it into the first byte of the entry
    constexpr uint32_t kKindBytes = 12;
    struct Kind { uint32_t getSize, make; };
    auto registerEffects = [&](uint32_t list, uint32_t entries, std::initializer_list<Kind> kinds) {
        uint32_t entry = entries;
        for (const Kind& kind : kinds)
        {
            Store8(entry, 0);
            Store32(entry + 4, kind.getSize);
            Store32(entry + 8, kind.make);
            entry += kKindBytes;
        }
        setList(list, uint32_t(kinds.size()), entries);
        Call(ctx, base, XAudioRegisterEffects, list);
    };

    // Six effects at once. Then keep their numbers: an effect in use is {its number, its settings}, and a voice gets a list of such
    constexpr uint32_t kEffectList = 0x829E4B38, kEffectListHead = 0x829E4B50, kEffectCount = 6;
    enum : uint32_t { kLowFilter, kLowPass, kEqualizerA, kEqualizerB, kDistortion, kEqualizerWith4Ranges };
    const uint32_t kinds = frame.Address(256);
    registerEffects(frame.Address(176), kinds, { { kSoundFilterGetSize, kSoundFilterMakeLow }, { kSoundEffectGetSize64, kSoundEffectCreateLowPass },
        { kSoundEffectGetSize64, kSoundEffectCreateEqualizer1 }, { kSoundEffectGetSize64, kSoundEffectCreateEqualizer1 },
        { kSoundEffectGetSize, kSoundEffectMake }, { kSoundEffectGetSize64, kSoundEffectCreateEqualizer4 } });
    setList(kEffectListHead, kEffectCount, kEffectList);
    for (uint32_t i = 0; i < kEffectCount; ++i)
    {
        Store32(kEffectList + i * 4, kSoundEffectSteps + i * 8);
        Store8(kSoundEffectSteps + i * 8, Load8(kinds + i * kKindBytes));
    }
    auto numberOf = [](uint32_t effect) { return Load8(kSoundEffectSteps + effect * 8); };

    // Pieces of memory for the settings of filters and meters, which change in each picture
    constexpr uint32_t kFilterSettings = 0x829E4BE0;
    Call(ctx, base, frame_block_ring_make, kFilterSettings, 0u, 4u);
    Call(ctx, base, frame_block_ring_make, kSoundMeters, 0u, 16u);

    // Three more effects, one at a time: a filter and two meters (which measure how loud something is). The first two get a list of their
    // own with one effect: {number, settings}, a pointer to it, and the list
    const uint32_t oneKind = frame.Address(48);
    const uint32_t oneKindList = frame.Address(24);
    auto keepAlone = [&](uint32_t effect, uint32_t settings) {
        Store8(effect, Load8(oneKind));
        Store32(effect + 4, settings);
        Store32(effect + 8, effect);
        setList(effect + 12, 1, effect + 8);
    };
    constexpr uint32_t kHighFilter = 0x829E4B58, kMeterA = 0x829E4B6C;
    registerEffects(oneKindList, oneKind, { { kSoundFilterGetSize, kSoundFilterMakeHigh } });
    keepAlone(kHighFilter, kFilterSettings);
    registerEffects(oneKindList, oneKind, { { kSoundEffectGetSize24, kSoundMeterCreateKind0 } });
    keepAlone(kMeterA, kSoundMeters);
    registerEffects(oneKindList, oneKind, { { kSoundEffectGetSize24, kSoundMeterCreateKind1 } });
    Store8(kSoundMixChannels, Load8(oneKind));

    // Now the mixes: voices that get the sound of others, change it with an effect, and send it on.
    // Says how loud a channel of the input goes to a channel of the output
    auto setWay = [](uint32_t at, uint32_t from, uint32_t to, double volume) {
        Store8(at, from);
        Store8(at + 1, to);
        StoreFloat(at + 4, volume);
    };
    // Where the sound goes: to one voice (0: to the speakers), with a list of ways. `list` gets the list with this one entry
    auto setTarget = [&](uint32_t list, uint32_t target, uint32_t voice, uint32_t waysList, uint32_t wayCount, uint32_t ways) {
        setList(waysList, wayCount, ways);
        Store32(target, voice);
        Store32(target + 4, waysList);
        setList(list, 1, target);
    };
    // The one effect of a mix. `list` gets the list with this one entry
    auto setEffect = [&](uint32_t list, uint32_t pointer, uint32_t effect, uint32_t which, uint32_t settings) {
        Store8(effect, numberOf(which));
        Store32(effect + 4, settings);
        Store32(pointer, effect);
        setList(list, 1, pointer);
    };
    // Makes a mix. The stage says in which order the mixes are made: one with a lower number sends to one with a higher number
    auto makeMix = [&](uint32_t out, uint32_t description, uint32_t channelsIn, uint32_t channelsOut, uint32_t stage, bool ninthByte,
                       uint32_t effects, uint32_t targets) {
        constexpr uint32_t kNumbersPerSecond = 48000;
        Store8(description, 0);
        Call(ctx, base, memory_fill, description + 1, 0u, 27u);
        Store8(description + 1, channelsIn);
        Store32(description + 4, kNumbersPerSecond);
        Store8(description + 8, ninthByte ? 1 : 0);
        Store8(description + 9, channelsOut);
        Store8(description + 10, stage);
        Store32(description + 12, effects);
        Store32(description + 16, targets);
        Call(ctx, base, XAudioCreateSubmixVoice, description, out);
    };
    const double one = Real(kOne);
    const uint32_t target = frame.Address(96);
    const uint32_t waysList = frame.Address(88);
    const uint32_t pointer = frame.Address(32);

    // The mix of all sounds, to the speakers: all six channels as they are, with something that keeps it from getting too loud
    const uint32_t sixWays = frame.Address(112);
    for (uint32_t i = 0; i < 6; ++i)
        setWay(sixWays + i * 8, i, i, one);
    Store32(kSoundMainVoice, 0);
    setEffect(frame.Address(96), pointer, frame.Address(24), kLowPass, kTextMixL360);
    setTarget(frame.Address(80), frame.Address(16), 0, waysList, 6, sixWays);
    makeMix(kSoundMainVoice, frame.Address(48), 6, 6, 3, true, frame.Address(96), frame.Address(80));

    // The effects for sounds behind something
    const uint32_t mainMix = Load32(kSoundMainVoice);
    const uint32_t equalizer = numberOf(kEqualizerB);
    Store32(kSoundE4BA4, 0);
    Call(ctx, base, sound_make_wall_effects, kSoundE4BA4, h3::native::Whole{Load64(kSoundE4BC8)}, h3::native::Whole{Load64(kSoundE4BD0)},
        h3::native::Whole{Load64(kSoundE4BD8)}, mainMix, equalizer);

    // A mix of four channels with a filter. At the beginning nothing of it can be heard
    const uint32_t ways = frame.Address(48);
    for (uint32_t i = 0; i < 4; ++i)
        setWay(ways + i * 8, i, i, Real(kZero));
    setEffect(frame.Address(24), pointer, frame.Address(80), kLowFilter, kFilterSettings);
    setTarget(frame.Address(16), target, Load32(kSoundMainVoice), waysList, 4, ways);
    makeMix(kFilteredMix, frame.Address(112), 4, 4, 1, false, frame.Address(24), frame.Address(16));

    // The sound of a radio, in two mixes. The second one: one channel goes half as loud to the left and to the right, and fully to the
    // middle, after an equalizer with the settings "radio_qn"
    const double half = Real(kHalf);
    setWay(ways, 0, 0, half);
    setWay(ways + 8, 0, 1, half);
    setWay(ways + 16, 0, 2, one);
    setEffect(frame.Address(24), pointer, frame.Address(80), kEqualizerWith4Ranges, kTextRadioQn);
    setTarget(frame.Address(16), target, Load32(kSoundMainVoice), waysList, 3, ways);
    makeMix(kRadioMix, frame.Address(112), 1, 3, 2, true, frame.Address(24), frame.Address(16));

    // The first one, which sends to that: the voice is distorted
    setWay(frame.Address(24), 0, 0, one);
    setEffect(frame.Address(168), pointer, frame.Address(80), kDistortion, 0);
    setTarget(frame.Address(48), target, Load32(kRadioMix), waysList, 1, frame.Address(24));
    makeMix(kRadioVoiceMix, frame.Address(112), 1, 1, 1, false, frame.Address(168), frame.Address(48));

    // The settings of this distortion: switches of one byte and numbers of four, without gaps
    constexpr uint32_t kSettingsBytes = 53;
    const uint32_t settings = frame.Address(192);
    Call(ctx, base, sound_mix_settings_clear, settings);
    Store8(settings, 0);
    StoreFloat(settings + 1, Real(kThreeFifths));
    Store8(settings + 5, 1);
    StoreFloat(settings + 6, Real(kNumber0_57));
    Store8(settings + 10, 1);
    StoreFloat(settings + 11, Real(kNumberMinus0_33));
    StoreFloat(settings + 15, Real(kNumber0_54));
    StoreFloat(settings + 19, Real(kNumber0_54));
    StoreFloat(settings + 23, Real(kNumber0_88));
    StoreFloat(settings + 27, Real(kNumber1_26));
    Store8(settings + 31, 0);
    StoreFloat(settings + 32, Real(kThreeTenths));
    StoreFloat(settings + 36, Real(kNumber1_4));
    Store8(settings + 40, 0);
    StoreFloat(settings + 41, Real(kThreeTwentieths));
    StoreFloat(settings + 45, Real(kOneAndThreeQuarters));
    StoreFloat(settings + 49, Real(kNumber0_36));
    const uint32_t values = frame.Address(160);
    Store32(values, settings);
    Store32(values + 4, kSettingsBytes);
    return Call(ctx, base, voice_set_effect_values, Load32(kRadioVoiceMix), 0u, 0u, 3u, values);
})

// Makes the effect for sounds that are partly covered.
//   Out: r3 = what the maker of the effects gives
// (name unconfirmed)
H3_REPLACE_INT(82288428, sound_make_covered_effect, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double oneToo = Real(kOne);
    // The name of the effect, its first value (1.0), and lists with one entry each, which point to each other
    Store32(frame.Address(28), kTextOcclQn);
    StoreFloat(frame.Address(12), oneToo);
    Store8(frame.Address(32), 1);
    Store8(frame.Address(8), 0);
    Store8(frame.Address(9), 0);
    Store32(frame.Address(0), frame.Address(24));
    const uint32_t mark = Load8(kSoundE4B18);
    Store8(frame.Address(40), 2);
    Store8(frame.Address(16), 1);
    Store32(frame.Address(36), frame.Address(0));
    Store8(frame.Address(24), mark);
    Store32(frame.Address(44), frame.Address(48));
    const uint32_t function = Load32(kSoundEffectE3774);
    // Which voices it takes in, and the function that does the work
    Store32(frame.Address(48), Load32(kSoundEffectVoices));
    Store32(frame.Address(56), function);
    Store32(frame.Address(52), frame.Address(16));
    Store32(frame.Address(60), frame.Address(16));
    Store32(frame.Address(20), frame.Address(8));
    // The description of the effect: 48000 samples in a second, and the lists from above
    Call(ctx, base, memory_fill, frame.Address(65), 0u, 27u);
    Store8(frame.Address(72), 2);
    Store8(frame.Address(73), 1);
    Store8(frame.Address(64), 0);
    Store8(frame.Address(65), 1);
    Store8(frame.Address(74), 1);
    Store32(frame.Address(76), frame.Address(32));
    Store32(frame.Address(68), 48000);
    Store32(frame.Address(80), frame.Address(40));
    return Call(ctx, base, XAudioCreateSubmixVoice, frame.Address(64), kSoundE4BA0);
})

// Makes the voices that play the sounds: for each number of channels (1, 2, 4, 6 and so on) as many as a table says.
//   In:  r5 counts: how many of each kind
//        r7 leftover5: not used
// (name unconfirmed)
H3_REPLACE_INT(82288960, sound_voices_begin, {
    constexpr uint32_t kReturnToFreeList = 0x82139528;  // the game's function that puts a voice back into the list of free ones
    constexpr uint32_t kKinds = 5, kEntrySize = 32, kNumbersPerSecond = 44100;
    const uint32_t argument1 = ctx.r3.u32, counts = ctx.r5.u32, leftover5 = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 304);
    Store32(home + 52, leftover5);
    // How many channels each of the five kinds has: 1, 2, 4, 6 and 0 (none)
    const uint32_t channelCounts = frame.Address(0);
    Store8(channelCounts, 1);
    Store8(channelCounts + 4, 0);
    Store8(channelCounts + 1, 2);
    Store8(channelCounts + 3, 6);
    Store8(channelCounts + 2, 4);
    const double five = Real(kFive);

    uint32_t answer = argument1;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        const uint32_t channels = Load8(channelCounts + kind), countAt = counts + kind * 2;
        // Where the voices of this kind begin in the list of all voices
        Store32(kSoundVoices + kind * 4, Load32(kDecodedSoundCount));
        if (channels != 0)
        {
            // The description of a voice: {what the sound's data is like, +4 (byte) how many streams, +8 for each stream: how many numbers in
            // a second, (byte) how many channels, .., +57 (byte), +58 (byte) six ways for each channel, +59 (byte), +60 (float), .., +72 what
            // the voice goes through, +80 which function to call when a sound is over, .., +88 the voice's number}
            const uint32_t description = frame.Address(48);
            SetToZero(description, 92);
            Store8(description, 4);
            // A stream has two channels at the most
            const uint32_t streams = std::max(channels >> 1, 1u);
            Store8(description + 4, streams);
            for (uint32_t i = 0; i < streams; ++i)
            {
                const uint32_t stream = description + 8 + i * 8;
                Store8(stream + 4, std::min(channels, 2u));
                Store32(stream, kNumbersPerSecond);
                Store8(stream + 5, 0);
            }
            const uint32_t effects = frame.Address(8);  // {(byte) how many, +4 the list}
            StoreFloat(description + 60, five);
            Store32(description + 68, 0);
            Store8(description + 59, 2);
            Store32(description + 80, kReturnToFreeList);
            Store8(effects, 7);
            Store32(effects + 4, kSoundWays + kind * 56);
            Store8(description + 57, 8);
            Store32(description + 72, effects);
            Store8(description + 58, channels * 6);

            // Make them one after the other. An entry of the list of all voices:
            //   {(2 bytes) bits 0 to 2 the kind, 9 to 11 the number of channels, +2 (2 bytes), +4, +8, +12 the voice, +16 which sound, or -1, ..}
            const uint32_t entry = frame.Address(16);
            for (uint32_t i = 0; int32_t(i) < Short(countAt); ++i)
            {
                const uint32_t bits = Load16(entry);
                Store32(entry + 20, 0);
                Store32(description + 88, Load32(kDecodedSoundCount));
                Store16(entry, (bits & 0xFF8) | kind);
                Store32(entry + 24, kSoundE1604);
                answer = Call(ctx, base, XAudioCreateSourceVoice, description, entry + 12);
                Store32(entry + 16, kNone);
                Store16(entry + 2, 0);
                Store16(entry, channels << 9 | kind);
                Store32(entry + 4, 0);
                Store32(entry + 8, 0);
                // It worked: put the entry at the end of the list
                if (int32_t(answer) < 0)
                    continue;
                const uint32_t place = Load32(kDecodedSoundCount);
                Store32(kDecodedSoundCount, place + 1);
                Copy(kSoundPlaces + place * kEntrySize, entry, kEntrySize);
            }
        }
        // And where they end
        Store32(kSoundVoices + 20 + kind * 4, Load32(kDecodedSoundCount));
    }
    return answer;
})

// Goes through the surfaces that were found near a place, and adds those that really count to a list. A surface can have its plane
// turned around.
//   In:  r3 found: the surfaces that were found: how many, then their numbers
//        r4 matrix: where the thing with these surfaces is, or 0 for the level itself
//        r5 shape: the surfaces {.., +64} and planes {.., +16}
//        r6 place: only surfaces that this place is in front of
//        r7 way: and that this way goes towards
//        r9 count: how many are in the list already (at most 256)
//        r10 list: the list of planes, 16 bytes for each
//   Out: r3 = how many there are now
// (name unconfirmed)
H3_REPLACE_INT(8228CD58, collision_surfaces_collect, {
    constexpr int32_t kMost = 256;
    const uint32_t found = ctx.r3.u32, matrix = ctx.r4.u32, shape = ctx.r5.u32, place = ctx.r6.u32, way = ctx.r7.u32, list = ctx.r10.u32;
    uint32_t count = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    struct Plane { double x, y, z, distance; };
    for (int32_t i = 0; i < int32_t(Load32(found)); ++i)
    {
        // The plane that the surface lies in {direction, how far it is from the middle of the world}. The highest bit: seen from behind
        const uint32_t surface = Load32(found + 4 + uint32_t(i) * 4), number = Load16(Load32(shape + 64) + surface * 12);
        const uint32_t planeAt = Load32(shape + 16) + (number & 0x7FFF) * 16;
        Plane plane = { Real(planeAt), Real(planeAt + 4), Real(planeAt + 8), Real(planeAt + 12) };
        if ((number & 0x8000) != 0)
            plane = { -plane.x, -plane.y, -plane.z, -plane.distance };
        // The thing with the surface stands somewhere in the level: turn, enlarge and move the plane with it
        if (matrix != 0)
        {
            const auto Of = [&](uint32_t which) { return Real(matrix + which * 4); };  // {size, 3 axes, place}
            const Plane own = plane;
            plane.x = Single(Of(4) * own.y + Single(Of(1) * own.x + Single(Of(7) * own.z)));
            plane.y = Single(Of(5) * own.y + Single(Of(2) * own.x + Single(Of(8) * own.z)));
            plane.z = Single(Of(9) * own.z + Single(Of(6) * own.y + Single(Of(3) * own.x)));
            plane.distance = Single(Of(10) * plane.x + Single(Of(0) * own.distance + Single(Of(12) * plane.z + Single(Of(11) * plane.y))));
        }
        // Only surfaces that the place is in front of, and that the way goes towards
        const double inFront = Single(Single(Real(place + 4) * plane.y + Single(Real(place) * plane.x + Single(Real(place + 8) * plane.z)))
                                      - plane.distance);
        const double along = Single(Real(way) * plane.x + Single(Real(way + 8) * plane.z + Single(Real(way + 4) * plane.y)));
        if (!(inFront > Real(kZero)) || !(along < Real(kZero)) || int32_t(count) >= kMost)
            continue;
        const uint32_t entry = list + count * 16;
        StoreFloat(entry, plane.x);
        StoreFloat(entry + 4, plane.y);
        StoreFloat(entry + 8, plane.z);
        StoreFloat(entry + 12, plane.distance);
        ++count;
    }
    return count;
})

// Looks for the surfaces of the level near a place, in all parts that are loaded, and chooses a direction that fits to them.
//   In:  r3 the place
//        r4 way: only surfaces that this way goes towards count
//        r6 direction: gets the direction; up if there is nothing
//        f1 radius: how far around the place
// (name unconfirmed)
H3_REPLACE_INT(8228D490, level_find_floor_near, {
    constexpr uint32_t kMost = 256, kShapeOfLevel = 6, kListBytes = 2052;
    constexpr uint32_t kNeedsWays = 1 << 6;  // of kLineTestLevel: things that nobody can walk on don't count
    const uint32_t place = ctx.r3.u32, way = ctx.r4.u32, direction = ctx.r6.u32;
    double radius = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 18800);
    // About a part of the level {.., +4 its definition, +8 the shape with the things in it, +12 the shape of the walls, +16 its map of ways}
    const uint32_t about = frame.Address(128), planes = frame.Address(160);
    // What was found: four lists {how many, 512 numbers}: surfaces, .., .., and the rooms' leaves
    const uint32_t found = frame.Address(4256), foundLeaves = found + 3 * kListBytes, foundInThing = frame.Address(11440);
    Copy(direction, kUp, 12);

    uint32_t count = 0;
    const uint32_t parts = Load32(kActiveParts);
    for (uint32_t part = 0; part < 32; ++part)
    {
        if ((parts >> part & 1) == 0)
            continue;
        Call(ctx, base, structure_summary_get, part, about);
        const uint32_t level = Load32(about + 4), things = Load32(about + 8), walls = Load32(about + 12), ways = Load32(about + 16);
        const uint32_t tag = TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12));  // the same as "level"
        // Each part is searched a bit further around than the one before
        radius = Single(radius + Real(kSixteenth));

        // First the walls and floors of the part itself. Its panes of glass may be broken: their state is in a table
        const uint32_t states = TlsSlot(ctx, tls::kBreakableSurfaces), setCount = Load32(tag + 228);
        uint32_t state = 0;
        if ((Load32(states + 8) >> part & 1) != 0 && int32_t(setCount) > 0)
            if (const uint32_t number = uint32_t(SignedShort(states + 118264 + part * 2)); number != kNone)
                state = states + 3576 + number * 56;
        ctx.f1.f64 = radius;
        if (True(Call(ctx, base, collision_tree_test, walls, kShapeOfLevel, setCount, state, place, 0u, found)))
            count = Call(ctx, base, collision_surfaces_collect, found, 0u, walls, place, way, kMost, count, planes);
        if (Load32(foundLeaves) == 0)
            continue;

        // Then the fixed things (rocks, buildings) in the rooms near the place. The same room or thing can be found several times, so each
        // thread notes in which search it saw them last {+1 is it used?, +4 the search, +8 a number for each room, +16392 the same for the
        // things: is it used?, +16396 the search, +16400 a table with 1024 bytes, +50192 how many are in it}
        const uint32_t notes = kSearchNotes + (TlsSlot(ctx, tls::kThreadIndex) - 1) * 50196;
        Store8(notes + 1, 1);
        Store32(notes + 4, Load32(notes + 4) + 1);
        Store8(notes + 16392, 1);
        Store32(notes + 16396, Load32(notes + 16396) + 1);
        Call(ctx, base, memory_fill, notes + 16400, kNone, 1024u);
        Store16(notes + 50192, 0);

        // Is it a thing that counts, and near enough?
        const auto IsNear = [&](uint32_t thing, uint32_t number, uint32_t definition) {
            if (int32_t(Load32(definition + 80)) <= 0)
                return false;
            if ((Load32(kLineTestLevel) & kNeedsWays) != 0 && ways != 0
                && (int32_t(number) >= int32_t(Load32(ways + 84)) || Load16(Load32(ways + 88) + number * 4) == 0xFFFF))
                return false;
            // The ball around it {+64 middle, +76 radius}
            const double x = Single(Real(thing + 64) - Real(place)), y = Single(Real(thing + 68) - Real(place + 4));
            const double z = Single(Real(thing + 72) - Real(place + 8)), reach = Single(Real(thing + 76) + radius);
            return !(Single(x * x + Single(z * z + Single(y * y))) > Single(reach * reach));
        };
        const auto TestThing = [&](uint32_t number) {
            const uint32_t thing = Load32(level + 436) + number * 120;
            const uint32_t definition = Load32(things + 16) + uint32_t(SignedShort(thing + 52)) * 184;
            if (!IsNear(thing, number, definition))
                return;
            // See the place and the radius as the thing itself sees them: {size, 3 axes, place} undone
            const uint32_t undo = frame.Address(64), ownPlace = frame.Address(48), ownShape = definition + 20;
            Call(ctx, base, matrix4x3_inverse, thing, undo);
            const double size = Real(undo), x = Single(Real(place) * size), y = Single(Real(place + 4) * size);
            const double z = Single(size * Real(place + 8));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(ownPlace + i, Single(Single(Real(undo + 4 + i) * x + Single(Real(undo + 28 + i) * z + Single(Real(undo + 16 + i) * y)))
                                                + Real(undo + 40 + i)));
            const uint32_t itsState = Call(ctx, base, breakable_surface_set_get, part, number),
                itsSets = Call(ctx, base, structure_bsp_get_breakable_surface_set_count, part, number);
            ctx.f1.f64 = Single(size * radius);
            if (True(Call(ctx, base, collision_tree_test, ownShape, kShapeOfLevel, itsSets, itsState, ownPlace, 0u, foundInThing)))
                count = Call(ctx, base, collision_surfaces_collect, foundInThing, thing, ownShape, place, way, kMost, count, planes);
        };
        const auto IsFull = [&] { return int32_t(count) >= int32_t(kMost); };
        for (int32_t i = 0; !IsFull() && i < int32_t(Load32(foundLeaves)); ++i)
        {
            // Which room is the leaf in?
            const uint32_t leaf = Load32(foundLeaves + 4 + uint32_t(i) * 4);
            const uint32_t room = leaf != kNone ? Load8(Load32(tag + 52) + leaf) : 0xFF, itsPart = leaf != kNone ? part : 0xFFFFFFFF;
            const uint32_t seenAt = notes + 8 + (itsPart * 256 + room) * 4, search = Load32(notes + 4), seen = Load32(seenAt);
            Store32(seenAt, search);
            if (seen == search)
                continue;
            // The list of things in the room: several groups {.., +4 how many, +8 their numbers}
            const uint32_t list = Load32(level + 744) + uint32_t(SignedShort(Load32(level + 184) + room * 220 + 156)) * 76;
            for (int32_t j = 0; !IsFull() && j < int32_t(Load32(list + 52)); ++j)
            {
                const uint32_t group = Load32(list + 56) + uint32_t(j) * 16;
                for (int32_t k = 0; !IsFull() && k < int32_t(Load32(group + 4)); ++k)
                {
                    const uint32_t number = Load16(Load32(group + 8) + uint32_t(k) * 2);
                    if (True(Call(ctx, base, thread_hash_table_add, part, number)))
                        TestThing(number);
                }
            }
        }
        Store8(notes + 16392, 0);
        Store8(notes + 1, 0);
    }
    // Choose the direction that fits best
    return Call(ctx, base, surfaces_get_way_out, place, way, direction, count, planes);
})

// Gives the face of a unit an expression, by its name, for scripts.
//   In:  r3 unit: the data of the unit
//        r4 name: the name of the expression
//        f1 strength: how strong it is
//        f2 seconds: how long the change takes
H3_REPLACE_INT(8228FFA0, unit_set_emotion_by_name, {
    constexpr uint32_t kEmotionNames = 0x8202AAF4;  // neutral, happy, sad, angry, disgusted, scared, surprised, pain and shout
    constexpr uint32_t kEmotions = 9, kKindsWithFace = 3, kBoardSize = 300, kFacePlace = 52, kHasFace = 56;
    const double seconds = ctx.f2.f64;
    const double strength = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Which kind of unit is it? Only some have a face, and the table of kinds says where in the unit it lies
    const uint32_t kind = Load32(unit + 116), board = kMixingBoards + kind * kBoardSize;
    if (kind >= kKindsWithFace || int32_t(Load32(board + kHasFace)) <= 0)
        return ctx.r3.u32;
    const uint32_t face = unit + Load32(board + kFacePlace) + 176;
    if (face == 0)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < kEmotions; ++i)
    {
        if (Load32(kEmotionNames + i * 4) != name)
            continue;
        // Four bytes for each expression: {(2 bytes) how long the change takes, in 1/256 of a second, .., +3 how strong, -127 to 127}
        const double most = Real(kMostInSignedByte), least = Real(kLeastInSignedByte), scaled = Single(strength * most);
        const uint32_t emotion = face + 28 + i * 4;
        Store8(emotion + 3, ToWhole(!(scaled > least) ? least : scaled < most ? scaled : most));
        Store16(emotion, ToWhole(Single(seconds * Real(k256))));
        break;
    }
    return ctx.r3.u32;
})

// The camera of scripts plays an animation.
//   In:  r3 graph: the tag with the animations, or kNone
//        r4 name: the name of the animation
//        r5 unit: the unit that belongs to it, or kNone
//        r6 flag: a flag for the scene
//        r8 repeats: 1: begins again at its end
//        f1 speed: how fast
//        f2 begin: where it begins, 0 to 1
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82291198, scripted_camera_play_animation, {
    const uint32_t graph = ctx.r3.u32, name = ctx.r4.u32, unit = ctx.r5.u32, flag = ctx.r6.u32, repeats = ctx.r8.u32;
    const double speed = ctx.f1.f64, begin = ctx.f2.f64;
    constexpr uint32_t kPlaysAnimation = 3, kUnits = 4099;  // what the camera does; kinds of objects; a state of a body
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    if (graph == kNone)
        return graph;
    // Find the animation {.., +16 (2 bytes) how many pictures}
    const uint32_t definition = TagData(graph), found = frame.Address(0);
    Call(ctx, base, animation_graph_find_keyed_entry, found, definition, name);
    if (Short(found + 2) < 0)
        return found;
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, definition, Load32(found));
    if (animation == 0)
        return 0;
    // Never slower than 0.01, so that it comes to an end
    const double least = Real(kHundredth), fast = speed > least ? speed : least;
    // The state of the scripts' camera {.., +1 (byte) 1 = scripts have it, +2 (2 bytes) what it does, .., +20 how many ticks it takes, ..,
    // +60 a unit, +64 when it began, +68 the tag, +72 the animation, +76 (2 bytes) the flag, +80 how fast, +84 (byte) again and again}
    const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), time = TlsSlot(ctx, kGameTime);
    Store16(camera + 2, kPlaysAnimation);
    Store8(camera + 1, 1);
    StoreFloat(camera + 80, fast);
    Store32(camera + 68, graph);
    Store32(camera + 72, name);
    Store16(camera + 76, flag);
    Store8(camera + 84, repeats);
    // How long does it take? 30 pictures in a second; the first one doesn't count
    const double pictures = Single(double(Short(animation + 16)));
    const double seconds = Single(Single(Single(pictures - Real(kOne)) * Real(kThirtieth)) * fast);
    const uint32_t now = Load32(time + 12), ticksPerSecond = SignedShort(time + 4);
    const uint32_t ticks = ToWhole(Single(ToReal(ticksPerSecond) * seconds + Real(kHalf)));
    // (The original converts these numbers on the stack, and leaves them there)
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(now))));
    Store32(frame.Address(0), ticks);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
    // If it doesn't begin with the first picture: when would it have begun?
    Store32(camera + 64, ToWhole(-Single(ToReal(ticks) * begin - ToReal(now))));
    Store32(camera + 20, ticks);
    // A unit that plays an animation says how far it is
    uint32_t last = animation;
    if (unit != kNone)
    {
        last = Call(ctx, base, object_try_and_get_and_verify_type, unit, kUnits);
        if (last != 0)
            last = Call(ctx, base, unit_does_action, unit, actions::kCustomAnimation);
    }
    Store32(camera + 60, unit != kNone && True(last) ? unit : kNone);
    return last;
})

// Works out where the camera of scripts is in the animation that it plays.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82292A18, scripted_camera_get_animation_place, {
    // In the state of the scripts' camera: whose body the animation goes with, when it has begun, the animations and the name of the one
    // that it plays, the point of the level that it starts from, how fast, and whether it begins again at the end
    constexpr uint32_t kUnit = 60, kBegin = 64, kAnimations = 68, kName = 72, kPoint = 76, kSpeed = 80, kRepeats = 84;
    constexpr uint32_t kUnits = 4099;          // kinds of objects, one bit each
    constexpr uint32_t kMatrixSize = 52, kPlaceIn = 40;
    const uint32_t matrixAt = ctx.r3.u32, secondsAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const auto Camera = [&](uint32_t offset) { return TlsSlot(ctx, tls::kScriptedCamera) + offset; };
    // Find the animation {which list (2 bytes), its number there (2 bytes), or -1}
    // (Everything it needs is in the state of the scripts' camera, written by scripted_camera_play_animation)
    const uint32_t animations = TagData(Load32(Camera(kAnimations)));
    if (animations == 0)
        return 0;
    const uint32_t foundAt = frame.Address(32);
    Call(ctx, base, animation_graph_find_keyed_entry, foundAt, animations, Load32(Camera(kName)));
    if (Short(foundAt + 2) < 0)
        return 0;
    const uint32_t found = Load32(foundAt);
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, animations, found);

    // How many seconds has it played? If a body plays its part of the scene, that one knows it; else the clock
    const auto UnitIsPlaying = [&](uint32_t unit) {
        return unit != kNone && Call(ctx, base, object_try_and_get_and_verify_type, unit, kUnits) != 0
            && True(Call(ctx, base, unit_does_action, unit, actions::kCustomAnimation));
    };
    double seconds = 0;
    if (const uint32_t unit = Load32(Camera(kUnit)); UnitIsPlaying(unit))
    {
        const uint32_t data = Data(ctx, unit);
        Call(ctx, base, animation_state_seconds_get, data + SignedShort(data + 336));
        seconds = ctx.f1.f64;
    }
    else
    {
        const uint32_t time = TlsSlot(ctx, kGameTime), ticks = Load32(time + 12) - Load32(Camera(kBegin));
        seconds = Single(Single(ToReal(ticks) * Real(time + 8)) * Real(Camera(kSpeed)));
    }
    const double last = ToReal(SignedShort(animation + 16) - 1);  // the number of the last picture
    if (Load8(Camera(kRepeats)) != 0)
    {
        ctx.f1.f64 = seconds;
        ctx.f2.f64 = Single(last * Real(kThirtieth));
        Call(ctx, base, game_fmod);
        seconds = Single(ctx.f1.f64);
    }
    StoreFloat(secondsAt, seconds);

    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const double picture = Single(seconds * Real(kThirty)), lastButOne = Single(last - one);
    const uint32_t matrix = frame.Address(112), place = matrix + kPlaceIn;
    if (!(picture < one) && !(picture > lastButOne))
    {
        ctx.f1.f64 = seconds;
        Call(ctx, base, animation_get_bone_matrix, Load32(Camera(kAnimations)), found, 0u, 0u, matrix);
    }
    else
    {
        // From the last picture to the first: mix the last but one with the second, so that it goes round without a jump
        // {how it is turned (4 numbers), +16 where}
        const uint32_t poseAtEnd = frame.Address(112), poseAtBegin = frame.Address(80), pose = frame.Address(48);
        const auto GetPose = [&](double which, uint32_t to) {
            Store8(frame.Address(7), 0);  // the last argument: there is no second moment
            ctx.f1.f64 = which;
            ctx.f2.f64 = one;
            ctx.f3.f64 = zero;
            ctx.f4.f64 = zero;
            Call(ctx, base, pose_mix_animation, Load32(Camera(kAnimations)), found, 1u, 0u, 0u, 0u, to, 1u);
        };
        GetPose(Single(lastButOne * one), poseAtEnd);
        GetPose(one, poseAtBegin);
        ctx.f1.f64 = ClampToUnit(picture < one ? Single(picture * half + half) : Single(Single(picture - lastButOne) * half));
        Call(ctx, base, orientation_interpolate, poseAtEnd, poseAtBegin, 0u, pose);
        Call(ctx, base, matrix4x3_from_point_and_quaternion, matrix, pose + 16, pose);
    }
    // Is the place inside the level at all?
    if (!True(Call(ctx, base, vector3d_in_world_bounds, place)))
    {
        Store32(place, Load32(kZeroVector));
        Store32(place + 4, Load32(kZeroVectorY));
        Store32(place + 8, Load32(kZeroVectorZ));
    }
    // From the place of the scene to the place in the level
    Call(ctx, base, matrix_apply_scenario_camera_point, matrix, SignedShort(Camera(kPoint)));
    Call(ctx, base, memory_copy, matrixAt, matrix, kMatrixSize);
    // Now it is known where the camera is
    return 1;
})

// The camera of scripts begins to move from where the player's view is now, slowly at first. For scripts.
//   In:  f1 seconds: how long it takes; f2 weight: one more number for the way; f3 to f6 turnW, turnX, turnY, turnZ: how the camera is turned in the
//        scene, as a quaternion (four numbers for a rotation)
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82292EE8, cinematic_camera_set_easing_in, {
    const double seconds = ctx.f1.f64, weight = ctx.f2.f64;
    const double turn[] = {ctx.f4.f64, ctx.f5.f64, ctx.f6.f64, ctx.f3.f64};  // (the fourth number of the rotation comes first)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The way begins where the first player's view is
    const uint32_t view = Call(ctx, base, player_mapping_get_appearance, FirstUserWhoPlays(ctx));
    const uint32_t answer = NoteView(ctx, base, view, frame.Address(16), 144, 112);
    // How the camera is turned at the end
    for (uint32_t i = 0; i < 4; ++i)
        StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 128 + i * 4, turn[i]);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 168, weight);
    NoteWay(ctx, frame.Address(0), seconds, kFromPlayerToScene);
    return answer;
})

// The camera of scripts moves back to where the player's view is, slowly at the end. For scripts.
//   In:  f1 seconds: how long it takes
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822930E8, cinematic_camera_set_easing_out, {
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The way ends where the first player's view is
    const uint32_t view = Call(ctx, base, player_mapping_get_appearance, FirstUserWhoPlays(ctx));
    const uint32_t answer = NoteView(ctx, base, view, frame.Address(16), 156, 128);
    NoteWay(ctx, frame.Address(0), seconds, kBackToPlayer);
    // No animation goes on
    Store32(TlsSlot(ctx, tls::kScriptedCamera) + 76, 0);
    StoreFloat(TlsSlot(ctx, tls::kScriptedCamera) + 4, Real(kZero));
    return answer;
})

// Chooses the camera for a player who has died. The death camera shows their body. It goes over to a camera that circles around it when some
// time has gone by, or when they move a stick or press a trigger.
//   In:  r3 unit: their body, or kNone
//        r4 user: which part of the screen, or kNone
//   Out: r3 = 4 for the death camera, 1 for the camera that circles
// (name unconfirmed)
H3_REPLACE_INT(82293350, camera_choose_for_dead_player, {
    const uint32_t unit = ctx.r3.u32, user = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kCircles = 1, kDeath = 4;          // kinds of cameras
    constexpr uint32_t kBiped = 1, kHasPlayer = 0x1003;   // sets of kinds of objects: a bit for each
    if (user == kNone)
        return kDeath;

    // When have they died, and do they fall into the depth?
    uint32_t diedAt = kNone;
    bool isBiped = false;
    bool isFallingToDeath = false;
    if (unit != kNone)
    {
        const uint32_t kindBit = ShiftBit(Load8(ObjectEntry(ctx, unit) + 3));
        if ((kindBit & kHasPlayer) != 0)
            diedAt = Load32(Data(ctx, unit) + 908);
        isBiped = (kindBit & kBiped) != 0;
        if (isBiped)
            isFallingToDeath = ((Load16(Data(ctx, unit) + 1096) >> 4) & 1) != 0;
    }

    // Which camera is it now? The camera is an object with functions of its own: the first says its kind, the fourth whom it shows
    const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + user * 352 + 4;
    auto ask = [&](uint32_t function) { return CallMethod(ctx, base, camera, function); };
    if (ask(0) != kDeath)
        return ask(0) == kCircles && !isFallingToDeath ? kCircles : kDeath;

    if (isBiped && !isFallingToDeath)
    {
        // The body lies almost still, and enough time has gone by
        const uint32_t velocity = frame.Address(8);
        Call(ctx, base, object_get_velocities, unit, velocity, 0u);
        if (Load8(TlsSlot(ctx, kGame) + 63521) == 0 && !True(Call(ctx, base, unit_state_ask_at_28, unit)))
        {
            const double z = Real(velocity + 8);
            const double y = Real(velocity + 4);
            const double x = Real(velocity);
            const double fast = Real(kDeadBodyFast);
            if (Single(x * x + Single(y * y + Single(z * z))) < Single(fast * fast))
            {
                const uint32_t time = TlsSlot(ctx, kGameTime);
                const double ticksPerSecond = ToReal(SignedShort(time + 4));
                const double since = ToReal(Load32(time + 12) - diedAt);
                if (!(since < Single(ticksPerSecond * Real(kDeadCameraSeconds))))
                    return kCircles;
            }
        }
        // Not in a level of the story: do they use a stick (four directions) or a trigger?
        constexpr uint32_t kStory = 1;
        const uint32_t controller = Load32(TlsSlot(ctx, kGame) + 16) != kStory ? Call(ctx, base, signed_in_user_find, user) : kNone;
        if (controller != kNone)
        {
            const uint32_t input = controller << 8;
            const double zero = Real(kZero);
            for (uint32_t axis : { kStickUp, kStickAround, kStickAhead, kStickAside })
                if (Real(axis + input) != zero)
                    return kCircles;
            for (uint32_t trigger : { kLeftShoulder, kRightShoulder })
            {
                Call(ctx, base, latched_value_get_real, trigger + input);
                if (ctx.f1.f64 != zero)
                    return kCircles;
            }
        }
    }

    // The camera shows somebody who is alive (nothing says when they have died)
    const uint32_t shown = ask(12);
    if (shown != kNone && (ShiftBit(Load8(ObjectEntry(ctx, shown) + 3)) & kHasPlayer) != 0 && Load32(Data(ctx, shown) + 908) == kNone)
        return kCircles;
    return kDeath;
})

// The camera of a film: does what the buttons say. Changes the camera, hides what lies over the picture, takes the player or the object
// that is looked at.
//   In:  r3 director: the director of this part of the screen
//        f1 seconds: the time since the last picture
// (name unconfirmed)
H3_REPLACE_INT(822936B8, film_director_update, {
    enum : uint32_t { kAroundSomething = 1, kFlying = 2, kStays = 5 };  // kinds of cameras, see director_set_camera
    constexpr uint32_t kButtonsOfOne = 256, kLayoutButton = 9, kFollowButton = 13, kFlyButton = 12, kLongTime = 1000;
    constexpr uint32_t kUser = 320, kWay = 332, kStandsStill = 336, kCameraBits = 52, kHidesDisplay = 4, kViewSize = 968;
    const uint32_t director = ctx.r3.u32, camera = director + 4;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    // Every camera's first own function says of which kind it is
    const auto Kind = [&] { return CallMethod(ctx, base, camera, 0); };
    const auto Change = [&](uint32_t kind, double howLong) {
        ctx.f1.f64 = howLong;
        Call(ctx, base, director_set_camera, director, kind, 0u, 0u);
    };
    const auto ShowDisplay = [&] { Store32(director + kCameraBits, Load32(director + kCameraBits) & ~kHidesDisplay); };
    // The other arguments are handed on, too
    const uint32_t controller = Call(ctx, base, signed_in_user_find, Load32(director + kUser));
    if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
    {
        // A button {how long it is held (2 bytes), (byte) the same in steps, (byte) 1: it has done something, nobody else may take it}
        const uint32_t buttons = controller * kButtonsOfOne;
        const auto Button = [&](uint32_t which) { return kButtons + buttons + which * 12; };
        const auto UseUp = [&](uint32_t which) { Store8(Button(which) + 3, Load8(Button(which) + 3) | 1); };
        const auto IsPressedNow = [&](uint32_t which) { return uint8_t(Call(ctx, base, latched_value_get_byte, Button(which))) == 1; };
        // While a film is shown, the buttons work as usual, whatever the player has chosen
        if (Load8(kButtonLayouts + buttons) != 255)
            Store8(kButtonLayouts + buttons, kNone);

        // Held for a second: fly, or be with a player again
        if (uint16_t(Call(ctx, base, latched_value_get_word, Button(kFlyButton))) >= kLongTime)
        {
            Store32(director + kWay, (Load32(director + kWay) - 1) & 1);
            // (There are two ways: with a player, or flying)
            Call(ctx, base, director_change_camera, director);
            UseUp(kFlyButton);
        }
        const double atOnce = Real(kZero);
        // While it flies, one button stops it and lets it go on
        if (Load32(kCameraKinds + Load32(director + kWay) * 4) == kFlying && IsPressedNow(kLayoutButton))
        {
            Store8(director + kStandsStill, Load8(director + kStandsStill) == 0 ? 1 : 0);
            UseUp(kLayoutButton);
            // (The two kinds: 2 flies, 5 only stays where it is)
            if (Load8(director + kStandsStill) == 0)
                Change(kStays, atOnce);
            else
            {
                Change(kFlying, atOnce);
                ShowDisplay();
            }
        }
        // Another one takes what is in the middle of the picture, or lets it go
        if (IsPressedNow(kFollowButton))
        {
            if (Kind() == kFlying)
            {
                // Is a character there, not farther than 100?
                const uint32_t view = TlsSlot(ctx, tls::kObservers) + Load32(director + kUser) * kViewSize;
                const uint32_t line = frame.Address(8), hit = frame.Address(32), hitObject = hit + 60;
                const double reach = Real(kHundred);
                Store16(hit + 32, kNone);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(line + i, Single(Real(view + 312 + i) * reach));
                const h3::native::Whole what{uint64_t(Load32(kLineTestCamera)) << 32 | (Load32(kLineTestCameraHow) | 2)};
                if (True(Call(ctx, base, collision_test_vector, what, 0u, view + 272, line, kNone, kNone, kNone, hit)))
                {
                    if (const uint32_t object = Load32(hitObject); object != kNone && Load8(ObjectEntry(ctx, object) + 3) == 0)
                    {
                        Change(kAroundSomething, Real(kHalf));
                        CallMethod(ctx, base, camera, 16, Load32(hitObject));
                    }
                }
            }
            else if (Kind() == kAroundSomething)
            {
                Change(kFlying, atOnce);
                ShowDisplay();
            }
        }
    }
    ctx.f1.f64 = seconds;
    return Call(ctx, base, director_update_camera, director);
})

// Says whether a camera can go to a place. If the place is too near to one of the invisible walls that stop cameras, it is moved away from it,
// and there has to be room at the new place.
//   In:  r3 the place, three numbers; it may be changed
//   Out: r3 = 1 if it can, else 0
// (name unconfirmed)
H3_REPLACE_INT(82295040, camera_can_go_to, {
    // More things that count as a wall: bits of the first and of the second word
    constexpr uint32_t kMoreFirst = 0x100000 | 4, kMoreSecond = 1;
    const uint32_t place = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double reach = Real(kTen);
    // What counts as a wall (two words of flags, which are handed on in one register)
    const uint32_t flags = frame.Address(0);
    Store32(flags + 4, Load32(kLineTestSolidHow) | kMoreSecond);
    Store32(flags, Load32(kLineTestSolid) | kMoreFirst);
    // Pushes the place out of the invisible walls for cameras. 1: it was moved
    const auto PushOut = [&] {
        ctx.f1.f64 = Real(kCameraRadius);
        ctx.f2.f64 = reach;
        return True(Call(ctx, base, point_push_out_of_camera_walls, place));
    };
    // It isn't near to any of them: good. If it was moved and is still too near to one, there is no way
    if (!PushOut())
        return 1;
    if (PushOut())
        return 0;
    // It was moved: is something else at the new place, and is there room for a ball as big as the camera?
    const h3::native::Whole what{Load64(flags)};
    if (True(Call(ctx, base, place_is_blocked, what, place, kNone, kNone, 0u)))
        return 0;
    ctx.f1.f64 = Real(kCameraRadius);
    return True(Call(ctx, base, level_ball_touches_shape, what, place)) ? 0 : 1;
})

// The camera that follows an object: works out where it stands and what it looks at, and turns it with the sticks.
//   In:  r3 the camera
//        r4 user: which part of the screen
//        r6 view: gets the view
//        f1 seconds: the time since the last picture
// (name unconfirmed)
H3_REPLACE_INT(822964A8, camera_follow_update, {
    // In the camera: the object, its angles, how far away it is, how much above the middle it looks, and what the sticks may do
    constexpr uint32_t kObject = 4, kAngles = 16, kDistance = 24, kHeight = 28, kCanTurn = 32, kCanMove = 33, kIsNew = 34;
    // In the view (see camera_fly_update), and more: whom it follows
    constexpr uint32_t kViewPlace = 4, kViewDistance = 36, kViewWidth = 40, kViewAhead = 44, kViewUp = 56, kViewSpeed = 68;
    constexpr uint32_t kViewMiddle = 136, kViewSmooth = 148, kViewObject = 152;
    constexpr uint32_t kHasObject = 1 << 5, kHasMiddle = 1 << 10;  // bits of the view
    constexpr uint32_t kVehicle = 1;                               // a kind of object
    const double seconds = ctx.f1.f64;
    const uint32_t camera = ctx.r3.u32, user = ctx.r4.u32, view = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    if (Load32(camera + kObject) == kNone)
        return Call(ctx, base, camera_observer_repair, view);
    const double zero = Real(kZero), one = Real(kOne);
    const auto Larger = [](double a, double b) { return a > b ? a : b; };
    const auto KeepAnglesInRange = [&] { Call(ctx, base, camera_angles_make_valid, camera + kAngles); };
    // The object that carries all others that this one hangs on
    const auto WholeObject = [&] {
        uint32_t object = Load32(camera + kObject);
        for (uint32_t parent = object; parent != kNone; parent = Load32(Data(ctx, parent) + 16))
            object = parent;
        return object;
    };

    // The object that is followed: where it is (the place of its first part) and how fast it moves
    const uint32_t data = Data(ctx, Load32(camera + kObject)), firstPart = data + SignedShort(data + 316);
    Copy(view + kViewPlace, firstPart + 40, 12);
    Call(ctx, base, object_get_velocities, Load32(camera + kObject), view + kViewSpeed, 0u);
    StoreFloat(view + kViewPlace + 8, Single(Real(camera + kHeight) + Real(view + kViewPlace + 8)));
    StoreFloat(view + kViewDistance, Real(camera + kDistance));
    // How long the change to this view takes: only at the beginning
    StoreFloat(view + kViewSmooth, Load8(camera + kIsNew) != 0 ? Real(kFollowCameraDelay) : zero);
    if (Load8(camera + kIsNew) != 0)
        Store8(camera + kIsNew, 0);
    StoreFloat(view + kViewWidth, Real(kUsualPictureWidth));
    Store32(view, 1);

    // The user turns the camera with the sticks, if no menu gets them now
    const uint32_t controller = Call(ctx, base, signed_in_user_find, user);
    if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
    {
        const double perDegree = Real(kDegree);
        const double turnAround = Real(kButtonSettings + controller * 52), turnUp = Real(kTurnUpSpeeds + controller * 52);
        const auto Pressed = [&](uint32_t button) {
            Call(ctx, base, latched_value_get_real, button + controller * 256);
            return ctx.f1.f64;
        };
        const auto Stick = [&](uint32_t axis) { return Real(axis + controller * 256); };
        // The trigger makes everything faster
        const double pressed = Pressed(kButtons);
        ctx.f1.f64 = Real(kCameraFaster);
        ctx.f2.f64 = pressed;
        Call(ctx, base, game_pow);
        const double faster = Single(ctx.f1.f64);
        // Turn around the object
        if (Load8(camera + kCanTurn) != 0)
        {
            const uint32_t angles = camera + kAngles;
            const double height = Real(angles + 4);
            StoreFloat(angles, Single(Single(Stick(kStickAround) * Single(turnAround * perDegree)) * seconds + Real(angles)));
            StoreFloat(angles + 4, Single(Single(Stick(kStickUp) * Single(turnUp * perDegree)) * seconds + height));
            KeepAnglesInRange();
        }
        if (Load8(camera + kCanMove) != 0)
        {
            // To the side: that turns it, too, by at most a quarter turn. The farther away it is, the less
            const double distance = Real(camera + kDistance);
            if (distance != zero)
            {
                const double least = Real(kMinusQuarterTurn), most = Real(kQuarterTurn);
                const double change = Single(Single(Single(Single(Stick(kStickAside) / distance) * Real(kCameraSpeedAside)) * faster) * seconds);
                const double by = !(change > least) ? least : change < most ? change : most;
                StoreFloat(camera + kAngles, Single(Real(camera + kAngles) - by));
            }
            // Nearer or farther
            const double newDistance = -Single(Single(Single(Stick(kStickAhead) * Real(kCameraSpeedAhead)) * faster) * seconds - distance);
            StoreFloat(camera + kDistance, newDistance);
            // Two buttons move it up and down around the object
            const auto Rise = [&] { return Single(Single(Real(kCameraSpeedUp) / newDistance) * faster); };
            const uint32_t upAndDown = camera + kAngles + 4;
            if (Pressed(kRightShoulder) == one)
                StoreFloat(upAndDown, -Single(Rise() * seconds - Real(upAndDown)));
            else if (Pressed(kLeftShoulder) == one)
                StoreFloat(upAndDown, Single(Rise() * seconds + Real(upAndDown)));
            KeepAnglesInRange();
        }
    }

    // Keep the angle between its limits
    const double lowest = -Real(kFollowCameraMaxElevation), highest = -Real(kFollowCameraMinElevation), angle = Larger(Real(camera + kAngles + 4),
        lowest);
    StoreFloat(camera + kAngles + 4, angle < highest ? angle : highest);
    // And the distance: it depends on how large the object is, and vehicles need more
    const uint32_t whole = WholeObject();
    const double size = Real(Data(ctx, whole) + 44);
    const double factor = Load8(ObjectEntry(ctx, whole) + 3) == kVehicle ? Larger(Single(size * Real(kOneAndHalf)), one) : one;
    const double nearest = Larger(Single(Real(kFollowCameraNearest) * factor), Single(size * Real(kNumber1_1)));
    const double farthest = Larger(nearest, Single(Real(kFollowCameraFarthest) * factor));
    const double distance = Larger(Real(camera + kDistance), nearest);
    StoreFloat(camera + kDistance, distance < farthest ? distance : farthest);

    // From the angles to the directions
    KeepAnglesInRange();
    Call(ctx, base, vector3d_from_angles, view + kViewAhead, camera + kAngles);
    Call(ctx, base, vector3d_up_perpendicular, view + kViewAhead, view + kViewUp);
    // The middle of the whole object is what the camera looks at
    const uint32_t viewBits = Load32(view);
    Store32(view + kViewObject, WholeObject());
    Store32(view + 160, 1);
    Store32(view, viewBits | kHasObject);
    Call(ctx, base, object_get_center_of_mass, WholeObject(), view + kViewMiddle);
    Store32(view, Load32(view) | kHasMiddle);
    return Call(ctx, base, camera_observer_repair, view);
})

// The camera that flies freely: moves and turns it with the sticks, more slowly near walls and in small steps for films.
//   In:  r3 the camera
//        r4 user: which part of the screen
//        r5 leftover3: handed on
//        r6 view: gets the view
//        r7 and r8: only handed on
//        f1 seconds: the time since the last picture
// (name unconfirmed)
H3_REPLACE_INT(82296B28, camera_fly_update, {
    // Bits of the camera
    constexpr uint32_t kIsZoomed = 1 << 0, kStaysLevel = 1 << 1, kHitsWalls = 1 << 2, kCanTurn = 1 << 3, kCanMove = 1 << 4;
    constexpr uint32_t kStaysLevelNow = 1 << 5;
    // In the camera: its place, its angles {around, up or down, roll}, for how long it speeds up, for how long it rises or sinks, and bits
    constexpr uint32_t kPlace = 16, kAngles = 28, kRoll = 36, kFastTime = 40, kRiseTime = 44, kBits = 48;
    // In the view: where it is, how it moves, how far away, how wide it sees, ahead, up, how long the change to it takes
    constexpr uint32_t kViewPlace = 4, kViewMoves = 16, kViewDistance = 36, kViewWidth = 40, kViewAhead = 44, kViewUp = 56, kViewSmooth = 148;
    struct Vector { double x, y, z; };
    const double seconds = ctx.f1.f64;
    const uint32_t camera = ctx.r3.u32, user = ctx.r4.u32, view = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 624);
    const double zero = Real(kZero), one = Real(kOne);

    const auto VectorAt = [&](uint32_t at) { return Vector{Real(at), Real(at + 4), Real(at + 8)}; };
    const auto StoreVector = [&](uint32_t at, const Vector& v) {
        StoreFloat(at, v.x);
        StoreFloat(at + 4, v.y);
        StoreFloat(at + 8, v.z);
    };
    const auto Between = [](double value, double least, double most) { return !(value > least) ? least : value < most ? value : most; };
    // From two angles to a direction, and from that to the one square to it that points up the most
    const auto ToDirection = [&](uint32_t direction, uint32_t angles) { Call(ctx, base, vector3d_from_angles, direction, angles); };
    const auto LookAlongAngles = [&] {
        ToDirection(view + kViewAhead, camera + kAngles);
        Call(ctx, base, vector3d_up_perpendicular, view + kViewAhead, view + kViewUp);
    };
    // What the director of the cameras says for this part of the screen: which kind of camera it is
    const auto CameraKind = [&] {
        const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * 352;
        return CallMethod(ctx, base, director, 0);
    };

    // In a running game, with two settings of the player's controls switched on, some buttons do other things
    const bool isInGame = True(Call(ctx, base, game_counts_and_is_shown));
    const uint32_t controller = Call(ctx, base, signed_in_user_find, user);
    // Nothing moves without a controller, or while a menu gets what the player does
    if (controller != kNone && !True(Call(ctx, base, controller_is_taken, controller)))
    {
        // The buttons of this controller: how far one is pressed (0 to 1), and for how many ticks it has been held down
        const auto Pressed = [&](uint32_t button) {
            Call(ctx, base, latched_value_get_real, button + controller * 256);
            return ctx.f1.f64;
        };
        const auto HeldFor = [&](uint32_t button) { return Call(ctx, base, latched_value_get_byte, button + controller * 256) & 0xFF; };
        const auto Stick = [&](uint32_t axis) { return Real(axis + controller * 256); };
        const auto SetBits = [&](uint32_t bits, bool isOn) { Store32(camera + kBits, isOn ? Load32(camera + kBits)
            | bits : Load32(camera + kBits) & ~bits); };
        // A speed that grows with time along a curve, up to `most`
        const auto Grow = [&](double most, double time, double fullTime, uint32_t curve) {
            ctx.f1.f64 = Between(Single(time / fullTime), zero, one);
            Call(ctx, base, transition_function_evaluate, Load16(curve));
            return Single(ctx.f1.f64 * Single(most - one) + one);
        };
        // This player's settings {how fast to turn: around, up and down (degrees), .., +40 (2 bytes) how the button to stay level works,
        // +44 the speed, +48 how much the trigger speeds it up}
        // (This block copies the player's own settings for the camera onto the stack)
        const uint32_t settings = frame.Address(128);
        const double turnAround = Real(kButtonSettings + controller * 52), turnUp = Real(kTurnUpSpeeds + controller * 52);
        Call(ctx, base, memory_copy, settings, kButtonSettings + controller * 52, 52u);

        // Turn it with the right stick; the angle up and down stays between its limits
        const uint32_t bits = Load32(camera + kBits);
        if ((bits & kCanTurn) != 0)
        {
            const double perDegree = Real(kDegree), zoom = (bits & kIsZoomed) != 0 ? Real(kCameraZoomTurn) : one;
            const double around = Single(Single(Single(Stick(kStickAround) * zoom) * Real(kCameraTurnAround)) * Single(turnAround * perDegree));
            const double up = Single(Single(Single(Stick(kStickUp) * zoom) * Real(kCameraTurnUp)) * Single(turnUp * perDegree));
            StoreFloat(camera + kAngles, Single(around * seconds + Real(camera + kAngles)));
            const double height = Single(up * seconds + Real(camera + kAngles + 4));
            StoreFloat(camera + kAngles + 4, Between(height, Real(kNumberMinus1_49226), Real(kNumber1_49226)));
        }

        // The trigger makes it fly faster: the farther it is pressed, and the longer
        double factor = one;
        if (!isInGame)
        {
            if (const double pressed = Pressed(kButtons); pressed != zero)
            {
                double faster = Single(Single(Real(kCameraFaster) - one) * pressed + one);
                if (const double fullTime = Real(kCameraFasterTime); fullTime != zero && faster > one)
                    faster = Grow(faster, Real(camera + kFastTime), fullTime, kCameraFasterCurve);
                const double both = Single(Real(settings + 48) * faster);
                factor = both > one ? both : one;
                StoreFloat(camera + kFastTime, Single(Real(camera + kFastTime) + seconds));
            }
            else
                StoreFloat(camera + kFastTime, zero);
            // For this kind of camera one can choose among several speeds, too
            if (CameraKind() == 5)
            {
                factor = Single(Single(double(int32_t(Load32(kFilmCameraSpeeds
                    + Load32(kFilmCameraSpeed) * 4))) * Real(kFlyingCameraSpeed)) * factor);
            }
        }
        const double speed = Single(Single(Real(kFlyingCameraSpeed) * factor) * Real(settings + 44));

        // The way that the camera looks to, and the way to its left (up x ahead)
        const uint32_t place = frame.Address(32), aheadAt = frame.Address(48), leftAt = frame.Address(96);
        Copy(place, camera + kPlace, 12);
        ToDirection(aheadAt, camera + kAngles);
        Vector ahead = VectorAt(aheadAt);
        StoreVector(leftAt, {Single(Single(ahead.z * zero) - ahead.y), Single(ahead.x - Single(ahead.z * zero)),
            Single(ahead.y * zero - Single(ahead.x * zero))});
        Call(ctx, base, vector3d_normalize, leftAt);

        // A button makes it stay at its height when it flies ahead: as long as it is held down (0), or until it is pressed again (1)
        if (const uint32_t how = SignedShort(settings + 40); how == 0)
            SetBits(kStaysLevelNow, Pressed(kLeftStickPress) == one);
        else if (how == 1)
        {
            if (HeldFor(kLeftStickPress) == 1)
                SetBits(kStaysLevelNow, (Load32(camera + kBits) & kStaysLevelNow) == 0);
        }
        else
            SetBits(kStaysLevelNow, false);
        const uint32_t bitsNow = Load32(camera + kBits);
        if (isInGame || (bitsNow & (kStaysLevel | kStaysLevelNow)) != 0)
        {
            StoreFloat(aheadAt + 8, zero);
            Call(ctx, base, vector3d_normalize, aheadAt);
            ahead = {Real(aheadAt), Real(aheadAt + 4), Real(aheadAt + 8)};
        }

        if ((bitsNow & kCanMove) != 0)
        {
            // Ahead and to the side with the left stick
            const double byAhead = Single(Single(Single(Stick(kStickAhead) * Real(kCameraSpeedAhead)) * speed) * seconds);
            const double byLeft = Single(Single(Single(Stick(kStickAside) * Real(kCameraSpeedAside)) * speed) * seconds);
            // New place = old place + ahead * how far + left * how far
            const Vector left = VectorAt(leftAt), old = VectorAt(place);
            StoreVector(place, {Single(byLeft * left.x + Single(byAhead * ahead.x + old.x)),
                Single(left.y * byLeft + Single(ahead.y * byAhead + old.y)),
                Single(left.z * byLeft + Single(byAhead * ahead.z + old.z))});

            // Up and down with two more buttons. The longer one is held down, the faster
            const double riseSpeed = Real(kCameraSpeedUp);
            const double rises = Pressed(isInGame ? kRightTrigger : kRightShoulder), sinks = Pressed(isInGame ? kButtons : kLeftShoulder);
            double rise = Single(riseSpeed * Single(rises - sinks));
            Vector up = {zero, zero, one};
            if (!isInGame)
            {
                if (const double fullTime = Real(kCameraRiseTime); rise != zero && fullTime > zero)
                {
                    const double time = Real(camera + kRiseTime), faster = Grow(riseSpeed, time, fullTime, kCameraRiseCurve);
                    StoreFloat(camera + kRiseTime, Single(time + seconds));
                    rise = Single((rise < zero ? -1.0 : 1.0) * (faster > one ? faster : one));
                }
                else
                    StoreFloat(camera + kRiseTime, zero);
                LookAlongAngles();
                up = VectorAt(view + kViewUp);
            }
            // And upwards in the same way
            const double byUp = Single(Single(rise * speed) * seconds);
            const Vector now = VectorAt(place);
            StoreVector(place, {Single(up.x * byUp + now.x), Single(up.y * byUp + now.y), Single(up.z * byUp + now.z)});
        }

        // In a running game two buttons change how fast it flies
        if (isInGame)
        {
            if (HeldFor(kButtonUp) == 0)
            {
                if (HeldFor(kArrowDown) != 0)
                    StoreFloat(kFlyingCameraSpeed, Single(Real(kFlyingCameraSpeed) * Real(kNumber0_970874)));
            }
            else
                StoreFloat(kFlyingCameraSpeed, Single(Real(kFlyingCameraSpeed) * Real(kNumber1_03)));
        }
        // One more switches the zoom on and off
        if (HeldFor(kRightStickPress) == 1)
        {
            Store32(camera + kBits, Load32(camera + kBits) ^ kIsZoomed);
            StoreFloat(view + 208, Real(kCameraZoomTime));
            Store8(view + 188, 1);
        }

        // It may not go through walls
        if ((Load32(camera + kBits) & kHitsWalls) != 0)
        {
            const uint32_t way = frame.Address(112), what = frame.Address(88), found = frame.Address(64);
            const Vector to = VectorAt(place), from = VectorAt(camera + kPlace);
            const Vector move = {Single(to.x - from.x), Single(to.y - from.y), Single(to.z - from.z)};
            StoreVector(way, move);
            Store32(what, Load32(kLineTestSolid) | 0x100004);
            Store32(what + 4, Load32(kLineTestSolidHow) | 1);
            // How far does it move at all?
            const double length = Single(std::sqrt(Single(move.x * move.x + Single(move.z * move.z + Single(move.y * move.y)))));
            if (std::fabs(length) < Real(kTenThousandth))
            {
                // It stands still. If it is inside of an object (4), go back a bit
                Store32(found, 0x100001);
                Store32(found + 4, 0x7FFF);
                Call(ctx, base, place_is_blocked, h3::native::Whole{Load64(found)}, camera + kPlace, kNone, kNone, found);
                if (Load32(found) == 4)
                {
                    // (The game wants to try five places, each one nearer to the camera, and to take the first one that is inside of the level.
                    // But it makes a mistake when it looks at the answer: so it always takes the first one)
                    const double back = Real(kNumberMinus0_08);
                    const Vector look = VectorAt(view + kViewAhead);
                    StoreVector(aheadAt, {Single(Single(look.x * back) + from.x), Single(Single(look.y * back) + from.y),
                        Single(Single(look.z * back) + from.z)});
                    Call(ctx, base, cluster_reference_from_point, found, aheadAt);
                    Copy(place, aheadAt, 12);
                    Copy(camera + kPlace, aheadAt, 12);
                }
            }
            // Slide along the walls. The last arguments lie on the stack: where the rest of the way goes, and two more
            Store32(frame.Address(4), way);
            Store16(frame.Address(14), 3);
            Store32(frame.Address(20), frame.Address(288));
            ctx.f2.f64 = Real(kCameraRadius);
            Call(ctx, base, ball_move_until_hit, h3::native::Whole{Load64(what)}, camera + kPlace, way, way, 3u, kNone, kNone, place);
        }

        // With the free camera a button jumps to what it looks at
        if (CameraKind() == 3 && HeldFor(kButtonA) == 1)
        {
            const uint32_t line = frame.Address(72), hit = frame.Address(192), hitPlace = hit + 8;
            Store16(hit + 32, kNone);
            ToDirection(line, camera + kAngles);
            const double far = Real(kTwoThousand);
            const Vector direction = VectorAt(line);
            StoreVector(line, {Single(direction.x * far), Single(direction.y * far), Single(direction.z * far)});
            if (True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kLineTestCamera)}, 0u, place, line, kNone, kNone,
                kNone, hit)) && True(Call(ctx, base, vector3d_in_world_bounds, hitPlace)))
            {
                // The farther, the longer it takes: a second at least. It stops a bit before the place
                const double time = Single(Real(hit + 4) * Real(kFifty)), nearly = Real(kNumber0_0005);
                StoreFloat(view + kViewSmooth, time < one ? one : time);
                const Vector way = VectorAt(line), there = VectorAt(hitPlace);
                StoreVector(place, {-Single(way.x * nearly - there.x), -Single(way.y * nearly - there.y), -Single(way.z * nearly - there.z)});
            }
        }
        CameraKind();  // (the answer isn't used)
        // Here it is now
        Copy(camera + kPlace, place, 12);
    }

    // From the angles to the directions once more, and then roll: turn "up" around "ahead"
    LookAlongAngles();
    ctx.f1.f64 = Real(camera + kRoll);
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = Real(camera + kRoll);
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    const Vector ahead = VectorAt(view + kViewAhead), up = VectorAt(view + kViewUp);
    // (Rodrigues' formula: up * cos + (ahead x up) * sin + ahead * (ahead . up) * (1 - cos))
    const double along = Single(Single(ahead.z * up.z + Single(ahead.x * up.x + Single(ahead.y * up.y))) * Single(one - cosine));
    StoreVector(view + kViewUp,
        {-Single(Single(up.y * ahead.z - Single(ahead.y * up.z)) * sine - Single(ahead.x * along + Single(up.x * cosine))),
            -Single(Single(ahead.x * up.z - Single(up.x * ahead.z)) * sine - Single(up.y * cosine + Single(along * ahead.y))),
            -Single(Single(up.x * ahead.y - Single(ahead.x * up.y)) * sine - Single(up.z * cosine + Single(along * ahead.z)))});

    // How long the change to this view takes at least
    const double setting = Real(kCameraDelay), shortest = isInGame && setting == zero ? Real(kThreeTenths) : setting;
    const double smooth = Real(view + kViewSmooth);
    StoreFloat(view + kViewSmooth, smooth > shortest ? smooth : shortest);
    // Its place; it doesn't move by itself, and looks from right there
    Copy(view + kViewPlace, camera + kPlace, 12);
    Store32(view + kViewMoves, Load32(kZeroVector));
    Store32(view + kViewMoves + 4, Load32(kZeroVectorY));
    Store32(view + kViewMoves + 8, Load32(kZeroVectorZ));
    StoreFloat(view + kViewDistance, zero);
    // How wide the picture is
    const bool isZoomed = (Load32(camera + kBits) & kIsZoomed) != 0;
    const double width = isZoomed ? Single(Real(kCameraZoomAngle) * Real(kDegree)) : Real(kUsualPictureWidth);
    const double scaled = Single(Real(kCameraFovScale) * width), narrowest = Real(kNarrowestPicture), widest = Real(kWidestPicture);
    const double notTooNarrow = scaled > narrowest ? scaled : narrowest;
    StoreFloat(view + kViewWidth, notTooNarrow < widest ? notTooNarrow : widest);
    Store32(view, 2049);
    return Call(ctx, base, camera_observer_repair, view);
})

// The camera for a player who has died: stays behind the body, or looks at who did it.
//   In:  r3 camera: the camera {.., +4 the player's character, .., +16 where the eyes were, +28 the angles, +36 how far from the body, +40
//          how wide the view is, +44 for how long the player has been dead, .., +52 who did it, +56 (byte) 1 if it stays where the eyes
//          were, +57 (byte) which user}
//        r6 view: gets the view {bits, +4 the place, +16 its movement, .., +36 the distance, +40 how wide, +44 forward, +56 up, +68 the
//          speed, .., +136 the middle of what is looked at, +148 how long the change to this view takes, ..}
//        f1 seconds: the time since the last picture
H3_REPLACE_INT(822978E0, camera_dead_update, {
    const double seconds = ctx.f1.f64;
    const uint32_t camera = ctx.r3.u32, view = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kIsSet = 1, kHasMiddle = 1024, kViewSize = 968, kWaitsForPlayers = 63521;
    const uint32_t unit = Load32(camera + 4);
    // Does the player still have a body?
    if (unit != kNone)
    {
        if (Load8(ObjectEntry(ctx, unit) + 3) == 0)
        {
            // Two kinds of this camera. When the body has a certain mark (bit 4 at +1096), it stays where the eyes were from then on
            if (Load8(camera + 56) == 0 && (Load16(Data(ctx, unit) + 1096) >> 4 & 1) != 0)
            {
                const uint32_t user = Load8(camera + 57);
                Store8(camera + 56, 1);
                Copy(camera + 16, TlsSlot(ctx, tls::kObservers) + user * kViewSize + 272, 12);
            }
            // The first bone of the body: {.., +40 its place}
            const auto Bone = [&] {
                const uint32_t data = Data(ctx, Load32(camera + 4));
                return data + SignedShort(data + 316);
            };
            const uint32_t place = view + 4, forward = view + 44, up = view + 56;
            const double zero = Real(kZero);
            if (Load8(camera + 56) != 0)
            {
                // It looks from the eyes at the body. If there is no direction, it looks down
                Copy(place, camera + 16, 12);
                const uint32_t bone = Bone();
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(forward + i, Single(Real(bone + 40 + i) - Real(camera + 16 + i)));
                Call(ctx, base, vector3d_normalize_with_fallback, forward, kDownwards);
                Call(ctx, base, vector3d_up_perpendicular, forward, up);
                StoreFloat(view + 40, Real(camera + 40));
                // The view moves as fast as the body
                Call(ctx, base, object_get_velocities, Load32(camera + 4), view + 68, 0u);
                Store32(view, kIsSet);
                const double timeLeft = Single(Real(kDeadCameraTime) - Real(camera + 44));
                StoreFloat(view + 148, timeLeft < zero ? zero : timeLeft);
            }
            else
            {
                // It looks at the body from a distance, a bit higher
                Copy(place, Bone() + 40, 12);
                StoreFloat(place + 8, Single(Real(place + 8) + Real(kDeadCameraHeight)));
                // Is it known who did it? Then turn to that one, but don't look down too steeply
                const uint32_t angles = camera + 28;
                if (const uint32_t killer = Load32(camera + 52); killer != kNone)
                {
                    const uint32_t killerPlace = frame.Address(0);
                    Call(ctx, base, object_get_origin, killer, killerPlace);
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(forward + i, Single(Real(killerPlace + i) - Real(place + i)));
                    Call(ctx, base, vector3d_to_angles, angles, forward);
                    const double lowest = -Real(kDeadCameraHighest), pitch = Real(angles + 4);
                    StoreFloat(angles + 4, lowest > pitch ? lowest : pitch);
                }
                Call(ctx, base, vector3d_from_angles, forward, angles);
                Call(ctx, base, vector3d_up_perpendicular, forward, up);
                StoreFloat(view + 36, Real(camera + 36));
                // Does the game wait until the players come back? Then the camera goes back slowly
                if (Load8(TlsSlot(ctx, kGame) + kWaitsForPlayers) != 0)
                {
                    // How much of six seconds is over, 0 to 1, along a curve (its square root)
                    const double one = Real(kOne), part = Single(Real(camera + 44) * Real(kSixth));
                    ctx.f1.f64 = part < one ? part : one;
                    ctx.f2.f64 = std::bit_cast<double>(Load64(kSquareRoot));
                    Call(ctx, base, game_pow);
                    const double curve = Single(ctx.f1.f64);
                    // 0.9 units in a second at first, 0.25 at the end; but not farther than five times the usual distance
                    const double speed = Single(Single(one - curve) * Real(kNineTenths) + Single(curve * Real(kQuarter)));
                    const double distance = Single(speed * seconds + Real(camera + 36));
                    const double farthest = Single(Real(kDeadCameraDistance) * Real(kFive));
                    StoreFloat(camera + 36, distance > farthest ? farthest : distance);
                }
                StoreFloat(view + 40, Real(camera + 40));
                // Nothing of this view moves by itself
                Copy(view + 16, kZeroVector, 12);
                Copy(view + 68, kZeroVector, 12);
                Store32(view, kIsSet);
                const double shortest = Real(kDeadCameraDelay), timeLeft = Single(Real(kDeadCameraTime) - Real(camera + 44));
                StoreFloat(view + 148, shortest > timeLeft ? shortest : timeLeft);
                StoreFloat(view + 192, zero);
                Store8(view + 184, 3);
                // In the first moment: begin close to the body
                if (Real(camera + 44) == zero)
                {
                    Store8(view + 187, 3);
                    StoreFloat(view + 36, Real(kDeadCameraFirstDistance));
                    StoreFloat(view + 204, zero);
                }
            }
        }
        // The camera looks at the middle of the body, or of what carries it (a vehicle)
        uint32_t carrier = kNone;
        for (uint32_t next = Load32(camera + 4); next != kNone; next = Load32(Data(ctx, next) + 16))
            carrier = next;
        Call(ctx, base, object_get_center_of_mass, carrier, view + 136);
        Store32(view, Load32(view) | kHasMiddle);
    }
    StoreFloat(camera + 44, Single(Real(camera + 44) + seconds));
    return Call(ctx, base, camera_observer_repair, view);
})

// Says which view of the player the camera for the dead stands for.
//   In:  r3 the camera
//   Out: r3 = 3, or 0 if the byte at +16 is set
// (name unconfirmed)
H3_REPLACE_INT(82297E30, camera_dead_get_mode, {
    const uint32_t camera = ctx.r3.u32;
    return Load8(camera + 16) != 0 ? 0 : 3;
})

// Adds a ball to a shape for tests with something thick: the ball itself, one lower by the thing's height, and the pillar between them.
//   In:  r3 place: where the ball is
//        r6 surface: what kind of surface it is
//        r7 part2: which part it belongs to
//        r8 the object, or kNone
//        r9 which: one more number for it
//        r10 flags: marks for it
//        r1 + 100 shape: the shape: how many balls, pillars and walls, then the lists
//        f1 height: how high the thing is that is tested
//        f2 radius: how thick the thing is
H3_REPLACE_INT(822989A8, collision_shape_add_ball, {
    // (The ninth argument and those after it lie on the caller's stack)
    const uint32_t home = ctx.r1.u32, shape = Load32(home + 100), value = Load16(home + 94), more = Load8(home + 87);
    const uint32_t place = ctx.r3.u32, surface = ctx.r6.u32, part = ctx.r7.u32, object = ctx.r8.u32, which = ctx.r9.u32, flags = ctx.r10.u32;
    const double height = ctx.f1.f64, radius = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMost = 256;  // of each kind
    // The balls: 36 bytes each, from +8 on {whose it is (20 bytes), +20 the middle, +32 how thick}
    const auto Ball = [&](uint32_t number) { return shape + 8 + number * 36; };
    // The pillars: 48 bytes each, from +9224 on {whose it is, +20 where it stands, +32 how it goes up, +44 how thick}
    const auto Pillar = [&](uint32_t number) { return shape + 9224 + number * 48; };
    // Notes to whom a ball or a pillar belongs, so that a hit can be told from others
    const auto NoteOwner = [&](uint32_t at) {
        Store32(at, surface);
        Store32(at + 4, part);
        Store32(at + 8, object);
        Store32(at + 12, which);
        Store8(at + 16, flags);
        Store8(at + 17, more);
        Store16(at + 18, value);
    };

    // The ball itself
    uint32_t count = SignedShort(shape);
    if (count < kMost)
    {
        Store16(shape, count + 1);
        NoteOwner(Ball(count));
        Copy(Ball(count) + 20, place, 12);
        StoreFloat(Ball(count) + 32, radius);
    }
    // A thing without height is only a ball
    const double zero = Real(kZero);
    if (!(height > zero))
        return ctx.r3.u32;

    // The lower ball
    count = SignedShort(shape);
    const double lowZ = Single(Real(place + 8) - height);
    const auto StoreLowPlace = [&](uint32_t at) {
        StoreFloat(at, Real(place));
        StoreFloat(at + 4, Real(place + 4));
        StoreFloat(at + 8, lowZ);
    };
    if (int32_t(count) < int32_t(kMost))
    {
        Store16(shape, count + 1);
        NoteOwner(Ball(count));
        StoreLowPlace(Ball(count) + 20);
        StoreFloat(Ball(count) + 32, radius);
    }
    // The pillar between both, straight up
    const uint32_t pillars = SignedShort(shape + 2);
    if (pillars >= kMost)
        return ctx.r3.u32;
    Store16(shape + 2, pillars + 1);
    const uint32_t pillar = Pillar(pillars);
    NoteOwner(pillar);
    StoreLowPlace(pillar + 20);
    StoreFloat(pillar + 32, zero);
    StoreFloat(pillar + 36, zero);
    StoreFloat(pillar + 40, height);
    StoreFloat(pillar + 44, radius);
    return ctx.r3.u32;
})

// Adds a pillar along an edge to a shape for tests with something thick: the pillar itself, one lower by the thing's height, and the
// wall between them.
//   In:  r3 place: where the edge begins
//        r4 along: how it goes on
//        r7 surface: what kind of surface it is
//        r8 part2: which part it belongs to
//        r9 the object, or kNone
//        r10 which: one more number for it
//        r1 + 108 shape: the shape: how many balls, pillars and walls, then the lists
//        f1 height: how high the thing is that is tested
//        f2 radius: how thick the thing is
//   Out: r3 = a leftover
H3_REPLACE_INT(82298B20, collision_shape_add_pillar, {
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack: the arguments that have no register
    const uint32_t shape = Load32(home + 108);
    const uint32_t material = Load16(home + 102);
    const uint32_t more = Load8(home + 95);
    const uint32_t flags = Load8(home + 87);
    const double radius = ctx.f2.f64;
    const double height = ctx.f1.f64;
    const uint32_t place = ctx.r3.u32, along = ctx.r4.u32, surface = ctx.r7.u32, part2 = ctx.r8.u32, object = ctx.r9.u32, which = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);

    // The lists of the shape: 256 pillars and 256 walls at most
    constexpr uint32_t kMost = 256;
    constexpr uint32_t kPillarCount = 2, kPillars = 9224, kPillarBytes = 48;
    constexpr uint32_t kWallCount = 4, kWalls = 21512, kWallBytes = 112;
    // Each piece begins with the same 20 bytes, which say what it belongs to
    auto describePiece = [&](uint32_t piece) {
        Store32(piece, surface);
        Store32(piece + 4, part2);
        Store32(piece + 8, object);
        Store32(piece + 12, which);
        Store8(piece + 16, flags);
        Store8(piece + 17, more);
        Store16(piece + 18, material);
    };

    // Adds a pillar along the edge, or one that is lower by the thing's height
    auto addPillar = [&](uint32_t index, bool isLow) {
        Store16(shape + kPillarCount, index + 1);
        const uint32_t pillar = shape + kPillars + index * kPillarBytes;
        describePiece(pillar);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            Store32(pillar + 20 + i, Load32(place + i));  // where it begins
            Store32(pillar + 32 + i, Load32(along + i));  // how it goes on
        }
        if (isLow)
            StoreFloat(pillar + 28, Single(Real(place + 8) - height));
        StoreFloat(pillar + 44, radius);
    };
    const uint32_t count = SignedShort(shape + kPillarCount);
    if (count < kMost)
        addPillar(count, false);
    // Something without height gives nothing more
    const double zero = Real(kZero);
    if (!(height > zero))
        return place;
    if (const uint32_t countNow = SignedShort(shape + kPillarCount); int32_t(countNow) < int32_t(kMost))
        addPillar(countNow, true);

    // The direction in which the wall between the two pillars looks: at right angles to the edge, seen from above. An edge that goes
    // straight up has none
    const uint32_t side = frame.Address(0);
    StoreFloat(side, -Real(along + 4));
    StoreFloat(side + 4, Real(along));
    Call(ctx, base, vector2d_normalize, side);
    if (ctx.f1.f64 == zero)
        return side;

    // Its four corners: the beginning and the end of the edge, and both lower by the thing's height
    const uint32_t corners = frame.Address(16);
    auto setCorner = [&](uint32_t index, double x, double y, double z) {
        StoreFloat(corners + index * 12, x);
        StoreFloat(corners + index * 12 + 4, y);
        StoreFloat(corners + index * 12 + 8, z);
    };
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    const double endX = Single(Real(along) + x), endY = Single(Real(along + 4) + y), endZ = Single(z + Real(along + 8));
    setCorner(0, x, y, z);
    setCorner(1, endX, endY, endZ);
    setCorner(2, endX, endY, Single(endZ - height));
    setCorner(3, x, y, Single(z - height));

    // Adds a side of the wall
    auto addWall = [&](double normalX, double normalY, double distance) {
        const uint32_t index = SignedShort(shape + kWallCount);
        if (int32_t(index) >= int32_t(kMost))
            return false;
        Store16(shape + kWallCount, index + 1);
        const uint32_t wall = shape + kWalls + index * kWallBytes;
        describePiece(wall);
        const uint32_t normal = wall + 20;
        StoreFloat(normal, normalX);
        StoreFloat(normal + 4, normalY);
        StoreFloat(normal + 8, zero);
        StoreFloat(wall + 32, distance);
        StoreFloat(wall + 36, radius);
        // The corners are kept flat, without the axis (x, y, z) in which the wall looks most
        const double sizeX = std::fabs(Real(normal)), sizeY = std::fabs(Real(normal + 4)), sizeZ = std::fabs(Real(normal + 8));
        const uint32_t axis = !(sizeZ < sizeY) && !(sizeZ < sizeX) ? 2 : sizeY < sizeX ? 0 : 1;
        const uint32_t isForward = Real(normal + axis * 4) > zero ? 1 : 0;
        Store16(wall + 40, axis);
        Store8(wall + 42, isForward);
        Store32(wall + 44, 4);  // so many corners
        // Which two axes are left, and in which order
        const uint32_t axes = kFlatAxes + (axis * 2 + isForward) * 6;
        for (uint32_t i = 0; i < 4; ++i)
        {
            StoreFloat(wall + 48 + i * 8, Real(corners + i * 12 + SignedShort(axes) * 4));
            StoreFloat(wall + 52 + i * 8, Real(corners + i * 12 + SignedShort(axes + 2) * 4));
        }
        return true;
    };
    const double normalX = Real(side), normalY = Real(side + 4);
    const double distance = Single(x * normalX + Single(y * normalY));
    addWall(normalX, normalY, distance);
    // The other side looks the other way, and its corners go round the other way, too
    setCorner(1, x, y, Single(z - height));
    setCorner(3, endX, endY, endZ);
    const bool isAdded = addWall(-normalX, -normalY, -distance);
    return isAdded ? kFlatAxes + 2 : Load32(corners + 3 * 12 + 8);
})

// Adds a flat wall with corners to a shape for tests with something thick.
//   In:  r3 corners: how many corners (2 bytes)
//        r4 places: the corners, 12 bytes each
//        r5 plane: the plane of the wall {the direction in which it looks, +12 its distance}
//        r8 surface: what kind of surface it is
//        r9 part: which part it belongs to
//        r10 the object, or NONE
//        r1 + 84 which, + 95 flags (byte), + 103 more (byte), + 110 material (2 bytes): more facts about it
//        r1 + 116 shape: the shape: how many balls, pillars and walls (2 bytes each), then the lists
//        f1 height: how high the thing is that is tested
//        f2 radius: how thick the thing is
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82299020, collision_shape_add_wall, {
    constexpr uint32_t kWallCount = 4, kWalls = 21512, kWallSize = 112;  // in the shape
    constexpr int32_t kMostWalls = 256;
    // A wall {the surface, the part, the object, which, (byte) flags, (byte) more, (2 bytes) material, then: }
    constexpr uint32_t kPlane = 20, kDistance = 32, kRadius = 36, kAxis = 40, kLooksUp = 42, kCornerCount = 44, kCorners = 48;
    enum Axis : uint32_t { kX = 0, kY = 1, kZ = 2 };
    const uint32_t corners = ctx.r3.u32, places = ctx.r4.u32, plane = ctx.r5.u32, surface = ctx.r8.u32, part = ctx.r9.u32;
    const uint32_t object = ctx.r10.u32, more = ctx.r1.u32 + 84;  // the caller's part of the stack
    const uint32_t shape = Load32(ctx.r1.u32 + 116);
    const double height = ctx.f1.f64, radius = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t count = Short(shape + kWallCount);
    if (count >= kMostWalls)
        return corners;
    const uint32_t wall = shape + kWalls + uint32_t(count) * kWallSize;
    Store16(shape + kWallCount, uint32_t(count) + 1);
    Store32(wall, surface);
    Store32(wall + 4, part);
    Store32(wall + 8, object);
    Store32(wall + 12, Load32(more));
    Store8(wall + 16, Load8(more + 11));
    Store8(wall + 17, Load8(more + 19));
    Store16(wall + 18, Load16(more + 26));
    Copy(wall + kPlane, plane, 16);
    StoreFloat(wall + kRadius, radius);

    // A wall is easier to test in two dimensions: leave out the axis to which it looks the most
    const double sizeX = std::fabs(Real(wall + kPlane)), sizeY = std::fabs(Real(wall + kPlane + 4));
    const double sizeZ = std::fabs(Real(wall + kPlane + 8));
    const uint32_t axis = !(sizeZ < sizeY) && !(sizeZ < sizeX) ? kZ : sizeY < sizeX ? kX : kY;
    Store16(wall + kAxis, axis);
    // Does it look forwards or backwards along this axis?
    Store8(wall + kLooksUp, Real(wall + kPlane + axis * 4) > Real(kZero));
    Store32(wall + kCornerCount, Signed16(corners));

    // Which two of the three numbers of a corner stay is in a small table, a row for each axis and direction: 2 bytes for each number
    const uint32_t row = kFlatAxes + (axis * 2 + Load8(wall + kLooksUp)) * 6, firstAxis = SignedShort(row), secondAxis = SignedShort(row + 2);
    for (int32_t i = 0; i < int32_t(Load32(wall + kCornerCount)); ++i)
    {
        const uint32_t from = places + uint32_t(i) * 12, to = wall + kCorners + uint32_t(i) * 8;
        const double first = Real(from + firstAxis * 4), second = Real(from + secondAxis * 4);
        StoreFloat(to, first);
        StoreFloat(to + 4, second);
    }
    // A wall that looks down: a thing with height hits it with its top, so put the wall lower by this height
    if (!(height > Real(kZero)) || !(Real(plane + 8) < Real(kZero)))
        return corners;
    StoreFloat(wall + kDistance, -Single(Real(wall + kPlane + 8) * height - Real(wall + kDistance)));
    // If the height is one of the two numbers that stayed, the corners go down, too
    if (axis == kZ)
        return corners;
    const uint32_t heights = wall + kCorners + (secondAxis == kZ ? 4 : 0);
    for (int32_t i = 0; i < int32_t(Load32(wall + kCornerCount)); ++i)
        StoreFloat(heights + uint32_t(i) * 8, Single(Real(heights + uint32_t(i) * 8) - height));
    return corners;
})

// Writes the time that is left in this round, such as "4:05".
//   In:  r3 text: gets the text
//   Out: r3 = a leftover
H3_REPLACE_INT(8229A880, round_time_get_text, {
    const uint32_t text = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1600);
    const uint32_t minutesText = frame.Address(32), secondsText = frame.Address(544), both = frame.Address(1056);
    Store16(both, 0);
    // How many seconds are left; never less than 0
    const int32_t left = Short(TlsSlot(ctx, tls::kGameEngineGlobals) + 63884);
    const uint32_t time = left <= 0 ? 0 : uint32_t(left), minutes = time / 60, seconds = time % 60;
    Store16(minutesText, 0);
    Store16(secondsText, 0);
    // The minutes (with none left it uses another pattern), and the seconds, always with two digits
    Call(ctx, base, wide_text_print_256, minutesText, minutes == 0 ? kData587A8 : kData00C80, minutes);
    Call(ctx, base, wide_text_print_256, secondsText, seconds <= 9 ? kText0D : kData00C80, seconds);
    // Put both together, with ":" between them
    Call(ctx, base, wide_text_print_256, both, kTextSS, minutesText, secondsText);
    return Call(ctx, base, wide_text_print, text, 20u, kData3E030, both);
})

// Gives the text for a place in the results, such as "1st".
//   In:  r3 which: the place, 0 to 15
//        r4 text: gets the text
//   Out: r3 = a leftover
H3_REPLACE_INT(8229A978, place_get_text, {
    constexpr uint32_t kFirstPlace = 208, kPlaces = 16;  // the game's names "mp_1st_place" to "mp_16th_place" are 208 to 223
    const uint32_t which = ctx.r3.u32, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    for (uint32_t i = 0; i < kPlaces; ++i)
        Store32(frame.Address(i * 4), kFirstPlace + i);
    // The text itself comes from the texts of the match, in the language of the console
    const uint32_t name = which < kPlaces ? Load32(frame.Address(which * 4)) : 0;
    return Call(ctx, base, multiplayer_text_get, name, text);
})

// Says whether a teleporter leads from one place to another.
//   In:  r3 from: the one place
//        r4 to: the other place
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8229C658, teleporter_connects_places, {
    constexpr uint32_t kTeleporterSize = 112, kPlace = 64, kObject = 96;
    enum Kind : uint32_t { kBothWays = 9, kEntranceOnly = 10, kExitOnly = 11 };
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // All teleporters of the level: {.., +64 where, .., +76 how thick, .., +96 the object}
    const uint32_t teleporters = TlsSlot(ctx, tls::kGameEngineGlobals) + 0x13DD4, count = Load32(teleporters + 3584);
    // What the level says about one: {.., +2 (byte) which kind of place, .., +5 (byte) the number of its channel}
    const auto Settings = [&](uint32_t teleporter) {
        const uint32_t data = Data(ctx, Load32(teleporter + kObject));
        return data + SignedShort(data + 340);
    };
    // How far away a place is, in each direction
    const auto Way = [&](uint32_t place, uint32_t teleporter, uint32_t axis) {
        return Single(Real(place + axis) - Real(teleporter + kPlace + axis));
    };

    for (uint32_t i = 0; i < count; ++i)
    {
        // An entrance less than 1 unit away from the first place?
        const uint32_t entrance = teleporters + i * kTeleporterSize, itsSettings = Settings(entrance), kind = Load8(itsSettings + 2);
        if (kind != kBothWays && kind != kEntranceOnly)
            continue;
        const double fromX = Way(from, entrance, 0), fromZ = Way(from, entrance, 8), fromY = Way(from, entrance, 4);
        if (!(Single(fromY * fromY + Single(fromZ * fromZ + Single(fromX * fromX))) < Real(kOne)))
            continue;
        // And an exit of the same channel less than 1 unit away from the second?
        for (uint32_t k = 0; k < count; ++k)
        {
            const uint32_t exit = teleporters + k * kTeleporterSize;
            if (exit == entrance)
                continue;
            const uint32_t settings = Settings(exit), otherKind = Load8(settings + 2);
            if ((otherKind != kBothWays && otherKind != kExitOnly) || Load8(settings + 5) != Load8(itsSettings + 5))
                continue;
            const double toX = Way(to, exit, 0), toZ = Way(to, exit, 8), toY = Way(to, exit, 4);
            if (Single(toY * toY + Single(toX * toX + Single(toZ * toZ))) < Real(kOne))
                return 1;
        }
    }
    return 0;
})

// Chooses by chance one of the exits that belong to a teleporter and are free.
//   In:  r3 entrance: the teleporter
//        r4 object: what goes through
//   Out: r3 = the exit, or 0
H3_REPLACE_INT(8229D2D8, teleporter_choose_exit, {
    constexpr uint32_t kTeleporterSize = 112, kObject = 96;
    enum Kind : uint32_t { kBothWays = 9, kExitOnly = 11 };
    const uint32_t entrance = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 208);
    // All teleporters of the map are in one list, 112 bytes each: {.., +96 the object}
    const auto Teleporters = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 0x13DD4; };
    const auto Count = [&] { return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 84948); };
    // What the level says about it {.., +2 (byte) which kind of place, .., +5 (byte) the number of its channel}
    const auto Settings = [&](uint32_t teleporter) {
        const uint32_t data = Data(ctx, Load32(teleporter + kObject));
        return data + SignedShort(data + 340);
    };
    // An exit has the same channel, lets this kind of object through, and nothing stands in the way there
    const auto IsFreeExit = [&](uint32_t other) {
        const uint32_t settings = Settings(other), kind = Load8(settings + 2);
        return (kind == kBothWays || kind == kExitOnly) && Load8(settings + 5) == Load8(Settings(entrance) + 5)
            && True(Call(ctx, base, teleporter_lets_through, other, object))
                && !True(Call(ctx, base, teleporter_exit_is_blocked, entrance, other, object));
    };
    const uint32_t exits = frame.Address(4), teleporters = Teleporters();
    // Gather all exits that are possible
    uint32_t count = 0;
    for (uint32_t i = 0; i != Count(); ++i)
        if (const uint32_t other = teleporters + i * kTeleporterSize; other != entrance && IsFreeExit(other))
            Store32(exits + count++ * 4, other);
    // Take one of them by chance
    return count != 0 ? Load32(exits + NextRandomBelow(TlsSlot(ctx, kRandomSeed), int32_t(count)) * 4) : 0;
})

// Says whether something solid is in the way at a teleporter.
//   In:  r3 the teleporter
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8229D830, teleporter_area_has_something, {
    const uint32_t teleporter = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 50240);
    const double size = Real(teleporter + 76);
    const uint32_t object = Load32(teleporter + 96);
    const double half = Real(kHalf);
    const double height = Real(kThreeQuarters);
    // Where it stands
    const uint32_t x = Load32(teleporter + 64);
    Store32(frame.Address(8), x);
    const uint32_t y = Load32(teleporter + 68);
    Store32(frame.Address(12), y);
    Store32(frame.Address(16), Load32(teleporter + 72));
    // Look for things in a pillar as thick as the teleporter, and 0.75 high
    ctx.f1.f64 = Single(size * half);
    ctx.f2.f64 = height;
    ctx.f3.f64 = half;
    const uint32_t middle = teleporter + 64;
    const uint32_t isBlocked = Call(ctx, base, solid_things_collect, h3::native::Whole{uint64_t(512) << 32 | 7}, frame.Address(8), 0u, 0u, middle,
        object, kNone, frame.Address(32));
    // Something is there
    if (True(isBlocked))
        return 1;
    return 0;
})

// Gives the points of the best player, or of the best team.
//   In:  nothing
//   Out: r3 = the points; -32768 if nobody plays, 0 outside of a match
H3_REPLACE_INT(8229E7B0, match_get_best_points, {
    constexpr uint32_t kTeams = 8, kNumbersOfPlayer = 26, kNumbersOfTeam = 12;
    constexpr uint32_t kLowest = 0xFFFF8000;  // -32768: nobody has that few points
    GuestFrame frame(ctx, base, 64);
    // Is there a match? (The number of its kind, and the kind's functions)
    if (EngineOfMatch(ctx) == 0)
        return 0;
    // The points: 26 numbers of 2 bytes for each of the 16 players, and after them 12 for each team.
    // Number 0 counts, but number 7 if one point is enough to win: then the rounds that somebody has won
    const uint32_t points = TlsSlot(ctx, tls::kGameEngineGlobals) + 0xFEA8;
    const uint32_t which = Call(ctx, base, game_engine_get_points_to_win) == 1 ? 7 : 0;
    const auto Number = [&](uint32_t at) { return int32_t(SignedShort(points + at * 2)); };
    int32_t best = int32_t(kLowest);
    if (True(Call(ctx, base, engine_has_teams)))
    {
        for (uint32_t team = 0; team < kTeams; ++team)
            if (True(Call(ctx, base, team_is_active, team)))
                best = std::max(best, Number(16 * kNumbersOfPlayer + team * kNumbersOfTeam + which));
        return uint32_t(best);
    }
    // Go through all players {the player's data, the list, their number, ..}
    const uint32_t cursor = frame.Address(0);
    Store32(cursor + 4, TlsSlot(ctx, kPlayers));
    Store32(cursor + 8, kNone);
    Store32(cursor + 12, kNone);
    while (True(Call(ctx, base, players_iterator_next_active, cursor)))
        best = std::max(best, Number((Load32(cursor + 8) & 0xFFFF) * kNumbersOfPlayer + which));
    return uint32_t(best);
})

// Compares the order of the players (or teams) with the one before, and tells everybody when somebody has gained the lead, lost it, or shares it now.
//   In:  r3 the order before, r4 the order now: {+0 who the 16 players are, +64 the 8 teams, +96 the place of each player, +112 of each team,
//        +120 how many players, +122 how many teams}. A place is a byte: twice the place (0 = first), and 1 more if it is shared
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8229F300, match_tell_lead_changes, {
    // Where an order keeps who they are, their places, and how many there are
    struct Part { uint32_t who, places, count; };
    constexpr Part kPlayersInOrder = {0, 96, 120}, kTeamsInOrder = {64, 112, 122};
    constexpr int32_t kNotInOrder = -1, kSharedFirst = 1, kSecond = 2;
    // The events; for a team it is the number behind it
    constexpr uint32_t kGainedLead = match_news::any::kPlayerLeads, kLostLead = 28, kTiedForLead = 30;
    // Functions of a kind of match (Slayer, ..): does the lead count there? And is a tie told?
    constexpr uint32_t kLeadCounts = 292, kTieIsTold = 296;
    const uint32_t before = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    const bool hasTeams = True(Call(ctx, base, engine_has_teams));
    const Part part = hasTeams ? kTeamsInOrder : kPlayersInOrder;

    // On a client the notes come from the host
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t engine = EngineOfMatch(ctx);
    if (!True(CallMethod(ctx, base, engine, kLeadCounts, now)))
        return ctx.r3.u32;

    const auto WhoIsAt = [&](uint32_t order, int32_t i) { return Load32(order + part.who + uint32_t(i) * 4); };
    const auto PlaceAt = [&](uint32_t order, int32_t i) { return int32_t(int8_t(Load8(order + part.places + uint32_t(i)))); };
    const auto PlaceOf = [&](uint32_t order, uint32_t who) {
        const int32_t count = Short(order + part.count);
        for (int32_t i = 0; i < count; ++i)
            if (WhoIsAt(order, i) == who)
                return PlaceAt(order, i);
        return kNotInOrder;
    };
    // It is about a team or about a player, never about both
    const auto Tell = [&](uint32_t event, uint32_t number, uint32_t who) {
        match_news::Send(ctx, base, event, { .kind = match_news::kAnyGame, .which = number + (hasTeams ? 1 : 0),
                                               .player = hasTeams ? kNone : who, .team = hasTeams ? who : kNone });
    };

    // First: what has become of those who were in the lead before? (They come first in the order, so the first one who wasn't ends this)
    const int32_t countBefore = Short(before + part.count);
    for (int32_t i = 0; i < countBefore; ++i)
    {
        const int32_t placeBefore = PlaceAt(before, i);
        if (placeBefore >= kSecond)
            break;
        const uint32_t who = WhoIsAt(before, i);
        const int32_t placeNow = PlaceOf(now, who);
        if (placeNow == kNotInOrder)
            continue;
        if (placeNow >= kSecond)
            Tell(frame.Address(0), kLostLead, who);
        // Has shared the lead, and has it alone now
        else if ((placeBefore & 1) != 0 && placeNow != kSharedFirst)
            Tell(frame.Address(0), kGainedLead, who);
    }

    // Then: who is in the lead now, and was not before?
    const int32_t countNow = Short(now + part.count);
    for (int32_t i = 0; i < countNow; ++i)
    {
        const int32_t placeNow = PlaceAt(now, i);
        if (placeNow >= kSecond)
            break;
        const uint32_t who = WhoIsAt(now, i);
        if (PlaceOf(before, who) < kSecond)
            continue;  // was first already, or is new here
        if (placeNow != kSharedFirst)
        {
            Tell(frame.Address(48), kGainedLead, who);
            continue;
        }
        const uint32_t engineNow = Call(ctx, base, multiplayer_engine_get);
        if (True(CallMethod(ctx, base, engineNow, kTieIsTold)))
            Tell(frame.Address(48), kTiedForLead, who);
    }
    return ctx.r3.u32;
})

// Begins a round of a match: counts the round, shares the rules and the statistics with the other consoles, clears the teleporters, and
// lets the kind of match begin.
// (name unconfirmed)
H3_REPLACE_INT(8229F968, match_round_begin, {
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kRounds = 64, kMostTeamsAndPlayers = 16, kMostRoundsNoted = 31, kHasTeams = 8, kHasBegun = 4;
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    // Is something not shared with the other consoles yet? There is a number for each thing that is shared
    const auto IsNotShared = [&](uint32_t numberAt) { return EngineOfMatch(ctx) == 0 || Load32(Match() + numberAt) == kNone; };

    // Count the round: from 0 to 63, and then again
    Store32(Match() + 84964, h3::native::cseries::whole_numbers::Remainder(Load32(Match() + 84964) + 1, kRounds));
    // Share the rules, the statistics of each team and player, and those of the match
    if (IsNotShared(44))
        Call(ctx, base, game_engine_share_rules);
    for (uint32_t i = 0; i < kMostTeamsAndPlayers; ++i)
        if (IsNotShared(52 + i * 4))
            Call(ctx, base, game_player_state_share, i);
    if (IsNotShared(48))
        Call(ctx, base, game_statistics_share);
    // The points of the rounds before
    if (const uint32_t results = Match() + 0xFEA8; EngineOfMatch(ctx) != 0 && results != 0)
        Call(ctx, base, points_take_from_results, results);
    // Bring the teams in order
    if (EngineOfMatch(ctx) != 0 && (Load32(Match()) & kHasTeams) != 0)
    {
        Call(ctx, base, match_update_teams);
        Call(ctx, base, game_engine_note_teams);
        Call(ctx, base, engine_choose_teams);
    }
    // Has the match itself just begun? Then note how many rounds were completed (31 at most), and tell the kind of match
    if ((Load32(Match()) & kHasBegun) == 0)
    {
        if (Load8(TlsSlot(ctx, kGame) + 63528) == 0)
        {
            const uint32_t completed = Call(ctx, base, match_get_rounds_completed), before = SignedShort(Match() + 57610);
            const int32_t most = std::max(int32_t(completed), int32_t(before));
            Store16(Match() + 57610, uint32_t(std::min(most, int32_t(kMostRoundsNoted))));
            Call(ctx, base, engine_state_note_change, 16u);
        }
        CallMethod(ctx, base, EngineOfMatch(ctx), 244);
        Store32(Match(), Load32(Match()) | kHasBegun);
    }
    // Forget how the teleporters were used: 32 of them, 112 bytes each, and how many
    const uint32_t teleporters = Match() + 0x13DD4;
    Call(ctx, base, memory_fill, teleporters, 0u, 3600u);
    Call(ctx, base, teleporters_initialize, teleporters);
    // The kind of match begins its round
    CallMethod(ctx, base, EngineOfMatch(ctx), 240);

    // How much time is left (a client gets it from the host)
    const uint32_t seconds = SignedShort(Match() + 57608);
    if (seconds != 0 && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        Store32(Match() + 81212, seconds);
    if (True(Call(ctx, base, engine_round_counts)))
    {
        // Is the time of a round limited? The rules have the minutes at +261. Then note when the round has begun, reckoned back from the time
        // that is left
        const uint32_t rules = RulesOfMatch(ctx);
        if (const uint32_t wholeRound = uint32_t(Load8(rules + 261)) * 60; wholeRound != 0)
        {
            const uint32_t left = SignedShort(Match() + 63884), time = TlsSlot(ctx, kGameTime);
            const uint32_t secondsSince = uint32_t(std::max(int32_t(wholeRound - left), 1));
            Store32(Match() + 57612, Load32(time + 12) - SignedShort(time + 4) * secondsSince);
        }
    }
    const uint32_t roundCounts = Call(ctx, base, engine_round_counts);
    if (!True(roundCounts))
        return roundCounts;
    // Go through all players and set them back: {the player's data, +4 the table, +8 the player, +12 ..}
    const uint32_t search = frame.Address(0);
    Store32(search + 12, kNone);
    Store32(search + 8, kNone);
    Store32(search + 4, TlsSlot(ctx, kPlayers));
    uint32_t isFound = Call(ctx, base, players_iterator_next_active, search);
    for (; True(isFound); isFound = Call(ctx, base, players_iterator_next_active, search))
    {
        const uint32_t player = Load32(search + 8);
        Call(ctx, base, rules_player_set_state, player, 0u);
        // Without a body: they come into the level after so many seconds as they have at +644, one at least
        const uint32_t data = Load32(search);
        if (Load32(data + 40) == kNone)
        {
            const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4), ticks = Load32(data + 644) * ticksPerSecond;
            Store32(data + 632, uint32_t(std::max(int32_t(ticks), int32_t(ticksPerSecond))));
        }
        // (+710: how many lives they have. If it is below 0, take the number of the rules)
        if (True(Call(ctx, base, match_players_may_spawn_bits)) && Short(data + 710) < 0)
        {
            const uint32_t rules = Call(ctx, base, game_get_rules);
            Store16(data + 710, Load8(rules + 265));
            Call(ctx, base, player_rules_changed, Signed16(player), 512u);
        }
    }
    return isFound;
})

namespace
{
    // What is shown on the display of each user, and where the messages are in that
    constexpr uint32_t kChudUserSize = 0x2880, kChudMessages = 8112;

    // The language of the console. The first time it has to be asked
    uint32_t ConsoleLanguage(PPCContext& ctx, uint8_t* base)
    {
        if (const uint32_t language = Load32(kConsoleLanguage); language != kNone)
            return language;
        const uint32_t language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
        return language;
    }

    // With several players in front of one picture some notes are left out: those of the given kind (1: not heard, 3: not seen), and 4: neither
    bool IsLeftOut(PPCContext& ctx, uint8_t* base, uint32_t note, uint32_t kind)
    {
        if (int32_t(Call(ctx, base, output_user_count_clamped)) <= 1)
            return false;
        const uint32_t audience = SignedShort(note + 28);
        return audience == kind || audience == 4;
    }
}

// Shows a note of the match (such as "Double kill") to a user: the text, a mark, and a sound.
//   In:  r3 the user
//        r4 facts: who did it, to whom, and more
//        r5 note: what the tag says about this note {(2 bytes) 1: it isn't in the list of messages, .., +12 (2 bytes) the kind of message, +16
//          the text's name, +20 a mark on the display, .., +28 (2 bytes) for whom it is, +32 the name of a second text, +36 how many seconds
//          that stays}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822A0630, note_show_to_user, {
    constexpr uint32_t kIsNotListed = 1, kLetters = 256;
    constexpr uint32_t kCameras = 1412, kCameraSize = 12;  // for each controller, which kind of camera shows the picture
    const uint32_t user = ctx.r3.u32, facts = ctx.r4.u32, note = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 2192);
    // The texts for matches are in a tag of their own
    const uint32_t texts = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 16);
    const double half = Real(kHalf);
    const auto IsName = [](uint32_t name) { return name != kNone && name != 0; };
    // Gets a text in the language of the console, and fills in who, whom and how many
    const auto WriteText = [&](uint32_t name, uint32_t raw, uint32_t text) {
        Store16(raw, 0);
        const uint32_t list = Load32(texts + 108);
        Call(ctx, base, string_list_get_text, list, name, ConsoleLanguage(ctx, base), raw);
        Call(ctx, base, text_fill_in_parts, user, raw, facts, kLetters, text);
    };

    bool isHeard = false;
    uint32_t controller = kNone;
    while (true)
    {
        // The next controller of this user. (Usually there is only one)
        if (user != kNone)
            controller = Call(ctx, base, player_next_user_get, user, controller);
        if (controller == kNone)
            return ctx.r3.u32;
        const bool hasPicture = int32_t(controller) >= 0 && int32_t(controller) < 4;
        const auto Messages = [&] { return TlsSlot(ctx, tls::kChudUserData) + controller * kChudUserSize + kChudMessages; };
        if (!IsLeftOut(ctx, base, note, 3))
        {
            if (const uint32_t name = Load32(note + 16); IsName(name))
            {
                const uint32_t raw = frame.Address(32), text = frame.Address(1056);
                WriteText(name, raw, text);
                if ((Load16(note) & kIsNotListed) == 0 && hasPicture)
                    Call(ctx, base, ui_message_store, Messages(), text, SignedShort(note + 12));
            }
            if (const uint32_t mark = Load32(note + 20); IsName(mark) && hasPicture)
            {
                const uint32_t display = Call(ctx, base, output_user_find_state_entry, controller);
                Call(ctx, base, chud_note_medal, Messages(), display, mark);
            }
            // A second text, which stands in the middle of the picture for some seconds
            if (const uint32_t name = Load32(note + 32); IsName(name))
            {
                const uint32_t raw = frame.Address(544), text = frame.Address(1568), steps = frame.Address(0);
                WriteText(name, raw, text);
                if (hasPicture)
                {
                    const uint32_t seconds = Load32(note + 36), rate = SignedShort(TlsSlot(ctx, kGameTime) + 4);
                    Store64(frame.Address(8), uint64_t(int64_t(int32_t(seconds))));
                    Store64(frame.Address(16), uint64_t(int64_t(int32_t(rate))));
                    Store32(steps, ToWhole(Single(ToReal(rate) * ToReal(seconds) + half)));
                    Call(ctx, base, list_line_set_text, Messages(), text, Load32(steps), kNone, 3u);
                }
            }
        }
        // The sound only once, and only if one of the first two kinds of cameras shows the picture
        if (isHeard || (ShiftBit(Load32(TlsSlot(ctx, tls::kDirectors) + kCameras + controller * kCameraSize)) & 3) == 0)
            continue;
        Call(ctx, base, note_play_sound, user, facts, note);
        isHeard = true;
    }
})

// Plays the sound of a note of the match, for example the voice that says "Double kill". One of several is taken by chance.
//   In:  r4 facts: what has happened
//        r5 note: what the tag says about this note {.., +44 how many seconds to wait before, +48 (2 bytes) 1: it is spoken, so there is a sound
//          for each language, .., +64 the sounds, 16 bytes for each language, .., +248 how many others, +252 those: 200 bytes each {(2 bytes)
//          the same bit, .., +16 the sounds, .., +196 how likely it is}}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822A0928, note_play_sound, {
    constexpr uint32_t kIsSpoken = 1, kSoundSize = 16, kOtherSize = 200;
    const uint32_t facts = ctx.r4.u32, note = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t scratch = frame.Address(0);
    uint32_t isSpoken = Load16(note + 48) & kIsSpoken;
    const uint32_t language = isSpoken != 0 ? ConsoleLanguage(ctx, base) : 0;
    uint32_t sound = Load32(note + 64 + language * kSoundSize);

    // How long to wait before, in steps of the game
    const double seconds = Real(note + 44), zero = Real(kZero);
    uint32_t delay = 0;
    if (seconds != zero)
    {
        const uint32_t rate = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(scratch, uint64_t(int64_t(int32_t(rate))));
        Store32(scratch, ToWhole(Single(ToReal(rate) * seconds + Real(kHalf))));
        delay = Load32(scratch);
    }

    if (int32_t(Load32(note + 248)) > 0)
    {
        // The next random number between 0 and 1, from the row for things that need not be the same everywhere
        Store32(LocalRandomSeed(), Load32(LocalRandomSeed()) * 0x19660D + 0x3C6EF35F);
        const uint32_t random = Load16(LocalRandomSeed());
        const uint32_t count = Load32(note + 248);
        Store64(scratch, random);
        const double part = Single(double(random) * Real(kPerWholeWord));
        // Takes the first one up to which the chances add up to less than the random number. (Usually it is done the other way round. As the
        // sum only grows, the game can only ever find the first one here, or none)
        double sum = zero;
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            const uint32_t other = Load32(note + 252) + i * kOtherSize;
            sum = Single(Real(other + 196) + sum);
            if (!(sum < part))
                continue;
            isSpoken = Load16(other) & kIsSpoken;
            sound = Load32(other + 16 + language * kSoundSize);
            break;
        }
    }
    if (!IsLeftOut(ctx, base, note, 1) && sound != kNone)
        Call(ctx, base, loudspeaker_say, sound, delay, facts, isSpoken);
    return ctx.r3.u32;
})

// Does in Assault what is needed for one player's screen in each tick: a bar and a text show how far the player has armed or disarmed a bomb.
//   In:  r4 which: the player
//        r5 display: what is shown for that player {.., +214 (byte) the bar is shown, +216 which part of it, +220 its color, +224 the
//          text}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822A28E8, bomb_match_update_player, {
    // In the state of the match, for each of the 9 bombs: how many steps somebody has armed or disarmed it already, and (a byte) bits
    constexpr uint32_t kProgress = 63448, kBombBits = 63502, kBombs = 9, kBombOfAll = 8, kIsArmed = 4;
    // In the rules (2 bytes each): which kind of match (2: one bomb for all), and how many seconds it takes to arm and to disarm a bomb
    constexpr uint32_t kKind = 436, kArmingSeconds = 446, kDisarmingSeconds = 448, kOneBomb = 2;
    constexpr uint32_t kBarIsShown = 214, kBarPart = 216, kBarColor = 220, kText = 224, kLetters = 64;
    const uint32_t which = ctx.r4.u32, display = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 704);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const uint32_t text = frame.Address(64);
    const uint32_t player = TlsElement(ctx, kPlayers, which, 880), team = Load32(player + 312);
    Call(ctx, base, flag_show_sudden_death, which, display);

    // Is this player arming the bomb of their team? It isn't armed yet, somebody has begun, and they carry it
    const uint32_t rules = Load32(kBombRules);
    uint32_t bomb = Load16(rules + kKind) == kOneBomb ? kBombOfAll : team;
    const uint32_t record = Call(ctx, base, engine_record_find, Signed16(bomb));
    uint32_t seconds = SignedShort(rules + kArmingSeconds);
    bool isShown = record != 0 && int32_t(Load32(Match() + kProgress + bomb * 4)) > 0
        && (Load8(Match() + kBombBits + SignedShort(record + 4)) & kIsArmed) == 0
        && Call(ctx, base, player_find_weapon_of_type, which, 1u) != kNone;
    const uint32_t texts = Load32(TagData(Load32(Load32(kGameGlobalsTag) + 416)) + 4);
    Store16(text, 0);
    const uint32_t list = Load32(texts + 68);
    Call(ctx, base, string_list_get_text, list, matches::kArmingBomb, ConsoleLanguage(ctx, base), text);

    // Or do they disarm one of another team? That lies armed in the place of their own team, and they stand there, not in a vehicle
    const uint32_t ownPlace = Call(ctx, base, team_get_role, team);
    const auto IsDisarming = [&](uint32_t other) {
        const uint32_t otherRecord = Call(ctx, base, engine_record_find, Signed16(other));
        if (otherRecord == 0)
            return false;
        const uint32_t object = Load32(otherRecord), area = frame.Address(32);
        Store32(area, 0);
        if (Call(ctx, base, bomb_match_find_goal, object, area) != ownPlace || !True(Call(ctx, base, player_is_in_area, which, Load32(area))))
            return false;
        const uint32_t unit = Load32(player + 40);
        return unit == kNone || Load32(Data(ctx, unit) + 16) == kNone;
    };
    // The armed bombs of all other teams: the last one that they disarm is shown
    for (uint32_t other = 0; other < kBombs; ++other)
    {
        if (other == team || (Load8(Match() + other + kBombBits) & kIsArmed) == 0 || !IsDisarming(other))
            continue;
        seconds = SignedShort(Load32(kBombRules) + kDisarmingSeconds);
        Call(ctx, base, text_list_find, Load32(texts + 68), matches::kDisarmingBomb, text);
        bomb = other;
        isShown = true;
    }
    if (!isShown || int32_t(Load32(Match() + kProgress + bomb * 4)) <= 0)
        return ctx.r3.u32;

    Call(ctx, base, wide_text_print, display + kText, kLetters, text);
    Store8(display + kBarIsShown, 1);
    // Which part of the time is over?
    const uint32_t color = frame.Address(32), colorCopy = frame.Address(48);
    const uint32_t progress = Load32(Match() + kProgress + bomb * 4), steps = SignedShort(TlsSlot(ctx, kGameTime) + 4) * seconds;
    Store64(color, uint64_t(int64_t(int32_t(progress))));
    Store64(colorCopy, uint64_t(int64_t(int32_t(steps))));
    StoreFloat(display + kBarPart, Single(ToReal(progress) / ToReal(steps)));
    // The bar has the color of the player's team: three fractions, which become 255, red, green and blue, a byte each
    Call(ctx, base, multiplayer_color_get, color, team);
    Copy(colorCopy, color, 12);
    uint32_t bytes = 0xFF;
    for (uint32_t i = 0; i < 3; ++i)
    {
        Store32(color, ToWhole(Single(Real(colorCopy + i * 4) * Real(kMostInByte))));
        bytes = bytes << 8 | Load32(color);
    }
    Store32(display + kBarColor, bytes);
    return ctx.r3.u32;
})

// Works out how big the picture is and in how many parts it is drawn. If the small pictures for many effects wouldn't fit, half the size
// is taken.
//   In:  r3 frame2: what is known about the picture: +68 the width, +72 the height, +76 and +80 the size of a part, +84 and +88 how many
//          parts
// (name unconfirmed)
H3_REPLACE_INT(822A3928, frame_get_picture_parts, {
    // What is known about the picture: its size, the size of a part, how many parts across and down, and 1 if it is a small one
    constexpr uint32_t kWidth = 68, kHeight = 72, kPartWidth = 76, kPartHeight = 80, kAcross = 84, kDown = 88, kIsSmall = 92;
    constexpr uint32_t kGrid = 16;  // the graphics chip needs parts whose size can be divided by this
    const uint32_t picture = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const auto Whole = [](uint32_t number) { return ToReal(number); };
    const auto RoundUp = [&](double number) {
        ctx.f1.f64 = number;
        Call(ctx, base, game_ceil);
        return ToWhole(Single(ctx.f1.f64));
    };
    // (A big picture is drawn in parts, one after the other, and put together)
    const uint32_t width = Load32(kScreenshotWidth), height = Load32(kScreenshotHeight), isSmall = Load8(TlsSlot(ctx, tls::kDepthOfField));
    Store32(picture + kWidth, width);
    Store32(picture + kHeight, height);
    Store8(picture + kIsSmall, isSmall);
    if (isSmall == 0 && Load8(kIsWholeSize) == 0 && Load8(kScreenshotIsWhole) == 0)
    {
        // The usual size: as much as can be drawn at once (a tile)
        Store32(picture + kPartWidth, Load32(vars::kScreenWidth));
        Store32(picture + kPartHeight, Load32(vars::kScreenHeight));
    }
    else
    {
        // The borders of the parts, 20 points for each tile, must not take more than a quarter
        const double border = Real(kTwenty), half = Real(kHalf);
        const uint32_t borderX = RoundUp(Single(Single(Whole(width) / Whole(Load32(vars::kScreenWidth))) * border));
        const uint32_t borderY = RoundUp(Single(Single(Whole(height) / Whole(Load32(vars::kScreenHeight))) * border));
        if (int32_t(borderX * 4) > int32_t(Load32(vars::kScreenWidth)) || int32_t(borderY * 4) > int32_t(Load32(vars::kScreenHeight)))
            return 0;
        // Only the middle of a tile is used
        Store32(picture + kPartWidth, RoundUp(Single(Whole(Load32(vars::kScreenWidth)) * half)));
        Store32(picture + kPartHeight, RoundUp(Single(Whole(Load32(vars::kScreenHeight)) * half)));
    }

    // How many parts are needed; and then make them as small as possible with this number
    // (~15 takes away the last 4 bits, so that 16 divides it)
    const auto Divide = [&](uint32_t size, uint32_t partSize, uint32_t count) {
        Store32(picture + partSize, Load32(picture + partSize) & ~(kGrid - 1));
        Store32(picture + count, RoundUp(Single(Whole(Load32(picture + size)) / Whole(Load32(picture + partSize)))));
    };
    const auto Shrink = [&](uint32_t size, uint32_t partSize, uint32_t count) {
        while (int32_t((Load32(picture + partSize) - kGrid) * Load32(picture + count)) >= int32_t(Load32(picture + size)))
            Store32(picture + partSize, Load32(picture + partSize) - kGrid);
    };
    Divide(kWidth, kPartWidth, kAcross);
    Divide(kHeight, kPartHeight, kDown);
    Shrink(kWidth, kPartWidth, kAcross);
    Shrink(kHeight, kPartHeight, kDown);
    // A setting: the picture is as large as all parts together
    if (Load8(kScreenshotToMemory) != 0)
    {
        Store32(picture + kWidth, Load32(picture + kPartWidth) * Load32(picture + kAcross));
        Store32(picture + kHeight, Load32(picture + kPartHeight) * Load32(picture + kDown));
    }
    return 1;
})

// Fills the table of all ways that a sound can go: for each kind of sound (1, 2, 4 or 6 channels, or none) and each place where it can be
// sent (the whole mix, the echoes, the filter ..) the voice behind it, and how its channels are spread over that voice's channels.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82288870, sound_ways_make, {
    constexpr uint32_t kKinds = 5, kWaySize = 8;
    // How the channels are spread, for each kind of sound: {(byte) how many entries, .., +4 the entries}
    constexpr uint32_t kToSix = 0x82744BA0, kToOne = 0x82744BC8, kToFour = 0x82744BF0, kToRadio = 0x82744C18;
    struct Way
    {
        uint32_t voice;     // where the address of the voice is
        uint32_t channels;  // which spreading
    };
    constexpr Way kPlaces[] = {
        { kSoundMainVoice, kToSix },     // everything
        { kSoundEffectVoices, kToOne },  // the echo around the first player
        { kSoundEffectE3774, kToOne },   // .. and around the second one
        { kFilteredMix, kToFour },       // muffled
        { kSoundE4BA4, kToSix },
        { kSoundE4BA0, kToOne },
        { kRadioVoiceMix, kToRadio },   // a voice from the radio
    };
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t way = kSoundWays;
    for (uint32_t kind = 0; kind < kKinds; ++kind)
        for (const Way& place : kPlaces)
        {
            // Both in one go, as the original does
            Store64(way, uint64_t(Load32(place.voice)) << 32 | (place.channels + kind * kWaySize));
            way += kWaySize;
        }
    return ctx.r3.u32;
})
