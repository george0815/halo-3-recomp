// Functions for Forge (moving objects while a level is changed), for what happens when a player dies, for the choice of the place where
// a player comes back, and for the files of saved films.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/forge.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "game/match_news.h"
#include "game/match_statistics_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82089438, latched_value_get_byte);
H3_GAME_FUNCTION(8208A2C8, controller_get_account_number);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D338, value_fade_with_two_distances);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209F098, ray_intersects_sphere);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A0198, menus_use_controller);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A6508, film_write);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820ADF48, object_get_aim_target_position);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F6048, game_engine_get_state);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(8219BB40, delayed_work_run_all);
H3_GAME_FUNCTION(8219BE58, saved_game_prepare);
H3_GAME_FUNCTION(8219C018, saved_game_matches);
H3_GAME_FUNCTION(8219C0D0, saved_game_check_code);
H3_GAME_FUNCTION(821A18D0, kept_memory_get_level_checksum);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821AEC40, file_reference_make);
H3_GAME_FUNCTION(821B7828, game_options_make_map_valid);
H3_GAME_FUNCTION(821B7880, game_options_are_valid);
H3_GAME_FUNCTION(821B8C30, game_is_playback_not_3);
H3_GAME_FUNCTION(821C21D0, data_get_hash);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE960, map_variant_begin);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2758, map_variant_set_entry);
H3_GAME_FUNCTION(821D4930, map_variant_show_markers);
H3_GAME_FUNCTION(821D6948, game_memory_before_loading);
H3_GAME_FUNCTION(821D6A58, game_state_loaded_tell_all);
H3_GAME_FUNCTION(821D7FD8, player_set_look);
H3_GAME_FUNCTION(821D9B70, player_from_index);
H3_GAME_FUNCTION(821D9BD8, player_get_model_tags);
H3_GAME_FUNCTION(821DAD90, iterator_next_skipping_unowned);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821E1C98, film_jump_has_ended);
H3_GAME_FUNCTION(821E5B00, levels_get_name_of_running);
H3_GAME_FUNCTION(821E88A8, film_make_default_name);
H3_GAME_FUNCTION(821E8980, film_make_default_description);
H3_GAME_FUNCTION(821E8CE0, stored_file_head_make_for_game);
H3_GAME_FUNCTION(821E94A8, stored_head_get_game_group);
H3_GAME_FUNCTION(821EE078, stream_open);
H3_GAME_FUNCTION(821EE360, stream_read);
H3_GAME_FUNCTION(821EE518, stream_finish_pieces);
H3_GAME_FUNCTION(821EE750, stream_seek);
H3_GAME_FUNCTION(821EE928, stream_get_place);
H3_GAME_FUNCTION(821EE9B0, stream_can_be_read);
H3_GAME_FUNCTION(82207248, player_set_wait);
H3_GAME_FUNCTION(82207890, player_get_place);
H3_GAME_FUNCTION(82207A78, players_are_all_first);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(82226918, point_push_out_of_camera_walls);
H3_GAME_FUNCTION(82233D30, effect_start_at_hit);
H3_GAME_FUNCTION(82243980, rules_make_valid);
H3_GAME_FUNCTION(82244B10, match_statistics_note_teams);
H3_GAME_FUNCTION(82244D00, statistics_set_number);
H3_GAME_FUNCTION(82264D40, game_settings_set_usual);
H3_GAME_FUNCTION(8226D048, forge_get_offset_to_center);
H3_GAME_FUNCTION(8226D0D8, forge_send_let_go);
H3_GAME_FUNCTION(8226D188, player_has_starting_character);
H3_GAME_FUNCTION(8226D250, object_get_rules_player);
H3_GAME_FUNCTION(8226D3F8, forge_player_take_hold);
H3_GAME_FUNCTION(8226D880, forge_set_quota);
H3_GAME_FUNCTION(8226DA98, forge_send_object_settings);
H3_GAME_FUNCTION(8226DBA8, forge_set_map_setting);
H3_GAME_FUNCTION(8226DE88, forge_place_object);
H3_GAME_FUNCTION(8226E160, forge_object_is_fixed);
H3_GAME_FUNCTION(8226E350, forge_move_held_object);
H3_GAME_FUNCTION(8226E638, forge_push_held_object);
H3_GAME_FUNCTION(8226E9E0, forge_let_go);
H3_GAME_FUNCTION(8226EEB8, forge_delete_object);
H3_GAME_FUNCTION(8226F308, forge_set_mode);
H3_GAME_FUNCTION(8226FE50, forge_find_what_is_looked_at);
H3_GAME_FUNCTION(822721B8, object_definition_get_bounding_radius);
H3_GAME_FUNCTION(82272230, object_is_goal_kind);
H3_GAME_FUNCTION(822722B0, forge_find_room_for_object);
H3_GAME_FUNCTION(822723A0, forge_set_object_place);
H3_GAME_FUNCTION(82272528, forge_add_loose_object);
H3_GAME_FUNCTION(82272608, forge_update_loose_objects);
H3_GAME_FUNCTION(82272C50, forge_note_object_place);
H3_GAME_FUNCTION(822768D0, player_work_out_wait);
H3_GAME_FUNCTION(82277C80, give_medal);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(82278790, team_count_living);
H3_GAME_FUNCTION(8227AEA0, spawn_place_has_room);
H3_GAME_FUNCTION(8227B7C8, player_list_spawn_points);
H3_GAME_FUNCTION(8227B970, spawn_point_get_place);
H3_GAME_FUNCTION(8227BB78, spawn_influences_collect);
H3_GAME_FUNCTION(8227BFA8, spawn_place_get_weight);
H3_GAME_FUNCTION(8227C5C8, spawn_influence_from_area);
H3_GAME_FUNCTION(8227C840, spawn_influence_from_settings);
H3_GAME_FUNCTION(8227C958, spawn_influence_from_weapon);
H3_GAME_FUNCTION(8227CAF8, spawn_influence_from_vehicle);
H3_GAME_FUNCTION(8227CC68, spawn_influence_from_projectile);
H3_GAME_FUNCTION(8227CD78, spawn_influence_from_equipment);
H3_GAME_FUNCTION(8227DD60, multiplayer_globals_get_constants);
H3_GAME_FUNCTION(8227E3B0, film_header_construct);
H3_GAME_FUNCTION(8227ED00, film_file_finish);
H3_GAME_FUNCTION(8227F178, film_head_is_valid);
H3_GAME_FUNCTION(8227F8C0, downloaded_file_get);
H3_GAME_FUNCTION(82281890, film_clip_end_task);
H3_GAME_FUNCTION(82281A78, film_clip_close_page);
H3_GAME_FUNCTION(82282418, player_is_on_this_console);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232A180, unit_drop_carried_weapon);
H3_GAME_FUNCTION(8232F3C0, object_is_early_mover);
H3_GAME_FUNCTION(82345970, object_place_near);
H3_GAME_FUNCTION(823A0128, saved_film_read_ticks);
H3_GAME_FUNCTION(823A2748, network_session_is_host);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(823AC700, player_ask_host_for_change);
H3_GAME_FUNCTION(823AD410, file_write_content_block);
H3_GAME_FUNCTION(823AD490, file_read_header_block);
H3_GAME_FUNCTION(823AD5A0, file_read_block);
H3_GAME_FUNCTION(823AFE30, simulation_queue_add_forge_change);
H3_GAME_FUNCTION(823BD2C8, simulation_set_next_step);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace match_news = h3::native::game::match_news;
    using h3::native::game::EngineOfMatch;
    using h3::native::game::RulesOfMatch;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace statistics = h3::native::game::statistics;  // the numbers that are kept of a match
    namespace objects = h3::native::objects;
    namespace forge = h3::native::game::forge;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kEmptyText = 0x820009C0;  // a text without letters
    constexpr uint32_t kData00A74 = 0x82000A74;  // numbers at a fixed place
    constexpr uint32_t kNineteenTwentieths = 0x8202215C;  // 0.95
    constexpr uint32_t kThreeFifths = 0x82022514;  // 0.6
    constexpr uint32_t kThreeTenths = 0x82022518;  // 0.3
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15
    constexpr uint32_t kTwoFifths = 0x82022DB8;  // 0.4
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kNine = 0x82024440;  // 9
    constexpr uint32_t kTenThousandth = 0x8202490C;  // 0.0001
    constexpr uint32_t kThirtieth = 0x8202AED4;  // 0.0333333
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kNowhere = 0x8203356C;  // the place 0 0 500: far above, for "no place"
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2
    constexpr uint32_t kGroupsOfDamage = 0x82033FB0;  // for each kind of damage its group: 2 guns, 3 melee, 4 grenades, 5 vehicles
    constexpr uint32_t kSeven = 0x820397E8;  // 7
    constexpr uint32_t kNumber1_2 = 0x8203AAC8;  // 1
    constexpr uint32_t kUpwards = 0x8203AAE4;  // the direction up: 0, 0, 1
    constexpr uint32_t kProgramVersion = 0x8203ADC8;  // the text "11855.07.08.20.2317.halo3_ship"
    constexpr uint32_t kTextHalo3SavedFilm = 0x82040940;  // the text "halo 3 saved film"
    constexpr uint32_t kTextUNINITSESSIONID = 0x820446D4;  // the text "UNINIT_SESSIONID"
    constexpr uint32_t kUsualDistance = 0x82744F7C;  // Forge: how far away a thing is held
    constexpr uint32_t kClipUnknown = 0x82793940;  // four more numbers about the clip that is cut out of a film; what they mean isn't known
    constexpr uint32_t kProgramNumber = 0x8279E200;  // the number of this version of the program

    // How many steps of the game a number of seconds is
    uint32_t StepsFromSeconds(PPCContext& ctx, uint32_t seconds)
    {
        const double perSecond = Single(double(int32_t(SignedShort(TlsSlot(ctx, kGameTime) + 4))));
        return uint32_t(ppc::Fctiwz(Single(Single(double(seconds)) * perSecond + Real(kHalf))));
    }
}

// Sets the usual rules of Forge.
//   In:  r3 rules: gets the rules
//   Out: r3 = a leftover
H3_REPLACE_INT(8226CD68, forge_rules_set_usual, {
    const uint32_t rules = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    constexpr uint32_t kBuilders = 436, kTraitsBytes = 28;  // what those who build can do
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, rules);
    // First what all kinds of matches have, then what only this one has
    const uint32_t result = Call(ctx, base, game_settings_set_usual, rules);
    Store32(frame.Address(4), rules + kBuilders);
    Store8(frame.Address(0), 0);
    Store8(frame.Address(1), 0);
    Store8(rules + 432, 1);  // all can always hear each other
    Store8(rules + 433, 0);  // everybody may change the map
    Store16(rules + 434, 5);  // seconds until a player comes back
    // Nothing is changed about them: everything is 0, only the two weapons are -2, "as they are"
    for (uint32_t i = 0; i < kTraitsBytes; ++i)
        Store8(rules + kBuilders + i, i == 10 || i == 11 ? uint32_t(-2) : 0u);
    // One round, and it has no end
    const uint32_t rulesNow = Load32(home + 20);
    Store8(rulesNow + 258, 1);
    Store8(rulesNow + 257, 0);
    return result;
})

// In Forge: how far the middle of an object is from its origin.
//   In:  r3 the object
//        r4 offset: gets the three numbers
//   Out: r3 = a leftover
H3_REPLACE_INT(8226D048, forge_get_offset_to_center, {
    const uint32_t object = ctx.r3.u32, offset = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t middle = frame.Address(0), origin = frame.Address(16);
    Copy(middle, Data(ctx, object) + 32, 12);
    const uint32_t result = Call(ctx, base, object_get_origin, object, origin);
    // The way from the origin to the middle
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(offset + i, Single(Real(middle + i) - Real(origin + i)));
    return result;
})

// In Forge: moves the thing that a player holds a little nearer to the place in front of them, and turns it slowly to the direction that
// is noted in the map. Called in each tick as long as they hold it.
//   In:  r3 which: the player
//        r4 object: the thing
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8226E638, forge_push_held_object, {
    struct Vector { double x, y, z; };
    const auto Read = [&](uint32_t from) { return Vector{Real(from), Real(from + 4), Real(from + 8)}; };
    const auto Write = [&](uint32_t to, double x, double y, double z) {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
    };
    // The sums in this order, as the last digit depends on it
    const auto Dot = [](const Vector& a, const Vector& b) { return Single(a.x * b.x + Single(a.z * b.z + Single(a.y * b.y))); };
    const uint32_t which = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t push = frame.Address(0), goalAt = frame.Address(16), turning = frame.Address(32), at = frame.Address(48);
    const uint32_t upAt = frame.Address(64), forwardAt = frame.Address(80), entry = frame.Address(96);
    const double zero = Real(kZero), one = Real(kOne);
    Write(turning, zero, zero, zero);
    Call(ctx, base, object_get_origin, object, at);
    Call(ctx, base, object_get_orientation, object, forwardAt, upAt);

    // The place in front of the player is for the middle of the thing, but what is moved is its origin
    // In the data of the match, for each player: {+57816 how far away they hold it}, {+57880 the place in front of them, 12 bytes}
    Call(ctx, base, forge_get_offset_to_center, object, push);
    const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), player = uint32_t(uint16_t(which));
    const Vector toMiddle = Read(push), front = Read(match + 57880 + player * 12);
    Write(goalAt, Single(front.x - toMiddle.x), Single(front.y - toMiddle.y), Single(front.z - toMiddle.z));
    // Things with a job in the match stay on this side of the level's invisible walls
    if (True(Call(ctx, base, object_is_goal_kind, object)))
    {
        const double distance = Real(match + 57816 + player * 4);
        Call(ctx, base, object_definition_get_bounding_radius, Load32(data));  // how large it is
        ctx.f2.f64 = distance;
        Call(ctx, base, point_push_out_of_camera_walls, goalAt);
    }
    const Vector now = Read(at), goal = Read(goalAt);
    const Vector way = {Single(goal.x - now.x), Single(goal.y - now.y), Single(goal.z - now.z)};
    Write(push, way.x, way.y, way.z);

    if (True(Call(ctx, base, forge_object_is_fixed, object)))
    {
        // A fixed thing: put it a third of the way nearer
        const double part = Real(kThreeTenths);
        Write(at, Single(way.x * part + now.x), Single(way.y * part + now.y), Single(way.z * part + now.z));
        return Call(ctx, base, forge_set_object_place, 0u, object, at, 0u, 0u);
    }

    // A loose thing gets a speed, and the physics moves it. First how fast it turns: how should it stand?
    // The map's entry: {.., +28 its front, +40 its upper side, ..}
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(data + 24), entry);
    const Vector forward = Read(forwardAt), up = Read(upAt), wantedForward = Read(entry + 28), wantedUp = Read(entry + 40);
    // The axis is at right angles to the direction now and the wanted one. Both directions, front and upper side, have a say
    const auto AxisPart = [&](double Vector::*a, double Vector::*b) {
        const double byForward = Single(forward.*a * wantedForward.*b - Single(forward.*b * wantedForward.*a));
        const double againstUp = Single(wantedUp.*a * up.*b - Single(wantedUp.*b * up.*a));
        return Single(byForward + -againstUp);
    };
    const Vector axis = {AxisPart(&Vector::y, &Vector::z), AxisPart(&Vector::z, &Vector::x), AxisPart(&Vector::x, &Vector::y)};
    Write(turning, axis.x, axis.y, axis.z);
    Call(ctx, base, vector3d_normalize, turning);
    // The farther away from the wanted direction, the faster; not at all if there is no axis
    const double length = Single(std::sqrt(Dot(axis, axis)));
    const double turns = length == zero ? 0.0 : length < zero ? -1.0 : 1.0;
    const double sameUp = std::fabs(Dot(wantedUp, up)), sameForward = std::fabs(Dot(wantedForward, forward));
    const double same = sameUp > sameForward ? sameForward : sameUp;
    const double turningSpeed = Single(Single(Single(one - same) * turns) * Real(kTen));
    const Vector turnAxis = Read(turning);
    Write(turning, Single(turningSpeed * turnAxis.x), Single(turningSpeed * turnAxis.y), Single(turnAxis.z * turningSpeed));

    // Then how fast it flies: the farther, the faster, but it gains only a fifth of the difference in a tick, and never flies faster
    // than 7. Its speed now also comes with the speed of turning, which isn't needed here
    const uint32_t speedAt = upAt, turningNow = forwardAt;
    Call(ctx, base, object_get_velocities, object, speedAt, turningNow);
    const Vector speed = Read(speedAt);
    const double flies = Single(std::sqrt(Single(speed.x * speed.x + Single(speed.y * speed.y + Single(speed.z * speed.z)))));
    const double distance = Single(std::sqrt(Dot(way, way))), wanted = Single(Single(distance + one) * distance);
    double next = Single(Single(wanted - flies) * Real(kFifth) + flies);
    if (next > Real(kSeven))
        next = Real(kSeven);
    Call(ctx, base, vector3d_normalize, push);
    const Vector direction = Read(push);
    Write(push, Single(direction.x * next), Single(direction.y * next), Single(direction.z * next));
    Call(ctx, base, object_set_velocities_and_wake, object, push, turning);
    // Note in the map where it is now
    return Call(ctx, base, forge_set_object_place, 0u, object, at, 0u, 0u);
})

// In Forge: a player lets go of the object that is held. It flies away if it was moving fast. A console that isn't the host asks the
// host to do it.
//   In:  r3 which: the player
//        r5 staysInPlace: 1: the object doesn't fall
//        f1 speed: how fast it was moved
//   Out: r3 = a leftover
H3_REPLACE_INT(8226E9E0, forge_let_go, {
    using namespace forge;
    const uint32_t which = ctx.r3.u32;
    const bool staysInPlace = True(ctx.r5.u32);
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    // Nobody
    if (which == kNone)
        return which;
    const bool isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;
    const uint32_t entry = Load32(HeldAt(ctx, which)), object = entry != kNone ? ObjectOf(ctx, entry) : kNone;
    if (isClient)
    {
        // Ask the host; where the object is now goes along
        if (object == kNone)
            return which;
        const uint32_t request = frame.Address(64);
        request::Begin(request, request::kLetGo, which);
        StoreFloat(request + request::kSpeed, speed);
        Call(ctx, base, object_get_origin, object, request + request::kObjectPlace);
        Call(ctx, base, object_get_orientation, object, request + request::kObjectForward, request + request::kObjectUp);
        return Call(ctx, base, player_ask_host_for_change, request);
    }

    // Throws it away from the player's eyes. Only its speed changes, not how it turns
    const auto Throw = [&] {
        const uint32_t push = frame.Address(0), place = frame.Address(16), eyes = frame.Address(32), turning = frame.Address(48);
        Call(ctx, base, object_get_origin, object, place);
        const uint32_t unit = Load32(TlsElement(ctx, kPlayers, which, 880) + 40);
        if (unit == 0)
            return;
        Call(ctx, base, unit_get_eye_place, unit, eyes);
        // From the eyes to the object: that is the direction. Then as fast as it was moved, times 15
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(push + axis, Single(Real(place + axis) - Real(eyes + axis)));
        Call(ctx, base, vector3d_normalize, push);
        const double strength = Single(speed * Real(kFifteen));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(push + axis, Single(Real(push + axis) * strength));
        const uint32_t velocity = place;
        Call(ctx, base, object_get_velocities, object, velocity, turning);
        Copy(velocity, push, 12);
        Call(ctx, base, object_set_velocities_and_wake, object, velocity, turning);
        Call(ctx, base, object_changed, object, 16u);
    };
    // One that hangs on another thing stays there, too
    if (object != kNone && !staysInPlace && Load32(Data(ctx, object) + 16) == kNone)
    {
        Call(ctx, base, forge_note_object_place, 0u, object);
        Call(ctx, base, object_set_fixed_in_physics, object, 0u);
        if (speed > Real(kTenThousandth))
            Throw();
        Call(ctx, base, forge_add_loose_object, object);
    }
    // The hands are empty now, and the other consoles must hear of it
    Store32(HeldAt(ctx, which), kNone);
    return Call(ctx, base, engine_state_note_change, kHeldHasChanged);
})

// In Forge: the host does what a player on another console wants.
//   In:  r3 engine: the kind of match
//        r4 kind: the kind of the event; 33 is for Forge
//        r5 event: what is wanted: +0 what to do, +4 the player, +8 an object, +12 .. the places
//   Out: r3 = 1 if it was done, else 0
// (name unconfirmed)
H3_REPLACE_INT(8226F530, forge_handle_event, {
    constexpr uint32_t kForge = 33;
    // What a player can want (+0 of the event)
    enum : uint32_t { kSwitch, kTakeHold, kLetGo, kDelete, kMapSetting, kPlaceNew, kThingSettings, kQuota };
    const uint32_t engine = ctx.r3.u32, kind = ctx.r4.u32, event = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (kind != kForge)
        return 0;
    const uint32_t player = Call(ctx, base, player_from_index, SignedShort(event + 4));
    if (player == kNone)
        return 0;
    const uint32_t wish = Load32(event), thing = event + 8;  // the number of a thing on the map, or a kind of thing
    if (wish > kQuota)
        return 1;
    // Everything but a setting of the map is only for those who build
    const uint32_t isBuilding = wish != kMapSetting ? Call(ctx, base, player_has_starting_character, player) : 1;
    if (wish != kSwitch && !True(isBuilding))
        return 1;

    // The thing that they hold
    const auto HeldThing = [&] {
        const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals), entry = Load32(match + ((player & 0xFFFF) + 14438) * 4);
        return entry != kNone ? Load32(match + 428 + entry * 84) : kNone;
    };
    // Puts it where the event says {+48 place, +60 front, +72 upper side}, if there is a useful direction
    const auto PutThing = [&] {
        const uint32_t held = HeldThing(), front = event + 60;
        const double x = Real(front), y = Real(front + 4), z = Real(front + 8);
        if (held == kNone || !(Single(z * z + Single(x * x + Single(y * y))) > Real(kTenThousandth)))
            return false;
        Call(ctx, base, forge_set_object_place, 0u, held, event + 48, front, event + 72);
        return true;
    };
    switch (wish)
    {
    case kSwitch:
    {
        const bool shallBuild = Load8(event + 94) != 0;
        if ((isBuilding & 0xFF) == Load8(event + 94))
            break;
        if (True(isBuilding))
            PutThing();
        // Who stops building is a character again. The place in the event is the one of the eyes; the character's middle is lower
        const uint32_t itsPlayer = TlsElement(ctx, kPlayers, player, 880), unit = Load32(itsPlayer + 40);
        if (unit != kNone && !shallBuild)
        {
            const uint32_t place = frame.Address(16), eyes = frame.Address(32), feet = frame.Address(48), up = frame.Address(64),
                front = frame.Address(80);
            Copy(place, event + 12, 12);
            Copy(front, event + 24, 12);
            Copy(up, event + 36, 12);
            Call(ctx, base, unit_get_eye_place, unit, eyes);
            const uint32_t unitNow = Load32(itsPlayer + 40);
            Call(ctx, base, object_get_origin, unitNow, feet);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(place + i, Single(Single(Real(feet + i) - Real(eyes + i)) * Real(kHalf) + Real(place + i)));
            Call(ctx, base, object_move_and_tell, unitNow, place, front, up, 0u, 0u);
            // Not inside of a wall
            Store8(frame.Address(7), 0);
            ctx.f2.f64 = Real(kOne);
            Call(ctx, base, object_place_near, Load32(itsPlayer + 40), kNone, place, place, 0u, 0u, 0u, 1u);
        }
        Call(ctx, base, forge_set_mode, engine, player, shallBuild ? 0u : 1u);
        break;
    }
    case kTakeHold:
        Call(ctx, base, forge_player_take_hold, player, Load32(thing));
        break;
    case kLetGo:
        if (PutThing())
        {
            ctx.f1.f64 = Real(event + 84);  // how fast it was moved
            Call(ctx, base, forge_let_go, player, 0u, 0u);
        }
        break;
    case kDelete:
        Call(ctx, base, forge_delete_object, player, Load32(thing));
        break;
    case kMapSetting:
        Call(ctx, base, forge_set_map_setting, player, Load32(event + 88));
        break;
    case kPlaceNew:
        Call(ctx, base, forge_place_object, Load32(thing), player, event + 48);
        break;
    case kThingSettings:
        Call(ctx, base, forge_send_object_settings, player, Load32(thing), event + 96);
        break;
    case kQuota:
        Call(ctx, base, forge_set_quota, player, Load32(thing), uint32_t(Load8(event + 93)), uint32_t(Load8(event + 92)));
        break;
    }
    return 1;
})

// In Forge: looks along a player's view for the first thing there. Notes the place, and the direction of the surface.
//   In:  r3 which: the player
//        r4 object: gets the object, if this isn't 0
//   Out: r3 = 1 if something was found, else 0
// (name unconfirmed)
H3_REPLACE_INT(8226FE50, forge_find_what_is_looked_at, {
    // In the state of the match, for each of the 16 players: which object they hold (4 bytes), how far they can reach (4 bytes), and three
    // vectors (12 bytes each): the place they look at, the direction of the surface there, and that in which they look
    constexpr uint32_t kHeld = 57752, kReach = 57816, kPlace = 57880, kSurface = 58072, kLooks = 58264;
    constexpr uint32_t kObjects = 428, kObjectSize = 84;  // the objects that Forge has placed
    constexpr uint32_t kWhatCounts = 0x100009, kWhatCountsToo = 2461;  // bits: the level, and which kinds of objects
    const uint32_t which = ctx.r3.u32, object = ctx.r4.u32, index = which & 0xFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t way = frame.Address(0), aim = frame.Address(16), eyes = frame.Address(32), flags = frame.Address(48);
    // What is found: {.., +8 the place, .., +32 (2 bytes) the material, +36 the direction of the surface, .., +60 the object}
    const uint32_t found = frame.Address(64), placement = frame.Address(160);
    const auto Match = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    Store32(flags, kWhatCounts);
    Store32(flags + 4, kWhatCountsToo);
    Store16(found + 32, kNone);

    // From the eyes along the view, as far as they can reach
    const uint32_t player = TlsElement(ctx, kPlayers, which, 880);
    Call(ctx, base, unit_get_eye_place, Load32(player + 40), eyes);
    const double reach = Real(Match() + kReach + index * 4);
    Copy(aim, Data(ctx, Load32(player + 40)) + 424, 12);
    for (uint32_t axis = 0; axis < 3; ++axis)
        StoreFloat(way + axis * 4, Single(Real(aim + axis * 4) * reach));
    Copy(Match() + kLooks + index * 12, aim, 12);

    // The object that they hold doesn't count, nor what belongs to it
    const uint32_t heldEntry = Load32(Match() + kHeld + index * 4);
    const uint32_t held = heldEntry != kNone ? Load32(Match() + kObjects + heldEntry * kObjectSize) : kNone;
    uint32_t heldPart = kNone;
    if (held != kNone)
    {
        const uint32_t data = Data(ctx, held);
        Call(ctx, base, map_placement_construct, placement);
        if (const uint32_t number = SignedShort(data + 24); number != kNone)
        {
            Call(ctx, base, map_variant_get_object, Match() + 120, number, placement);
            heldPart = Load32(placement + 8);
        }
    }
    const bool wasHit = True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(flags)}, 0u, eyes, way, held, heldPart, kNone,
        found));
    const uint32_t place = Match() + kPlace + index * 12, surface = Match() + kSurface + index * 12;
    if (!wasHit)
    {
        // Nothing is there: note the end of the way, and "up" for the surface
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(place + axis * 4, Single(Real(eyes + axis * 4) + Real(way + axis * 4)));
        Copy(surface, kUpwards, 12);
        return 0;
    }
    Copy(place, found + 8, 12);
    Copy(surface, found + 36, 12);
    if (object != 0)
        Store32(object, Load32(found + 60));
    return 1;
})

// In Forge: does what the buttons of a player's controller say: change to the flying camera, take, let go, delete.
//   In:  r4 which: the player
// (name unconfirmed)
H3_REPLACE_INT(822700C8, forge_update_buttons, {
    // The buttons of a controller, 12 bytes for each {.., +2 for how many steps it is held, +3 the lowest bit: somebody has used it already}
    constexpr uint32_t kHoldButton = 0x829E75F4;
    // The wishes that are sent to the host (see forge_handle_event)
    enum : uint32_t { kDelete = 1, kSwitch = 2, kTake = 3 };
    const uint32_t which = ctx.r4.u32, number = which & 0xFFFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t mapping = TlsSlot(ctx, tls::kPlayerMappingGlobals), controller = Load32(mapping + (number + 13) * 4),
        user = Load32(mapping + (number + 29) * 4);
    const uint32_t buttons = controller * 256;
    const bool isInMenu = True(Call(ctx, base, menus_use_controller, kMenus, controller));
    const bool isRunning = True(Call(ctx, base, engine_round_counts)), isPlayback = True(Call(ctx, base, game_is_playback));
    const bool mayAct = isRunning && !isPlayback && !isInMenu;
    const auto IsUsed = [&](uint32_t button) { Store8(button + buttons + 3, Load8(button + buttons + 3) | 1); };
    const auto Held = [&](uint32_t button) { return Call(ctx, base, latched_value_get_byte, button + buttons) & 0xFF; };
    // Tells the host what the player wants: {+0 what, .., +8 the number of the thing on the map, +12 the player, .., 64 bytes}
    const auto Send = [&](uint32_t wish, uint32_t thing) {
        const uint32_t event = frame.Address(16);
        for (uint32_t i = 0; i < 64; i += 8)
            Store64(event + i, 0);
        Store32(event + 12, number);
        Store32(event, wish);
        Store32(event + 8, thing);
        Call(ctx, base, simulation_queue_add_forge_change, event);
    };

    // Change between player and flying camera. Only the host's rules may forbid it. (This is what sub_82089438 does for the other buttons)
    const uint32_t switchButton = kButtonUp + buttons, layout = Load8(switchButton + 9);
    const bool canRead = (Load8(switchButton + 3) & 1) == 0 && (int8_t(layout) == -1 || layout == Load8(switchButton + 8));
    if (canRead && Load8(switchButton + 2) != 0)
        if (True(Call(ctx, base, network_session_is_host)) || Load8(Load32(kForgeRules) + 433) != 1)
        {
            IsUsed(kButtonUp);
            if (mayAct && Load32(TlsElement(ctx, kPlayers, which, 880) + 40) != kNone)
                Send(kSwitch, 0);
        }
    if (!True(Call(ctx, base, player_has_starting_character, which)))
        return ctx.r3.u32;  // they play, and don't build

    // What the player looks at, and the entry of what they hold
    const auto HeldEntry = [&] { return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + (number + 14438) * 4); };
    const auto ObjectOf = [&](uint32_t entry) { return Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 428 + entry * 84); };
    const uint32_t lookedAt = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + (number + 14614) * 4);
    // Nothing is held: take what they look at
    if (HeldEntry() == kNone && Held(kButtonA) != 0 && mayAct && lookedAt != kNone)
    {
        IsUsed(kButtonA);
        Send(kTake, SignedShort(Data(ctx, lookedAt) + 24));
    }

    // Their camera has something to do while they hold nothing, and while they move what they hold
    const auto UpdateCamera = [&](bool isAllowed) {
        const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * 352;
        if (!isAllowed || director == 0)
            return;
        CallMethod(ctx, base, director + 4, 32, 1u);
        CallMethod(ctx, base, director + 4, 36, 1u);
    };
    const uint32_t entry = HeldEntry(), held = entry != kNone ? ObjectOf(entry) : kNone;
    if (entry == kNone)
        UpdateCamera(true);
    else if (held != kNone)
    {
        // Something is held: one button lets go of it at once, another one after 0.4 seconds
        const uint32_t data = Data(ctx, held);
        const bool isTakePressed = Held(kButtonA) != 0;
        bool letsGo = false;
        if ((isTakePressed || Held(kHoldButton) != 0) && mayAct)
        {
            if (isTakePressed)
            {
                IsUsed(kButtonA);
                letsGo = true;
            }
            const uint32_t steps = Held(kHoldButton);
            const double perSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
            if (int32_t(steps) >= int32_t(ppc::Fctiwz(Single(perSecond * Real(kTwoFifths) + Real(kHalf)))))
            {
                IsUsed(kHoldButton);
                letsGo = true;
            }
        }
        if (letsGo || (Load32(data + 276) & 4) != 0)
            Call(ctx, base, forge_send_let_go, held);
        UpdateCamera(Load8(TlsElement(ctx, kPlayers, which, 880) + 764) == 0);
    }

    // The button to delete: what they look at, or else what they hold. Not if it belongs to somebody else
    if ((lookedAt == kNone && HeldEntry() == kNone) || Held(kButtonY) == 0 || !mayAct)
        return ctx.r3.u32;
    const uint32_t entryNow = HeldEntry(), thing = lookedAt != kNone ? lookedAt : entryNow != kNone ? ObjectOf(entryNow) : kNone;
    const uint32_t owner = Call(ctx, base, object_get_rules_player, thing);
    if (thing == kNone || (owner != kNone && owner != which))
        return ctx.r3.u32;
    IsUsed(kButtonY);
    Send(kDelete, SignedShort(Data(ctx, thing) + 24));
    // If the menu for things is open, it shows something else now
    if (const uint32_t menu = Call(ctx, base, slot_list_find_last, kMenus, 4u, menu::kSandboxObjectPropertiesPanel); menu != 0)
        CallMethod(ctx, base, menu, 192, 0u, 1u);
    return ctx.r3.u32;
})

// In Forge: notes at which object a player looks. If it belongs to a bigger one, the whole counts. Then carries what the player holds
// along.
//   In:  r4 which: the player
// (name unconfirmed)
H3_REPLACE_INT(82270680, forge_update_looked_at, {
    const uint32_t which = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);

    // Whether another console decides about this match
    const bool isClient = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient;
    // What is kept while a map is built. For each player:
    const uint32_t index = uint16_t(which);
    const uint32_t forge = TlsSlot(ctx, tls::kGameEngineGlobals);
    const uint32_t map = forge + 120;                             // the changed map
    const uint32_t heldEntryAt = forge + 57752 + index * 4;       // which thing of the map they hold
    const uint32_t distanceAt = forge + 57816 + index * 4;        // how far in front of them they hold it
    const uint32_t goalAt = forge + 57880 + index * 12;           // the place that they look at
    const uint32_t surfaceAt = forge + 58264 + index * 12;        // how the surface there lies
    const uint32_t lookedAt = forge + 58456 + index * 4;          // the thing that they look at
    const uint32_t isTurnedAt = forge + 58520 + index;            // 1 while they turn the thing
    const uint32_t lastSpecialThing = forge + 59576;
    const uint32_t entry = frame.Address(80);                     // a copy of what the map says about a thing (84 bytes)

    // Copies what the changed map says about a thing
    auto readEntry = [&](uint32_t object) {
        Call(ctx, base, map_placement_construct, entry);
        Call(ctx, base, map_variant_get_object, map, SignedShort(Data(ctx, object) + 24), entry);
    };
    auto parentOf = [&](uint32_t object) { return Load32(Data(ctx, object) + 16); };
    // Goes up from a thing that is fixed to another one, to the last. Things that carry others, such as lifts, don't count: then it's kNone
    auto wholeOf = [&](uint32_t object) {
        for (uint32_t parent = parentOf(object); parent != kNone; parent = parentOf(object))
            object = parent;
        return True(Call(ctx, base, object_is_early_mover, object, 0u)) ? kNone : object;
    };

    // Gives the thing that a player gets hold of if they grab this object, or kNone if it can't be taken
    auto whatCanBeTaken = [&](uint32_t object) -> uint32_t {
        if (parentOf(object) != kNone)
            if (const uint32_t whole = wholeOf(object); whole != kNone)
                object = whole;
        // Only things that the map knows
        if (Load16(Data(ctx, object) + 24) == 0xFFFF)
            return kNone;
        readEntry(object);
        bool mayBeTaken = true;
        // The object may only stand in for the one in the map: then that is taken, if it is there
        if (object == Load32(entry + 8))
        {
            if (const uint32_t mapObject = Load32(entry + 4); mapObject != kNone)
                object = mapObject;
            else
                mayBeTaken = false;
        }
        // Not if it is a part of something else
        if (parentOf(object) != kNone && wholeOf(object) != kNone)
            mayBeTaken = false;
        // Not if the map may have none of this kind
        if (const uint32_t limit = Load32(entry + 12); mayBeTaken && limit != kNone && Real(forge + 54220 + limit * 12) < Real(kZero))
            mayBeTaken = false;
        if (Load8(entry + 67) != 0 && Load16(Data(ctx, object) + 340) != 0xFFFF)
            Store32(lastSpecialThing, object);
        // Not if it is destroyed
        if (((Load32(Data(ctx, object) + 276) >> 2) & 1) != 0)
            mayBeTaken = false;
        // Only some kinds of objects
        constexpr uint32_t kVehicle = 1, kWeapon = 2, kEquipment = 3, kScenery = 6, kCrate = 10;
        const uint32_t kind = Load8(Data(ctx, object) + 154);
        const bool isRightKind = kind == kVehicle || kind == kWeapon || kind == kEquipment || kind == kScenery || kind == kCrate;
        return isRightKind && mayBeTaken ? object : kNone;
    };

    // Moves the thing that a player holds to the place in front of them, or turns it
    auto carry = [&](uint32_t held) {
        const uint32_t data = Data(ctx, held);
        // A loose thing is pulled along by the physics. Others are put to their new place at once
        if (!True(Call(ctx, base, forge_object_is_fixed, held)))
        {
            const uint32_t at = frame.Address(0);
            const uint32_t goal = frame.Address(16);
            const uint32_t velocity = frame.Address(32);
            const uint32_t up = frame.Address(48);
            const uint32_t forward = frame.Address(64);
            // Where it is, how it is turned, and where it must go
            const double radius = Real(data + 44);
            for (uint32_t i = 0; i < 12; i += 4)
                Store32(at + i, Load32(data + 32 + i));
            Call(ctx, base, object_get_orientation, held, forward, up);
            for (uint32_t i = 0; i < 12; i += 4)
                Store32(goal + i, Load32(goalAt + i));
            if (True(Call(ctx, base, object_is_goal_kind, held)))
            {
                ctx.f1.f64 = radius;
                ctx.f2.f64 = Real(distanceAt);
                Call(ctx, base, point_push_out_of_camera_walls, goal);
            }
            // It may be three times its size away from there, and at least 1 (these are squares)
            const double threeSizes = Single(Single(radius * radius) * Real(kNine));
            const double most = threeSizes > Real(kOne) ? threeSizes : Real(kOne);
            const double y = Single(Real(goal + 4) - Real(at + 4));
            const double x = Single(Real(goal) - Real(at));
            const double z = Single(Real(goal + 8) - Real(at + 8));
            const double distance = Single(y * y + Single(x * x + Single(z * z)));
            if (distance > most)
            {
                // It is too far behind. If it moves towards the place by itself and is not much too far, let it
                Call(ctx, base, object_get_velocities, held, velocity, at);
                const double speedY = Real(velocity + 4);
                const double speedX = Real(velocity);
                const double speedZ = Real(velocity + 8);
                const double speed = Single(std::sqrt(Single(speedZ * speedZ + Single(speedX * speedX + Single(speedY * speedY)))));
                bool isOnItsWay = false;
                if (speed > Real(kFifth))
                {
                    // Compare the two directions
                    StoreFloat(at, x);
                    StoreFloat(at + 4, y);
                    StoreFloat(at + 8, z);
                    Call(ctx, base, vector3d_normalize, at);
                    Call(ctx, base, vector3d_normalize, velocity);
                    const double sameDirection = Single(Real(at + 8) * Real(velocity + 8)
                        + Single(Real(at) * Real(velocity) + Single(Real(at + 4) * Real(velocity + 4))));
                    const double limit = Real(kUsualDistance);
                    isOnItsWay = sameDirection > Real(kThreeFifths) && distance < Single(Single(limit * limit) * Real(kTwo));
                }
                // Else put it to the place at once, if there is room
                if (!isOnItsWay && True(Call(ctx, base, forge_find_room_for_object, Load32(data), goal)))
                    Call(ctx, base, forge_set_object_place, 0u, held, goal, forward, up);
            }
        }
        Call(ctx, base, forge_push_held_object, which, held);

        // Does the player turn it, or push it away or pull it nearer?
        const uint32_t player = TlsElement(ctx, kPlayers, which, 880);
        if (Load8(player + 764) != 0)
        {
            ctx.f1.f64 = Real(player + 776);
            ctx.f2.f64 = Real(player + 780);
            ctx.f3.f64 = -Real(player + 772);
            Call(ctx, base, forge_move_held_object, 0u, which, held);
            // The distance stays between 2 and 10
            const double least = Real(kTwo);
            const double most = Real(kTen);
            const double distance = Single(Real(player + 768) * Real(kThreeTenths) + Real(distanceAt));
            StoreFloat(distanceAt, distance > least ? (distance < most ? distance : most) : least);
            Store8(isTurnedAt, 1);
        }
        // They have just let go of the sticks: note in the map how the thing lies now
        else if (Load8(isTurnedAt) != 0)
        {
            Call(ctx, base, forge_note_object_place, 1u, held);
            Store8(isTurnedAt, 0);
        }
    };

    // What does the player look at?
    if (True(Call(ctx, base, player_has_starting_character, which)))
    {
        Store32(frame.Address(28), kNone);
        const uint32_t wasHit = Call(ctx, base, forge_find_what_is_looked_at, which, frame.Address(28));
        const uint32_t object = Load32(frame.Address(28));
        Store32(lookedAt, True(wasHit) && object != kNone ? whatCanBeTaken(object) : object);
        // Who builds has no weapons: drop all four that their body carries
        const uint32_t player = TlsElement(ctx, kPlayers, which, 880);
        const uint32_t unit = Load32(player + 40);
        if (unit != kNone && !isClient)
        {
            const uint32_t weapons = Data(ctx, unit) + 608;
            for (uint32_t i = 0; i < 4; ++i)
                if (const uint32_t weapon = Load32(weapons + i * 4); weapon != kNone)
                    Call(ctx, base, unit_drop_carried_weapon, Load32(player + 40), weapon, 0u, 0u);
        }
    }
    else
        Store32(lookedAt, kNone);

    // Do they hold a thing?
    const uint32_t heldEntry = Load32(heldEntryAt);
    const uint32_t held = heldEntry != kNone ? Load32(forge + 428 + heldEntry * 84) : kNone;
    if (held != kNone)
    {
        if (Load16(Data(ctx, held) + 24) != 0xFFFF)
        {
            readEntry(held);
            if (Load8(entry + 67) != 0)
                Store32(lastSpecialThing, held);
        }
        // Whoever holds a thing is responsible for the damage that it does
        const uint32_t unit = Load32(TlsElement(ctx, kPlayers, which, 880) + 40);
        if (!isClient && unit != kNone)
        {
            Call(ctx, base, unit_get_damage_owner, unit, frame.Address(0));
            Call(ctx, base, object_set_vector_192, held, frame.Address(0), 0u);
        }
        // Their own console moves it. If that isn't the host, only a thing that isn't fixed to another
        if (True(Call(ctx, base, player_belongs_to_this_console, which)) && (!isClient || parentOf(held) == kNone))
            carry(held);
    }

    // A dot of light at the place that they look at, a bit in front of the surface
    uint32_t answer = Call(ctx, base, player_has_starting_character, which);
    if (const uint32_t effect = Load32(kLookedAtEffect); True(answer) && effect != kNone)
    {
        const uint32_t direction = frame.Address(0);
        const uint32_t place = frame.Address(16);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            const double away = -Real(surfaceAt + i);
            StoreFloat(direction + i, away);
            StoreFloat(place + i, Single(away * Real(kTenth) + Real(goalAt + i)));
        }
        Call(ctx, base, vector3d_normalize, direction);
        answer = Call(ctx, base, effect_start_at_hit, effect, place, kUpwards, direction, 1u, 1u, 0u, 0u);
    }

    // The host looks after the things that were let go. Another console shows the markers of its copy of the map
    if (!isClient)
        return Call(ctx, base, forge_update_loose_objects);
    answer = Call(ctx, base, player_has_starting_character, which);
    if (True(answer))
        answer = Call(ctx, base, player_belongs_to_this_console, which);
    if (True(answer) && Load8(forge + 416) == 0)
        answer = Call(ctx, base, map_variant_show_markers, map, 1u);
    return answer;
})

// In Forge: writes what has changed in the match into a message for the other consoles.
//   In:  r3 engine: the kind of match
//        r4 changes: what may have changed, one bit each; gets what really has
//        r6 state: the state as the others know it; gets the new one
//        r7 leftover5: handed on
//   Out: r3 = what the other function has given
// (name unconfirmed)
H3_REPLACE_INT(822714E8, forge_match_state_collect, {
    // The changes, one bit each. The game calls those of the Forge player-roles, edited-object-ids, total-budget, variant-object-count
    // and game-type
    enum Change : uint32_t { kOfAllGames = 0x3F, kRoles = 0x40, kEditedObjects = 0x80, kBudget = 0x100, kCount = 0x200, kGameType = 0x400 };
    constexpr uint32_t kCollectOfAllGames = 252, kMostPlayers = 16;
    // Where they are in the match ..
    constexpr uint32_t kMatchRoles = 57748, kMatchEdited = 57752, kMatchBudget = 412, kMatchCount = 372, kMatchGameType = 404;
    // .. and in what the others know
    constexpr uint32_t kStateBudget = 52, kStateRoles = 54, kStateEdited = 56, kStateCount = 128, kStateGameType = 132;
    const uint32_t engine = ctx.r3.u32, changes = ctx.r4.u32, state = ctx.r6.u32, leftover = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const auto Match = [&](uint32_t at) { return TlsSlot(ctx, tls::kGameEngineGlobals) + at; };
    const auto MayHaveChanged = [&](uint32_t what) { return (Load32(changes) & what) != 0; };
    uint32_t changed = 0;
    // What all kinds of matches have
    if (MayHaveChanged(kOfAllGames))
    {
        const uint32_t wanted = Load32(changes) & kOfAllGames, found = frame.Address(0);
        Store32(found, 0);
        CallMethod(ctx, base, engine, kCollectOfAllGames, wanted, found, state, leftover, 0u);
        changed = Load32(found);
    }
    // Who may change the map, one bit for each player
    if (MayHaveChanged(kRoles) && Load16(state + kStateRoles) != Load16(Match(kMatchRoles)))
    {
        Store16(state + kStateRoles, Load16(Match(kMatchRoles)));
        changed |= kRoles;
    }
    // Which object each player holds
    if (MayHaveChanged(kEditedObjects))
        for (uint32_t player = 0; player < kMostPlayers; ++player)
        {
            const uint32_t held = Load32(Match(kMatchEdited) + player * 4), known = state + kStateEdited + player * 4;
            if (Load32(known) == held)
                continue;
            Store32(known, held);
            changed |= kEditedObjects;
        }
    // The money that is left for new things, without what is behind the point
    if (MayHaveChanged(kBudget))
    {
        const uint32_t known = SignedShort(state + kStateBudget), budget = ToWhole(Real(Match(kMatchBudget)));
        if (known != Signed16(budget))
        {
            Store16(state + kStateBudget, budget);
            changed |= kBudget;
        }
    }
    // How many things the map has
    if (MayHaveChanged(kCount))
    {
        const uint32_t count = SignedShort(Match(kMatchCount));
        if (Load32(state + kStateCount) != count)
        {
            Store32(state + kStateCount, count);
            changed |= kCount;
        }
    }
    // For which kind of game the map is made
    if (MayHaveChanged(kGameType))
    {
        const uint32_t gameType = Load32(Match(kMatchGameType));
        if (Load32(state + kStateGameType) != gameType)
        {
            Store32(state + kStateGameType, gameType);
            changed |= kGameType;
        }
    }
    Store32(changes, changed);
    return ctx.r3.u32;
})

// In Forge: an object has come to rest. If it lies on another one that can move, its place is kept as seen from there.
//   In:  r3 the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822729D0, forge_note_place_on_parent, {
    // Of an object: +4 bits, +16 what it hangs on, +20 (byte) by which part, +24 (short) its number in the map, +148 its own number (8 bytes),
    // +164 what it lies on, +172 bits, +316 (short) where its matrices are
    constexpr uint32_t kLiesOnSomething = 6, kIsHeld = 1 << 4, kIsFixed = 1 << 26;
    // An entry of the map: +0 (short) bits, +16 the place, +28 and +40 two directions, +52 the number of the object that all this is seen from
    constexpr uint32_t kIsSeenFromOther = 256, kIsFixedToOther = 512, kPlaceHasChanged = 2048;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    const uint32_t data = Data(ctx, object);
    if (Load16(data + 24) == 0xFFFF)
        return ctx.r3.u32;  // not a part of the map

    // What does it lie on? If on nothing: does it hang on something that moves by itself?
    uint32_t other = (Load32(data + 172) & kLiesOnSomething) != 0 ? Load32(data + 164) : kNone;
    if (other == kNone)
    {
        if (object == kNone)
            return ctx.r3.u32;
        other = object;
        for (uint32_t parent; (parent = Load32(Data(ctx, other) + 16)) != kNone;)
            other = parent;
        if (other == object || !True(Call(ctx, base, object_is_early_mover, other, 0u)))
            return ctx.r3.u32;
    }
    if (other == object)
        return ctx.r3.u32;

    // Its entry in the map as it is now, and where both are
    const uint32_t way = frame.Address(0), ownPlace = frame.Address(16), otherPlace = frame.Address(32);
    const uint32_t ahead = frame.Address(48), up = frame.Address(64), entry = frame.Address(80), matrix = frame.Address(176);
    Call(ctx, base, map_placement_construct, entry);
    Call(ctx, base, object_get_origin, object, ownPlace);
    Call(ctx, base, object_get_origin, other, otherPlace);
    Call(ctx, base, object_get_orientation, object, ahead, up);
    Call(ctx, base, map_variant_get_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(data + 24), entry);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(otherPlace + i) - Real(ownPlace + i)));

    // How the other one is turned, without its place. That turns the way and the directions into what the other one sees
    const uint32_t otherData = Data(ctx, other);
    Call(ctx, base, memory_copy, matrix, otherData + SignedShort(otherData + 316), 52u);
    Copy(matrix + 40, kZeroVector, 12);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, way, way);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, ahead, entry + 28);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, up, entry + 40);
    const uint32_t bits = Load16(entry) | kIsSeenFromOther;
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(entry + 16 + i, Real(way + i));
    Store64(entry + 52, Load64(otherData + 148));
    Store16(entry, bits);

    // One that can't move by itself is fixed to the other one, so that it goes along
    if (True(Call(ctx, base, forge_object_is_fixed, object)) && (Load32(data + 172) & kIsHeld) == 0)
    {
        if (Load8(data + 20) != 255)
            Call(ctx, base, objects_detach, object);
        Call(ctx, base, object_attach_to_bone, other, object, 0u);
        Store16(entry, bits | kIsFixedToOther);
        Store32(data + 4, Load32(data + 4) | kIsFixed);
        Call(ctx, base, object_changed, object, kPlaceHasChanged);
    }

    // Into the map with it, and tell the other consoles
    Call(ctx, base, map_variant_set_entry, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, SignedShort(data + 24), entry, 1u);
    Call(ctx, base, network_note_map_place_change, SignedShort(data + 24), 2u, 0u);
    return ctx.r3.u32;
})

// Says whether a player looks at a place, or nearly so: a line from the eyes, in the direction of the aim and just as long as the place is far
// away, must pass the place at no more than the radius.
//   In:  r3 which: the player
//        r4 the place
//        f1 radius: how far beside it still counts
//   Out: r3 = 1 or 0
H3_REPLACE_INT(822753A8, player_looks_at_place, {
    constexpr uint32_t kAim = 460;  // in the data of a character: a direction of length 1
    const double radius = ctx.f1.f64;
    const uint32_t which = ctx.r3.u32, place = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t unit = Load32(TlsElement(ctx, kPlayers, which, 880) + 40);
    const uint32_t data = unit != kNone ? Data(ctx, unit) : 0;
    if (data == 0)
        return 0;  // the player is dead
    const uint32_t line = frame.Address(0), eyes = frame.Address(16);
    Copy(line, data + kAim, 12);
    Call(ctx, base, object_get_aim_target_position, unit, eyes);
    // How far away is the place?
    const double x = Single(Real(place) - Real(eyes)), y = Single(Real(place + 4) - Real(eyes + 4)), z = Single(Real(place + 8) - Real(eyes + 8));
    const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(line + at, Single(Real(line + at) * distance));
    ctx.f1.f64 = radius;
    return True(Call(ctx, base, ray_intersects_sphere, eyes, line, place)) ? 1 : 0;
})

// A player has died: notes the time, works out how long it takes until the player comes back, takes a life away, and tells all players
// who did it.
//   In:  r3 killer: the player who did it, or kNone
//        r4 killerObject: the object that did it
//        r5 victim: the player who died
//        r6 isBetrayal: 1 if the killer is a friend
//        r7 how: the kind of damage * 4 + the way {1 to the head, 2 stuck to them or from behind, 3 by a vehicle}
//        r8 isFromGrave: 1 if the killer can have been dead already
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82275A98, player_was_killed, {
    // By what somebody can be killed (the kinds of damage), and in which way
    enum : uint32_t { kFalling = 1, kCollision = 2, kSniperRifle = 14, kBeamRifle = 15, kLaser = 21, kFlamethrower = 23, kSword = 25,
                      kFireGrenade = 30, kBombExplosion = 33, kNoMessage = 58 };
    enum : uint32_t { kToTheHead = 1, kStuckOrFromBehind = 2, kByVehicle = 3 };
    enum : uint32_t { kMelee = 3, kGrenade = 4 };  // groups of kinds
    // What the kind of match gets to know: bits
    enum : uint32_t { kWasMelee = 1, kWasFromBehind = 2, kWasCollision = 4, kWasStuck = 8, kWasHead = 0x10, kWasLeader = 0x20, kWasLastOfTeam = 0x40,
                      kWereOnlyTwo = 0x80 };
    constexpr uint32_t kGroups = kGroupsOfDamage, kGroupCount = 61, kLives = 710, kTeam = 312, kUnit = 40, kExtraWait = 636;
    const uint32_t killer = ctx.r3.u32, killerObject = ctx.r4.u32, victim = ctx.r5.u32, isBetrayal = ctx.r6.u32 & 0xFF, how = ctx.r7.u32;
    const bool isFromGrave = (ctx.r8.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    if (EngineOfMatch(ctx) == 0)
        return ctx.r3.u32;
    const auto PlayerOf = [&](uint32_t handle) { return TlsElement(ctx, kPlayers, handle, 880); };
    const auto TeamOf = [&](uint32_t handle) { return Load32(PlayerOf(handle) + kTeam); };
    const auto HasTeams = [&] { return True(Call(ctx, base, engine_has_teams)); };
    const auto AreEnemies = [&](uint32_t one, uint32_t other) { return True(Call(ctx, base, game_engine_teams_are_enemies, one, other)); };
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    const uint32_t player = PlayerOf(victim), kind = (how & 0xFF) >> 2, way = how & 3;
    const uint32_t group = kind < kGroupCount ? Load32(kGroups + kind * 4) : 0;

    // When it was, counted from the begin of the round
    const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 57612));
    Store32(player + 716, uint32_t(std::max(since, 0)));
    // Players who kill themselves wait longer until they come back; so do those who kill a friend
    if (killer != kNone)
    {
        const bool areEnemies = AreEnemies(TeamOf(killer), Load32(player + kTeam));
        const auto WaitLonger = [&](uint32_t who, uint32_t rule) {
            const uint32_t rules = RulesOfMatch(ctx);
            Store32(who + kExtraWait, Load32(who + kExtraWait) + StepsFromSeconds(ctx, Load8(rules + rule)));
        };
        if (killer == victim)
            WaitLonger(player, 268);
        else if (!areEnemies && Load32(player + 632) == 0)
            WaitLonger(PlayerOf(killer), 269);
    }

    // One life less. When it was the last one, they get one of those that belong to the whole team
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2 && !IsClient() && True(Call(ctx, base, engine_round_counts)))
        if (const uint32_t lives = SignedShort(player + kLives); lives != kNone)
        {
            const uint32_t livesNow = uint32_t(std::max(int32_t(lives - 1), 0));
            Store16(player + kLives, livesNow);
            if (livesNow == 0 && HasTeams())
            {
                const uint32_t team = Load32(player + kTeam);
                const bool isActive = True(Call(ctx, base, team_is_active, team));
                const uint32_t teamLives = TlsSlot(ctx, tls::kGameEngineGlobals) + 34 + team;
                if (isActive && int8_t(Load8(teamLives)) > 0)
                {
                    Store8(teamLives, Load8(teamLives) - 1);
                    Call(ctx, base, engine_state_note_change, 2u);
                    Store16(player + kLives, Load16(player + kLives) + 1);
                }
            }
            Call(ctx, base, player_rules_changed, Signed16(victim), 512u);
        }
    Call(ctx, base, player_work_out_wait, victim);

    // Which message do all players see? And the bits
    const uint32_t flagsAt = frame.Address(0);  // the medals change them, too
    uint32_t message = kNone, flags = 0;
    const uint32_t weaponsMessage = kind == kFlamethrower || kind == kFireGrenade ? 55 : kind == kLaser ? 54 : 0;
    if (kind == kNoMessage)
        ;
    else if ((Load32(player + 4) & 2) != 0)
        message = 11;  // they have left the match
    else if (killer == kNone)
        message = kind == kFalling ? 35 : kind == kBombExplosion ? kNone : 13;
    else if (killer == victim)
        message = kind == kFalling ? 35 : 1;
    else if (isBetrayal != 0)
        message = 2;
    else
    {
        if (group == kMelee)
        {
            message = way == kStuckOrFromBehind ? 44 : 37;
            flags = way == kStuckOrFromBehind ? kWasMelee | kWasFromBehind : kWasMelee;
        }
        else if (kind == kCollision || way == kByVehicle)
        {
            message = 36;
            flags = kWasCollision;
        }
        else if (group == kGrenade && way == kStuckOrFromBehind)
        {
            message = 42;
            flags = kWasStuck;
        }
        else
            message = way == kToTheHead && (kind == kSniperRifle || kind == kBeamRifle) ? 43 : weaponsMessage;
        if (way == kToTheHead)
            flags |= kWasHead;
        // Was it the leader?
        if (!True(Call(ctx, base, players_are_all_first)) && Call(ctx, base, player_get_place, victim) == 0)
            flags |= kWasLeader;
        // With teams: is only one of the team left? Without: were only two players alive?
        if (HasTeams())
            if (const uint32_t team = Load32(player + kTeam);
                True(Call(ctx, base, team_is_active, team)) && Call(ctx, base, team_count_living, team) == 1)
                flags |= kWasLastOfTeam;
        if (!HasTeams())
        {
            const uint32_t living = frame.Address(32);  // a list to go through them: {the player, the table, ..}
            Store32(living + 12, kNone);
            Store32(living + 8, kNone);
            Store32(living + 4, TlsSlot(ctx, kPlayers));
            uint32_t count = 0;
            while (True(Call(ctx, base, iterator_next_skipping_unowned, living)))
                ++count;
            if (count == 2)
                flags |= kWereOnlyTwo;
        }
    }
    Store32(flagsAt, flags);
    // The kind of match can have its own message for it (such as "killed the king")
    if (const uint32_t engine = EngineOfMatch(ctx), its = CallMethod(ctx, base, engine, 204, killer, victim, isBetrayal); its != kNone)
        message = its;

    // Sends a message about two players, who may be nobody
    const auto Tell = [&](uint32_t event, uint32_t what, uint32_t who, uint32_t whom) {
        match_news::Send(ctx, base, event,
            { .kind = match_news::kAnyGame, .which = what, .player = who, .team = who != kNone ? TeamOf(who) : kNone, .otherPlayer = whom,
                .otherTeam = TeamOf(whom) });
    };

    // Medals for the killer
    uint32_t inARow = 0;
    if (killer != kNone && killer != victim && isBetrayal == 0)
    {
        const auto Medal = [&](uint32_t medal) { Call(ctx, base, give_medal, medal, killer & 0xFFFF, killer, victim, flagsAt); };
        // How many has each of them killed? {.., +22 without dying, +24 in a short time, .., +32 .., +36 to +42 the same with four kinds of weapons}
        const uint32_t numbers = Call(ctx, base, game_engine_get_state), its = numbers + (killer & 0xFFFF) * 52,
            victims = numbers + (victim & 0xFFFF) * 52;
        const uint32_t atOnce = SignedShort(its + 24), inTheTeam = SignedShort(its + 34);
        const uint32_t byWeapon[] = { SignedShort(its + 36), SignedShort(its + 38), SignedShort(its + 42), SignedShort(its + 40) };
        inARow = SignedShort(its + 22);
        bool hadMany = false;  // had the victim killed at least 5 in a row?
        for (const uint32_t which : { 22, 36, 38, 40, 42 })
            hadMany = hadMany || Short(victims + which) >= 5;

        if (atOnce >= 2 && atOnce <= 10)
            Medal(atOnce);  // double kill, triple kill ..
        if (inARow >= 5 && inARow <= 30 && inARow % 5 == 0)
            Medal(10 + inARow / 5);
        for (uint32_t i = 0; i < 4; ++i)
            if (byWeapon[i] == 5 || byWeapon[i] == 10)
                Medal(17 + i * 2 + (byWeapon[i] == 10 ? 1 : 0));
        // All of a team
        if (int32_t(inTheTeam) >= 4 && HasTeams())
            if (const uint32_t team = Load32(player + kTeam);
                True(Call(ctx, base, team_is_active, team)) && int32_t(Call(ctx, base, team_count_living, team)) <= 1)
                Medal(0);
        // For the weapon
        if (way == 0 || way == kToTheHead)
        {
            if ((kind == kSniperRifle || kind == kBeamRifle) && way == kToTheHead)
                Medal(41);
            else if (kind == kLaser)
                Medal(39);
            else if (kind == kFlamethrower || kind == kFireGrenade)
                Medal(44);
        }
        // Was the victim just jumping at them with the sword?
        const auto IsAttackingWithSword = [&] {
            constexpr uint32_t kSwordsName = 774, kCharacter = 0, kWeapon = 2;
            const uint32_t unit = Load32(player + kUnit);
            if (unit == kNone || Load8(ObjectEntry(ctx, unit) + 3) != kCharacter)
                return false;
            const uint32_t data = Data(ctx, unit), hand = Signed8(Load8(data + 602));
            const uint32_t weapon = hand != kNone ? Load32(data + 608 + hand * 4) : kNone;
            if (weapon == kNone || Load8(ObjectEntry(ctx, weapon) + 3) != kWeapon)
                return false;
            return Load32(TagData(Load32(Data(ctx, weapon))) + 1020) == kSwordsName && data != 0 && Load8(data + 1218) == 6
                && (Load32(data + 1224) & 1) != 0;
        };
        if (IsAttackingWithSword() && kind != kSword)
        {
            Medal(33);
            message = 50;
        }
        if (kind == kCollision || way == kByVehicle)
            Medal(34);
        if (group == kGrenade && way == kStuckOrFromBehind)
            Medal(40);

        const uint32_t killerData = PlayerOf(killer), unit = Load32(killerData + kUnit);
        if (unit == kNone)
        {
            // They were dead themselves already, for some time
            const double steps = double(int32_t(Load32(killerData + 648)));
            if (Single(Single(steps) * Real(TlsSlot(ctx, kGameTime) + 8)) > Real(kNineteenTwentieths) && isFromGrave)
            {
                Medal(37);
                message = 51;
            }
        }
        else if (HasTeams())
        {
            // They sat in a vehicle, but weren't the driver: a medal for the driver, too
            const uint32_t vehicle = Load32(Data(ctx, unit) + 16), seat = Load16(Data(ctx, unit) + 582);
            const auto FindDriver = [&]() -> uint32_t {
                constexpr uint32_t kIsDriver = 2, kCharactersAndVehicles = 0x1003;
                if (vehicle == kNone || seat == 0xFFFF)
                    return kNone;
                uint32_t outermost = unit;
                for (uint32_t next = unit; next != kNone; next = Load32(Data(ctx, next) + 16))
                    outermost = next;
                if (True(Call(ctx, base, unit_seat_test_flag, vehicle, seat, kIsDriver)) && outermost == vehicle)
                    return kNone;
                const uint32_t driversSeat = Call(ctx, base, unit_find_driver_seat, outermost);
                if (int16_t(driversSeat) == -1)
                    return kNone;
                const uint32_t driver = Call(ctx, base, unit_rider_in_seat, outermost, driversSeat);
                if (driver == kNone || (ShiftBit(Load8(ObjectEntry(ctx, driver) + 3)) & kCharactersAndVehicles) == 0)
                    return kNone;
                return Load32(Data(ctx, driver) + 380);
            };
            const uint32_t driver = FindDriver();
            if (driver != kNone && (driver & 0xFFFF) < 16 && !AreEnemies(Load32(killerData + kTeam), TeamOf(driver)))
            {
                Call(ctx, base, give_medal, 45u, driver & 0xFFFF, driver, killer, flagsAt);
                if (!IsClient())
                    Tell(frame.Address(48), 56, driver, killer);
            }
        }
        if (hadMany)
            Medal(38);
        if (group == kMelee)
            Medal((Load32(flagsAt) & kWasFromBehind) != 0 ? 42 : 43);
    }

    if (!IsClient() && message != kNone)
        Tell(frame.Address(96), message, killer, victim);
    // The kind of match does what it has to do: points, and so on
    const uint32_t engine = EngineOfMatch(ctx);
    return CallMethod(ctx, base, engine, 196, killer, killerObject, victim, isBetrayal, Load32(flagsAt), inARow);
})

// A player has died: works out how long it takes until the player comes back, and keeps the place of death for the camera.
//   In:  r3 which: the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(822768D0, player_work_out_wait, {
    constexpr uint32_t kLastDeath = 88040, kSameMoment = 88044;  // in the state of the match: when, and how many then
    const uint32_t which = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const auto Rules = [&] { return RulesOfMatch(ctx); };
    const uint32_t player = TlsElement(ctx, kPlayers, which, 880);
    // The rules say how long; more for those who killed themselves or a friend; and at least one second
    const int32_t extra = int32_t(Load32(player + 636)), least = int32_t(StepsFromSeconds(ctx, 1));
    const int32_t earliest = std::max(extra, least);
    int32_t wait = std::max(int32_t(uint32_t(extra) + StepsFromSeconds(ctx, Load8(Rules() + 267))), least);
    // The players of a team can come back together: then this one takes the time of the next friend who waits
    if (True(Call(ctx, base, engine_has_teams)) && (Load8(Rules() + 264) & 1) != 0)
    {
        const uint32_t others = frame.Address(16);  // a list to go through them: {the player, the table, ..}
        Store32(others + 4, TlsSlot(ctx, kPlayers));
        Store32(others + 12, kNone);
        Store32(others + 8, kNone);
        while (True(Call(ctx, base, players_iterator_next_active, others)))
        {
            const uint32_t other = Load32(others);
            if (int32_t(Load32(other + 632)) <= 0)
                continue;
            const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
            if (True(CallMethod(ctx, base, engine, 180, Load32(other + 312), Load32(player + 312))))
                continue;  // an enemy
            const int32_t otherWait = int32_t(Load32(other + 632));
            if (otherWait >= earliest && otherWait < wait)
                wait = otherWait;
        }
    }
    if (Load8(Rules() + 270) == 0)
        Store32(player + 636, 0);

    // Keep the place of the head for the camera
    const uint32_t record = TlsSlot(ctx, tls::kGameEngineGlobals) + Signed16(which) * 24, head = record + 66232, unit = Load32(player + 40);
    Store8(record + 66228, unit != kNone ? 1 : 0);
    if (unit != kNone)
        Call(ctx, base, object_get_head_position, unit, head);
    else
        Copy(head, kNowhere, 12);
    Call(ctx, base, player_rules_changed, Signed16(which), 1u);
    // If several die at the same moment, each one waits a little longer
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12), match = TlsSlot(ctx, tls::kGameEngineGlobals);
        const uint32_t before = now == Load32(match + kLastDeath) ? Load32(match + kSameMoment) : 0;
        wait += int32_t(before * 2);
        Store32(match + kLastDeath, now);
        Store32(match + kSameMoment, before + 1);
        Call(ctx, base, player_set_wait, which, wait);
    }
    Store16(record + 66244, uint32_t(wait));
    Store16(record + 66246, uint32_t(wait));
    return ctx.r3.u32;
})

// Sets the look (colors, armor, name) of every player again.
//   Out: r3 = a leftover
H3_REPLACE_INT(82278410, players_set_looks_again, {
    constexpr uint32_t kLook = 352, kLookBytes = 272;  // in a player's data
    GuestFrame frame(ctx, base, 304);
    const uint32_t playerAt = frame.Address(0), search = frame.Address(4), look = frame.Address(16);
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        return player;
    };
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    // A copy, because setting the look writes over the old one
    while (const uint32_t player = NextPlayer())
    {
        Call(ctx, base, memory_copy, look, player + kLook, kLookBytes);
        Call(ctx, base, player_set_look, Load32(search + 4), look);
    }
    return 0;
})

// Notes which teams have players, and which have players who are really there. If that has changed, the other consoles and the
// statistics are told.
//   Out: r3 = a leftover
H3_REPLACE_INT(82278530, match_update_teams, {
    constexpr uint32_t kHasLeft = 2, kTeams = 8, kTeamsWithPlayers = 12, kTeamsOfMatch = 14;
    GuestFrame frame(ctx, base, 80);
    const auto Match = [&ctx] { return TlsSlot(ctx, tls::kGameEngineGlobals); };
    const uint32_t oldActive = Load16(Match() + kTeamsWithPlayers), oldKnown = Load16(Match() + kTeamsOfMatch);
    // Go through all players: a bit for each team that has somebody, and one for each that has somebody who is still there
    const uint32_t search = frame.Address(4);
    const auto NextPlayer = [&] {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), player);
        return player;
    };
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    uint32_t active = 0, known = 0;
    for (uint32_t player = NextPlayer(); player != 0; player = NextPlayer())
    {
        const uint32_t team = Load32(player + 312);
        if (team == kNone)
            continue;
        if ((Load32(player + 4) & kHasLeft) == 0)
            active |= ShiftBit(team);
        known |= ShiftBit(team);
    }
    if (active == oldActive && known == oldKnown)
        return ctx.r3.u32;
    // Something has changed
    const uint32_t before = Load16(Match() + kTeamsWithPlayers);
    Store16(Match() + kTeamsWithPlayers, active);
    Store16(Match() + kTeamsOfMatch, Load16(Match() + kTeamsOfMatch) | known);
    Call(ctx, base, engine_state_note_change, 1u);
    Call(ctx, base, match_statistics_note_teams);
    // For a new team this is the first match that it plays
    for (uint32_t team = 0; team < kTeams; ++team)
        if ((ShiftBit(team) & active & ~before) != 0)
            Call(ctx, base, statistics_set_number, kNone, team, uint32_t(statistics::number::kGamesPlayed), 1u);
    return ctx.r3.u32;
})

// Help with aiming: decides whether a thing can be a target, and how strongly it pulls the crosshair.
//   In:  r3 aim: what is known about the player's aim
//        r5 target: the thing: +36 a direction, +48 the angle that still counts, +68 its direction, +80 the distance, +88 .. gets three
//          strengths
//        f1 strength: how strong at all
//   Out: r3 = 1 if it can be a target, else 0
// (name unconfirmed)
H3_REPLACE_INT(8227A098, aim_judge_target, {
    constexpr uint32_t kOnlyNear = 1 << 3, kOnlyNearIfWanted = 1 << 5;            // bits of the aim
    constexpr uint32_t kHasLimit = 1 << 0, kIsNear = 1 << 1;                      // bits of the thing
    constexpr uint32_t kBits = 100, kLimit = 104, kDistance = 80, kStrengths = 88;  // in the thing
    const uint32_t aim = ctx.r3.u32, target = ctx.r5.u32;
    const double strength = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double zero = Real(kZero), one = Real(kOne), minusOne = Real(kMinusOne);

    // It counts only from one side: the angle between where it looks and the way to it
    if (Real(target + 48) > zero)
    {
        const double cosine = Single(Real(target + 36) * -Real(target + 68)
            + Single(Real(target + 44) * -Real(target + 76) + Single(Real(target + 40) * -Real(target + 72))));
        ctx.f1.f64 = !(cosine > minusOne) ? minusOne : cosine < one ? cosine : one;
        Call(ctx, base, arc_cosine_clamped);
        if (ctx.f1.f64 > Real(target + 48))
            return 0;
    }
    if (strength == zero)
        return 0;

    // Not if it is too far away. A thing can have a limit of its own; else that of the aim counts
    const auto IsTooFar = [&] {
        const double own = Real(target + kLimit);
        return (own == zero ? Real(aim + 48) : own) < Real(target + kDistance);
    };
    bool counts = true;
    if (const uint32_t aimBits = Load32(aim + 32); (aimBits & (kOnlyNear | kOnlyNearIfWanted)) != 0)
        counts = (Load32(target + kBits) & kHasLimit) != 0 ? !IsTooFar() : (aimBits & kOnlyNearIfWanted) != 0;
    // Note that it isn't near any more, also if it doesn't count
    if (const uint32_t bits = Load32(target + kBits); (bits & kIsNear) != 0 && IsTooFar())
        Store32(target + kBits, bits & ~kIsNear);
    if (!counts)
        return 0;

    // How strongly it pulls, from its angle and distance. The numbers for that are in the aim: a limit for the angle, and two distances
    const auto Pull = [&](uint32_t numbers) {
        ctx.f1.f64 = Real(target + 84);
        ctx.f2.f64 = Real(aim + numbers);
        ctx.f3.f64 = Real(target + kDistance);
        ctx.f4.f64 = Real(aim + numbers + 8);
        ctx.f5.f64 = Real(aim + numbers + 4);
        Call(ctx, base, value_fade_with_two_distances);
        return ctx.f1.f64;
    };
    const double first = Pull(4);
    if (Load8(target + 52) != 0)
    {
        // This one must be right in the middle, and pulls nothing
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(target + kStrengths + i, zero);
        return !(first < one);
    }
    StoreFloat(target + kStrengths, first);
    StoreFloat(target + kStrengths + 4, Pull(36));
    StoreFloat(target + kStrengths + 8, Single(Pull(16) * strength));
    return Real(target + kStrengths) != zero || Real(target + kStrengths + 4) != zero || Real(target + kStrengths + 8) != zero;
})

// Chooses the place where a player comes back: gives every place points for friends and enemies near it, and takes the best one with room.
//   In:  r3 the player
//   Out: r3 = the place (an object), or NONE
// (name unconfirmed)
H3_REPLACE_INT(8227B018, player_choose_spawn_point, {
    constexpr uint32_t kMostPlaces = 256, kSpawnWeightIsLess = 0x8227B948;
    // Which places: only those for the beginning of a match, the usual ones, or all
    enum : uint32_t { kAllPlaces = 0, kUsualPlaces = 2, kPlacesForBeginning = 4 };
    constexpr uint32_t kTimesComeBack = 872, kStartingPlace = 12;
    const uint32_t which = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 19184);
    const uint32_t number = frame.Address(0), where = frame.Address(8), places = frame.Address(32), order = frame.Address(1056);
    const uint32_t points = frame.Address(2080), influences = frame.Address(3104);
    const uint32_t player = TlsElement(ctx, kPlayers, which, 880), isFirstTime = Load32(player + 4) >> 3 & 1;

    // Collects the places that are allowed behind those that are in the list already, and says how many there are now
    const auto Collect = [&](uint32_t kind, uint32_t already) {
        Store32(number, kMostPlaces - already);
        Call(ctx, base, player_list_spawn_points, which, 0u, kind, places + already * 4, number);
        return Load32(number) + already;
    };
    // The first time in a match those for the beginning, too
    uint32_t count = Collect(isFirstTime ? kPlacesForBeginning : kUsualPlaces, 0);
    if (isFirstTime)
        count = Collect(kUsualPlaces, count);
    // None? Then the rules are less strict
    if (count == 0)
        count = Collect(kAllPlaces, 0);
    if (count == 0)
        return kNone;

    const auto Note = [&](uint32_t place) {
        Store16(player + kTimesComeBack, uint32_t(Load16(player + kTimesComeBack)) + 1);
        return place;
    };
    // Goes through the places, the best one first, and takes the first one where the body has room
    const auto TakeFirstWithRoom = [&] {
        Call(ctx, base, player_get_model_tags, which, number, 0u);
        const uint32_t model = Load32(number);
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t place = Load32(places + Load32(order + i * 4) * 4);
            if (model == kNone || place == kNone)
                continue;
            Call(ctx, base, spawn_point_get_place, place, model, where);
            if (True(Call(ctx, base, spawn_place_has_room, model, where)))
                return Note(place);
        }
        return kNone;
    };

    // Only one? Then nothing has to be compared
    if (count == 1)
    {
        const uint32_t only = Load32(places);
        // (The original looks through the list even if this one isn't a place, although no order was made. That doesn't happen)
        return only != kNone ? Note(only) : TakeFirstWithRoom();
    }

    // Where are friends, enemies and dangers? How good is each place because of them?
    Call(ctx, base, spawn_influences_collect, which, influences);
    if (int32_t(count) < 0)
        return kNone;  // (doesn't happen)
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(places + i * 4), data = Data(ctx, object);
        // What was set for it in the map: {+0 bits, +2 (byte) what it is, .., +36 and +40 how large it is}
        const uint32_t details = data + SignedShort(data + 340);
        const uint32_t isStart = Load8(details + 2) == kStartingPlace && (Load16(details) & 2) != 0 ? 1 : 0;
        Call(ctx, base, object_get_origin, object, where);
        ctx.f1.f64 = Real(details + 36);
        ctx.f2.f64 = Real(details + 40);
        Call(ctx, base, spawn_place_get_weight, where, isFirstTime, isStart, 0u, 0u, influences);
        StoreFloat(points + i * 4, ctx.f1.f64);
        Store32(order + i * 4, i);
    }
    // The best one first
    Call(ctx, base, sort_values, order, count, kSpawnWeightIsLess, points);
    return TakeFirstWithRoom();
})

// Says how the lives of the players are counted in this match.
//   Out: r3 = bit 0: each player has a number of lives, or the whole team has
// (name unconfirmed)
H3_REPLACE_INT(8227B730, match_players_may_spawn_bits, {
    constexpr uint32_t kMultiplayer = 2, kRules = 568, kLivesOfPlayer = 265, kLivesOfTeam = 266;  // 0: as many as they like
    GuestFrame frame(ctx, base, 16);
    // The rules of the match; other kinds of games have none
    const auto Rules = [&] {
        const uint32_t game = TlsSlot(ctx, kGame);
        return Load32(game + 16) == kMultiplayer ? game + kRules : 0;
    };
    const bool playersHaveLives = Load8(Rules() + kLivesOfPlayer) != 0;
    const bool teamsHaveLives = True(Call(ctx, base, engine_has_teams)) && Load8(Rules() + kLivesOfTeam) != 0;
    return playersHaveLives || teamsHaveLives ? 1 : 0;
})

// Makes the description of one thing that makes places good or bad for players who come back, such as a friend, an enemy or a vehicle.
//   In:  r3 kind: what kind of thing: 0 to 4 and 10, 11 from the level or the shared settings, 5 an area, 6 a weapon in use, 7 a vehicle, 8 a
//          projectile, 9 equipment
//        r4 the object, or kNone
//        r5 influence: gets the description (72 bytes)
//        r6 sizeOut: for kind 4 only: gets a size
//   Out: r3 = 1 if it counts, else 0
H3_REPLACE_INT(8227C0E0, spawn_influence_make, {
    const uint32_t kind = ctx.r3.u32, object = ctx.r4.u32, influence = ctx.r5.u32, sizeOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);

    // The things that a description is made of in the same way: where the scenario has a list with settings for them (how many, then where
    // they are), and where the settings that all levels share are
    struct Settings { uint32_t scenarioCount, scenarioList, shared; };
    static constexpr Settings kFirstKinds[] = { { 644, 648, 0 }, { 656, 660, 20 }, { 668, 672, 40 }, { 680, 684, 60 } };  // 0 to 3
    static constexpr Settings kLaterKinds[] = { { 752, 756, 152 }, { 764, 768, 172 }, { 776, 780, 192 }, { 788, 792, 212 },  // 10 to 17
        { 800, 804, 232 }, { 812, 816, 252 }, { 824, 828, 272 }, { 836, 840, 292 } };
    constexpr uint32_t kAroundTheTeam = 4;

    // An empty description of this kind
    Call(ctx, base, memory_fill, influence, 0u, 72u);
    Store8(influence + 1, kind);
    Store16(influence + 2, 8);
    // Where it is: the object's place, or no place
    if (object != kNone)
        Call(ctx, base, object_get_world_matrix, object, influence + 16);
    else
        Call(ctx, base, memory_copy, influence + 16, kNumber1_2, 52u);

    // Things that lie in the level have functions of their own
    if (kind == 5)
        return Call(ctx, base, spawn_influence_from_area, object, influence);
    if (kind == 6)
        return Call(ctx, base, spawn_influence_from_weapon, object, influence);
    if (kind == 7)
        return Call(ctx, base, spawn_influence_from_vehicle, object, influence);
    if (kind == 8)
        return Call(ctx, base, spawn_influence_from_projectile, object, influence);
    if (kind == 9)
        return Call(ctx, base, spawn_influence_from_equipment, object, influence);

    const uint32_t scenario = Load32(kScenario);
    // This kind also has a size, which stands behind the shared settings. If there are none, it is 15
    if (kind == kAroundTheTeam)
    {
        const uint32_t constants = Call(ctx, base, multiplayer_globals_get_constants);
        const bool hasOwn = scenario != 0 && int32_t(Load32(scenario + 692)) > 0;
        const uint32_t settings = hasOwn ? Load32(scenario + 696) : constants != 0 ? constants + 80 : 0;
        StoreFloat(sizeOut, constants != 0 ? Real(constants + 100) : Real(kFifteen));
        return settings != 0 ? Call(ctx, base, spawn_influence_from_settings, settings, 0u, influence) : 0;
    }

    // All others: the level's own settings, or those that all levels share if it has none
    const Settings& where = kind < 4 ? kFirstKinds[kind] : kLaterKinds[kind >= 10 && kind <= 16 ? kind - 10 : 7];
    uint32_t settings = 0;
    if (scenario != 0 && int32_t(Load32(scenario + where.scenarioCount)) > 0)
        settings = Load32(scenario + where.scenarioList);
    else if (const uint32_t constants = Call(ctx, base, multiplayer_globals_get_constants); constants != 0)
        settings = constants + where.shared;
    return settings != 0 ? Call(ctx, base, spawn_influence_from_settings, settings, 0u, influence) : 0;
})

// Begins the file of a new film: opens it, and writes its beginning with the name, the kind of match, the version of the program, the
// level and the player.
//   In:  r3 film: what is kept about the film while it is recorded
//        r4 name: the name of the file
//        r5 options: how the match is set up
//        r6 user: who records it
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(8227E768, film_file_begin, {
    constexpr uint32_t kFilmFile = 11;                    // a kind of file
    constexpr uint32_t kVersion = 0x2E4F, kRelease = 5;   // 11855, and the kind of program: the one that is sold
    constexpr uint32_t kHeadSize = 0x10000, kOptionsSize = 0xF810, kLanguages = 12;
    // In what is kept about a film while it is recorded: 1 if it goes on, the beginning of the file, and what is known about writing it
    constexpr uint32_t kHead = 4, kBytesBefore = 65540, kBytes = 65544, kFile = 65552, kFileName = 65688;
    const uint32_t film = ctx.r3.u32, name = ctx.r4.u32, options = ctx.r5.u32, user = ctx.r6.u32;
    const uint32_t head = film + kHead;
    GuestFrame frame(ctx, base, 66304);
    const auto Close = [&] { Call(ctx, base, film_file_finish, film); };
    // Copies a text, so that it ends in any case
    const auto CopyText = [&](uint32_t to, uint32_t text, uint32_t size) {
        Call(ctx, base, csstrncpy, to, text, size);
        Store8(to + size - 1, 0);
    };
    const uint32_t wasOpened = Call(ctx, base, stream_open, film + kFile, name, 0u, 0u);
    if (!True(wasOpened))
    {
        Close();
        return wasOpened;
    }
    Call(ctx, base, file_reference_make, film + kFileName, name, 0u);

    // A title and a text that the player can read, from what was played, the names of the map and the rules, and how difficult it was
    const uint32_t facts = frame.Address(48), title = frame.Address(16), text = frame.Address(432);
    Call(ctx, base, stored_file_head_make_for_game, facts, user, kFilmFile, kData00A74, kData00A74, 0u);
    const uint32_t gameGroup = Call(ctx, base, stored_head_get_game_group, facts);
    const uint32_t mapName = gameGroup >= 1 ? options + 1176 : Call(ctx, base, levels_get_name_of_running, frame.Address(304), 64u);
    const uint32_t rulesName = options + 572, difficulty = Load32(facts + 232);
    Call(ctx, base, film_make_default_name, user, gameGroup, mapName, rulesName, difficulty, 0u, title);
    Call(ctx, base, film_make_default_description, user, gameGroup, mapName, rulesName, difficulty, text);

    // The beginning of the file: first a block that says what is stored here ..
    Call(ctx, base, memory_copy, head, Call(ctx, base, film_header_construct, frame.Address(688)), kHeadSize);
    Call(ctx, base, file_write_content_block, film + 52);
    Call(ctx, base, stored_file_head_make_for_game, film + 68, user, kFilmFile, title, text, 0u);
    CopyText(film + 18, kTextHalo3SavedFilm, 32);
    // .. then one about the program that has written it ..
    CopyText(film + 328, kEmptyText, 16);
    Store64(film + 344, uint64_t(1) << 32 | kVersion);
    CopyText(film + 352, kProgramVersion, 28);
    CopyText(film + 380, kEmptyText, 16);
    // .. and one with everything that is needed to play the film: the version, ..
    CopyText(film + 412, kProgramVersion, 32);
    Store32(film + 444, kRelease);
    Store32(film + 448, kVersion);
    Store32(film + 452, Load32(kProgramNumber));
    // .. the signature of the level (the film only plays with the same one), ..
    const uint32_t signature = film + 480, sizeAt = frame.Address(4), checksumAt = frame.Address(0);
    Store32(sizeAt, 0);
    Store32(checksumAt, 0);
    Store32(film + 476, 0);
    Call(ctx, base, memory_fill, signature, 0u, 60u);
    if (True(Call(ctx, base, kept_memory_get_level_checksum, sizeAt, checksumAt)))
    {
        const uint32_t size = std::min(Load32(sizeAt), 60u);
        Store32(film + 476, size);
        Call(ctx, base, memory_copy, signature, Load32(checksumAt), size);
    }
    // .. its language and its version, and whether that is known, ..
    const bool hasLevel = Load32(kScenario) != 0;
    const uint32_t language = hasLevel ? Load32(Load32(kGameGlobalsTag) + 172) : 0;
    const uint32_t version = hasLevel ? Load32(kLevelChecksum) : kNone;
    Store32(film + 456, language < kLanguages ? language : 0);
    Store32(film + 460, version);
    Store8(film + 464, version != kNone);
    // .. when it was recorded, how long it is (in ticks), ..
    Store32(film + 64180, Call(ctx, base, time_get_seconds, 0u));
    Store32(film + 64184, 0);
    // .. whether a game runs (and not a film), whether the state of the game is in it, whether it is a clip, and where the clip begins, ..
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool isRunning = game != 0 && (Load8(game) != 0 || Load8(game + 1) != 0);
    Store8(film + 540, isRunning && Load8(game + 20) != simulation::kClient);
    Store8(film + 541, 0);
    Store8(film + 542, 0);
    Store32(film + 64188, kNone);
    // .. the name of this session of the program, and how the match is set up
    CopyText(film + 548, Load8(kUploadsAreReady) != 0 ? kSessionName : kTextUNINITSESSIONID, 128);
    Call(ctx, base, memory_copy, film + 676, options, kOptionsSize);

    // Write all that at the beginning of the file
    Store32(film, 1);
    const uint32_t wasWritten = Call(ctx, base, film_write, film, head, kHeadSize);
    if (True(wasWritten))
    {
        Store32(film + kBytes, kHeadSize);
        Store32(film + kBytesBefore, kHeadSize);
    }
    else
        Close();
    return wasWritten;
})

// Writes the end of a film's file, fills up the last piece of 4,096 bytes, and corrects the beginning of the file: how long the film is.
//   In:  r3 film: what is kept about the film
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(8227EE38, film_file_write_end, {
    constexpr uint32_t kFilm = 11, kClip = 12;     // kinds of files
    constexpr uint32_t kEndSize = 17, kPieceSize = 4096, kHeadSize = 0x10000;
    // In what is kept about a film: the beginning of the file with a description of the film in it, and what is known about writing it
    constexpr uint32_t kHead = 4, kDescription = 252, kBytesBefore = 65540, kBytes = 65544, kTicks = 65548, kFile = 65552;
    constexpr uint32_t kHasFailed = 65964, kIsEnding = 65965;
    const uint32_t film = ctx.r3.u32, file = film + kFile;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const auto Write = [&](uint32_t from, uint32_t size) { return True(Call(ctx, base, film_write, film, from, size)); };
    const auto PlaceInFile = [&] { return Call(ctx, base, stream_get_place, file); };
    Store8(film + kIsEnding, 1);
    bool isGood = false;
    if (Load32(kFilesAreOff) != 1)
    {
        // The last piece {its name, its size, 1 and 1 (2 bytes each), where it is in the file, 0 (byte)}. It doesn't count for the size of the film
        const uint32_t end = frame.Address(16);
        Store32(end, 0x5F656F66);  // "_eof"
        Store32(end + 4, kEndSize);
        Store16(end + 8, 1);
        Store16(end + 10, 1);
        Store32(end + 12, PlaceInFile());
        Store8(end + 16, 0);
        const uint32_t size = Load32(film + kBytes);
        isGood = Write(end, kEndSize);
        Store32(film + kBytes, size);

        // Fill up with zeros
        const uint32_t fileSize = PlaceInFile(), missing = (0 - fileSize) % kPieceSize;
        const uint32_t zeros = frame.Address(8);
        Store32(zeros, 0);
        for (uint32_t i = 0; isGood && i < missing / 4; ++i)
            isGood = Write(zeros, 4);
        for (uint32_t i = 0; isGood && i < missing % 4; ++i)
            isGood = Write(zeros, 1);

        if (isGood && Load8(film + kHasFailed) == 0)
        {
            // How long is the film? If no game runs now, a step takes a 30th of a second
            const uint32_t ticks = Load32(film + kTicks), time = TlsSlot(ctx, kGameTime);
            const bool isRunning = time != 0 && Load8(time) != 0;
            const double seconds = Single(ToReal(ticks) * Real(isRunning ? time + 8 : kThirtieth));
            Store32(film + 64184, ticks);
            // Correct the description {what kind of file, .., +16 its size (8 bytes), .., +32 seconds, .., +40 the campaign, +44 the map}
            const uint32_t description = film + kDescription;
            Store32(description, Load8(film + 542) != 0 ? kClip : kFilm);
            Store64(description + 16, uint64_t(int64_t(int32_t(fileSize))));
            Store32(description + 32, ToWhole(seconds));
            Store32(description + 40, Load32(film + 708));
            Store32(description + 44, Load32(film + 1228));
            Store32(film + 65532, size - Load32(film + kBytesBefore) + 12);
            // Write the beginning again
            isGood = True(Call(ctx, base, film_head_is_valid, film, film + kHead, 0u)) && True(Call(ctx, base, stream_seek, file, 0u))
                && Write(film + kHead, kHeadSize);
        }
    }
    Store8(film + kIsEnding, 0);
    return isGood;
})

// Checks whether the beginning of a film's file makes sense.
//   In:  r4 head: the beginning of the file (64 KB)
//        r5 isOnlyLook: 1: the version isn't checked
//   Out: r3 = 1 or 0
H3_REPLACE_INT(8227F178, film_head_is_valid, {
    const uint32_t head = ctx.r4.u32, isOnlyLook = ctx.r5.u32;
    constexpr uint32_t kHeadSize = 0x10000, kLargestFile = 100 * 1024 * 1024;
    constexpr uint32_t kVersion = 440, kOptions = 672, kHasState = 537, kIsClip = 538, kTicks = 64180, kFirstTick = 64184, kSizeAfterHead = 65528;
    GuestFrame frame(ctx, base, 544);
    // The size of what follows
    const uint32_t size = Load32(head + kSizeAfterHead);
    if (int32_t(size) < 0 || size + kHeadSize > kLargestFile)
        return 0;
    // Only films of this version can be played (what the second number is isn't known)
    if (!True(isOnlyLook) && (Load32(head + kVersion) != 5 || Load32(head + 696) != 1))
        return 0;
    if (!True(Call(ctx, base, game_options_are_valid, head + kOptions)) || int32_t(Load32(head + kTicks)) <= 0)
        return 0;
    // A clip needs the state of the game at its beginning, and must know where that is
    if (Load8(head + kIsClip) != 0 && (Load8(head + kHasState) == 0 || int32_t(Load32(head + kFirstTick)) < 0))
        return 0;
    return 1;
})

// Takes out of the beginning of a film's file how the match was set up, which campaign it was and which level.
//   In:  r3 head: the beginning of the file (64 KB)
//        r4 options: gets how the match was set up
//        r5 campaign: gets the campaign
//        r6 map: gets the level
//        r7 areValidAt: gets whether the options make sense (byte), if this isn't 0
//   Out: r3 = 1 if it was found and the options make sense, else 0
// (name unconfirmed)
H3_REPLACE_INT(8227F2B0, film_head_get_options, {
    constexpr uint32_t kHeadSize = 0x10000, kFilmHead = 0x666C6D68, kVersion = 10;  // the piece that is looked for is called "flmh"
    // In that piece: how the match was set up, the campaign, the level
    constexpr uint32_t kOptions = 268, kOptionsSize = 0xF810, kCampaign = 63776, kMap = 63780;
    const uint32_t head = ctx.r3.u32, options = ctx.r4.u32, campaign = ctx.r5.u32, map = ctx.r6.u32, areValidAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    // What is told about each piece of the file: a mark (1 at the end of the file), how large it is, where its data is
    const uint32_t mark = frame.Address(16), size = frame.Address(20), dataAt = frame.Address(24);
    Store32(size, 0);
    if (!True(Call(ctx, base, file_read_header_block, head, kHeadSize, mark, size)) || int32_t(Load32(size)) <= 0)
        return 0;
    // The first piece says which one of the two orders the bytes have. 1 is the one of a PC
    const uint32_t order = Load8(mark);
    Store32(dataAt, 0);
    Store8(mark, 0);

    // Look through the others for the one with the wanted name
    uint32_t piece = head + Load32(size), data = 0;
    while (true)
    {
        Store32(frame.Address(4), 0);      // the ninth argument
        Store32(frame.Address(12), mark);  // the tenth
        if (!True(Call(ctx, base, file_read_block, piece, head + kHeadSize - piece, order, kFilmHead, kVersion, size, dataAt, 0u))
            || Load8(mark) != 0 || int32_t(Load32(size)) <= 0)
            return 0;
        data = Load32(dataAt);
        if (order == 0 && data != 0)
            break;
        piece += Load32(size);
    }

    // Copy the options, and make them fit to this console
    Call(ctx, base, memory_copy, options, data + kOptions, kOptionsSize);
    Call(ctx, base, game_options_make_map_valid, options);
    const uint32_t areValid = True(Call(ctx, base, game_options_are_valid, options)) ? 1 : 0;
    Store32(campaign, Load32(data + kCampaign));
    Store32(map, Load32(data + kMap));
    if (areValidAt != 0)
        Store8(areValidAt, areValid);
    return areValid;
})

// Plays a film from another place on: loads the state of the whole game that was kept there, and goes on reading the film from there.
//   In:  r3 which: which of the places that were kept
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(8227F938, film_jump_to, {
    constexpr uint32_t kPlaces = 16, kPlaceSize = 24;                    // so many places can be kept
    constexpr uint32_t kHeadSize = 0x10000, kMemorySize = 0x7E0000;      // of a state: what says which one it is, and the game's memory
    constexpr uint32_t kFilmsAreOff = 1, kCantJump = 12;
    // A place {where in the film, the tick, where in the file with the states, the step of the match, a code of the state, +20 (byte) is
    // important, +21 (byte) a mark, .., +23 (byte) is used}
    const uint32_t place = kFilmStateList + ctx.r3.u32 * kPlaceSize, which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 65648);
    const uint32_t countAt = frame.Address(0), head = frame.Address(16);
    const uint32_t stateFile = Call(ctx, base, downloaded_file_get);
    const auto GoTo = [&](uint32_t file, uint32_t where) { return True(Call(ctx, base, stream_seek, file, where)); };
    const auto Read = [&](uint32_t to, uint32_t size) {
        Store32(countAt, 0);
        Call(ctx, base, stream_read, stateFile, to, size, countAt);
    };

    const uint32_t suspends = Load32(kFilmBuffersHolds) - 1;
    Store32(kFilmBuffersHolds, suspends);
    if (suspends == 0)
        Store32(kFilmBuffersLess, 0);
    // Stop everything else meanwhile
    Call(ctx, base, main_suspend_count_change, 1u);

    // Set the film's own file to the place that belongs to the state
    const auto GoToFilmPlace = [&] {
        const uint32_t tick = Load32(place + 4), filmPlace = Load32(place);
        Exchange(base, kFilmTick, tick);
        if (!True(Call(ctx, base, game_is_playback_not_3)))
            return true;  // no film is played
        if (!GoTo(kFilmStream, filmPlace))
            return false;
        Store32(kFilmFileTick, tick);
        return true;
    };

    // Loads the state of the game
    const auto LoadState = [&] {
        // First the 64 KB that say what state it is. Does it make sense, and does it belong to this game?
        Read(head, kHeadSize);
        if (Load32(countAt) != kHeadSize)
            return false;
        const uint32_t rules = head + 856, map = head + 1472, levelIsOtherAt = frame.Address(4);
        Store8(levelIsOtherAt, 0);
        Call(ctx, base, rules_make_valid, rules);
        if (!True(Call(ctx, base, map_variant_is_valid, map)))
            Call(ctx, base, map_variant_begin, map, Load32(map + 256));
        if (!True(Call(ctx, base, saved_game_prepare, head, 1u, 0u, levelIsOtherAt))
            || !True(Call(ctx, base, saved_game_matches, Load32(kGameStateHeader), head)))
            return false;

        // It fits: load the whole memory of the game (about 8 MB). The parts of the game get ready for it before
        Store32(countAt, 0);
        const uint32_t memory = Load32(kGameMemory);
        Call(ctx, base, game_memory_before_loading, 0u);
        Call(ctx, base, stream_read, stateFile, memory, kMemorySize, countAt);
        bool isLoaded = false;
        if (True(Call(ctx, base, saved_game_check_code, 0u, 1u)))
        {
            Call(ctx, base, film_jump_has_ended, which, Load32(place + 12), memory, kMemorySize);
            // Has everything arrived? Four numbers out of the memory must give the code that was noted. Else the game ends
            uint32_t code = kNone;
            for (const uint32_t at : {0u, 0x1F8000u, 0x3F0000u, kMemorySize - 4})
                code = Call(ctx, base, data_get_hash, code, memory + at, 4u);
            isLoaded = Load32(countAt) == kMemorySize && code == Load32(place + 16);
            if (!isLoaded)
                Call(ctx, base, game_stop_for_bad_disc);
        }
        // All parts of the game fit themselves to what was loaded
        Call(ctx, base, delayed_work_run_all);
        Call(ctx, base, game_state_loaded_tell_all, 0u);
        return isLoaded;
    };

    // Can the file with the states still be used {.., +104 what is done with it, +108 how far that is, .., +116, +120 how many pieces, ..}?
    const auto FileWorks = [&] {
        const auto AreFilmsOn = [&] { return Load32(kFilesAreOff) != kFilmsAreOff; };
        if (!AreFilmsOn() || (!True(Call(ctx, base, stream_can_be_read, stateFile))
            && !True(Call(ctx, base, stream_can_be_written, stateFile))) || !AreFilmsOn()) return false;
        const uint32_t work = Load32(stateFile + 104);
        if (work <= 1)
            return work == 0;
        if (Load32(stateFile + 108) != 1)
        {
            // Wait until all pieces of the file have arrived
            Call(ctx, base, stream_finish_pieces, stateFile);
            const uint32_t pieces = Load32(stateFile + 120);
            Store32(stateFile + 128, 0);
            Store32(stateFile + 116, pieces);
            Store32(stateFile + 108, 1);
        }
        return true;
    };

    // Goes on from the new place
    const auto GoOn = [&]() -> uint32_t {
        const uint32_t isFilm = Call(ctx, base, game_is_playback_not_3);
        // The game goes on counting its steps from there
        const uint32_t step = Load32(place + 12), world = Load32(kSimulationWorld);
        if (Load8(world + 36) != 0)
        {
            Store8(world + 36, 0);
            Call(ctx, base, simulation_set_next_step, world, step, isFilm);
        }
        else
            Store32(world + 40, step);
        if (!True(isFilm))
            return 1;
        // Read the film's next ticks in advance
        const uint32_t ticks = Load32(vars::kFilmFile) == 0 ? Load32(kFilmLastTick) - Load32(kFilmFileTick) : 0;
        Store32(countAt, 0);
        return True(Call(ctx, base, saved_film_read_ticks, ticks, countAt));
    };

    const bool isGood = GoToFilmPlace() && GoTo(stateFile, Load32(place + 8)) && LoadState() && FileWorks() && GoTo(stateFile, Load32(place + 8))
        && GoOn() != 0;
    if (isGood)
    {
        // If this place isn't marked: forget all marked ones, but the important ones only lose the mark (I am not sure what it means)
        if (Load8(place + 21) == 0)
            for (uint32_t i = 0; i < kPlaces; ++i)
            {
                const uint32_t other = kFilmStateList + i * kPlaceSize;
                if (Load8(other + 23) == 0 || Load8(other + 21) == 0)
                    continue;
                if (Load8(other + 20) != 0)
                {
                    Store8(other + 21, 0);
                    continue;
                }
                for (uint32_t at = 0; at < kPlaceSize; at += 4)
                    Store32(other + at, 0);
                Store32(other, kNone);
                Store32(other + 8, kNone);
                Store32(other + 12, kNone);
            }
        // Note the time, so that the picture doesn't jump
        Store8(kFilmStateWasLoaded, 1);
        Store32(kFilmJumpTime, Call(ctx, base, system_milliseconds));
    }
    else if (Load8(kFilmHasProblem) == 0)
    {
        Store8(kFilmHasProblem, 1);
        Store32(kFilmProblem, kCantJump);
    }
    Call(ctx, base, main_suspend_count_change, 0u);
    return isGood;
})

// Forgets the clip that was being cut out of a film.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82281610, film_clip_forget, {
    GuestFrame frame(ctx, base, 16);
    // What is known about it, where it begins and ends, and whose it is
    Call(ctx, base, memory_fill, kClipHead, 0u, 512u);
    Store32(kClipBegin, kNone);
    Store32(kClipEnd, kNone);
    Store32(kClipController, kNone);
    Store32(kClipUnknown, kNone);
    Store32(kClipUnknown + 4, kNone);
    // Other threads must see these two at once
    for (uint32_t i = 8; i < 16; i += 4)
    {
        Barrier();
        Exchange(base, kClipUnknown + i, 0u);
    }
    // Nothing is done with it any more, and it has no name
    Store32(kClipState, 0);
    Store16(kClipName, 0);
    Call(ctx, base, film_clip_close_page);
    return Call(ctx, base, film_clip_end_task);
})

// For a film: finds the player who should be followed at first. That is the user of this console, or else a player who sat at the console on which
// the film was made.
//   In:  r3 which part of the screen; r4 where to put the player; r5 only handed on
//   Out: r3 (bool) it is one of those two; if not, the player in r4 is just any player, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82282500, film_find_player_of_user, {
    constexpr uint32_t kUserSize = 2512, kConsoleOfFilm = 0xE595;  // 6 bytes: the number of the console
    const uint32_t view = ctx.r3.u32, playerTo = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t number = frame.Address(8);
    const auto Answer = [&](uint32_t player, uint32_t isFound) {
        Store32(playerTo, player);
        return isFound;
    };

    // Is there a player for this part of the screen already?
    const uint32_t wanted = view != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (view + 46) * 4) : kNone;
    if (True(Call(ctx, base, player_is_on_this_console, wanted)))
        return Answer(wanted, 1);

    const auto ForEachPlayer = [&](auto&& look) {
        const uint32_t iterator = frame.Address(16);  // {the player's data, players, handle, index}
        Store32(iterator + 12, kNone);
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, TlsSlot(ctx, kPlayers));
        const auto Next = [&] {
            Store32(iterator, Call(ctx, base, data_iterator_next, iterator + 4));
            return Load32(iterator) != 0;
        };
        while (Next())
            look(Load32(iterator + 8));
    };
    const auto SatAtConsoleOfFilm = [&](uint32_t player) {
        return CompareBytes(TlsElement(ctx, kPlayers, player, 880) + 20, TlsSlot(ctx, kGame) + kConsoleOfFilm, 6) == 0;
    };
    uint32_t found = kNone, isFound = 0;

    // Who is signed in here? Look for a player with this user's number who sat at that console
    const uint32_t user = Call(ctx, base, signed_in_user_find, view);
    if (user != kNone)
        Call(ctx, base, controller_get_account_number, kConsoleUsers + user * kUserSize, number);
    if (user != kNone && Load64(number) != 0)
    {
        ForEachPlayer([&](uint32_t player) {
            if (SatAtConsoleOfFilm(player) && CompareBytes(TlsElement(ctx, kPlayers, player, 880) + 8, number, 8) == 0)
            {
                found = player;
                isFound = 1;
            }
        });
    }
    if (isFound)
        return Answer(found, 1);

    // Nobody: take someone of that console, the first one for the first part of the screen, the second for the second ..
    int32_t taken = 0;
    const auto TakeOne = [&](uint32_t player) {
        if (found != kNone && taken > int32_t(view))
            return;
        found = player;
        ++taken;
    };
    ForEachPlayer([&](uint32_t player) {
        if (SatAtConsoleOfFilm(player))
            TakeOne(player);
    });
    if (found != kNone)
        return Answer(found, 1);

    // Still nobody: take any player, in the same way
    ForEachPlayer(TakeOne);
    return Answer(found, 0);
})
