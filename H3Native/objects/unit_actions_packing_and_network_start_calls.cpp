// What characters begin to do (jumping, throwing grenades, taking cover), the library that packs data, the start of the network, uploads
// of files, and what is told to the other consoles about weapons.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/random_seeds.h"
#include "cseries/vectors.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/menu_names.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/speech_names.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208F688, network_get_own_address);
H3_GAME_FUNCTION(8208FFC0, network_settings_get);
H3_GAME_FUNCTION(820905C8, game_state_is_4_or_5);
H3_GAME_FUNCTION(82096B40, any_controller_present);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A3EA0, status_line_print);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820DC250, record36_initialize);
H3_GAME_FUNCTION(820DC840, object_write_down_animation);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820DD5B0, motor_action_may_begin);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820E34F0, object_place_body);
H3_GAME_FUNCTION(820E9A90, character_get_vitality_properties);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821077C0, object_stays_in_level);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8219A738, csnzappendf);
H3_GAME_FUNCTION(8219E068, point_pack);
H3_GAME_FUNCTION(821ADBF8, file_open);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AED20, file_reference_get_path);
H3_GAME_FUNCTION(821B6400, thread_start);
H3_GAME_FUNCTION(821B8CA0, game_set_simulation_kind);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(8220E6A0, shared_places_add);
H3_GAME_FUNCTION(8220E770, system_task_cancel);
H3_GAME_FUNCTION(822113D0, text_append_print_1024);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(822859E8, shared_heap_allocate);
H3_GAME_FUNCTION(82285D30, memory_pool_initialize);
H3_GAME_FUNCTION(822FB898, animation_channel_get_primary_keyframe_time);
H3_GAME_FUNCTION(822FB998, animation_channel_get_duration);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(8231CAC0, object_parts_end_drawing);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(8232DBB8, unit_fade_reduce);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82340B20, object_throw);
H3_GAME_FUNCTION(8234B050, weapon_stop_all);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82356528, unit_begin_animation_at);
H3_GAME_FUNCTION(82356738, unit_begin_body_movement);
H3_GAME_FUNCTION(82358270, unit_begin_task);
H3_GAME_FUNCTION(8236D508, unit_state_change);
H3_GAME_FUNCTION(8237E5B0, unit_weapon_in_hand_is_overheated);
H3_GAME_FUNCTION(8237E638, unit_play_weapon_effect);
H3_GAME_FUNCTION(8237FCC8, unit_put_grenade_in_hand);
H3_GAME_FUNCTION(8237FE68, unit_let_grenade_fly);  // action_grenade_interrupted_helper
H3_GAME_FUNCTION(823975B8, deflate_pack_all);
H3_GAME_FUNCTION(823997F0, deflate_begin_block);
H3_GAME_FUNCTION(82399868, deflate_heap_move_down);
H3_GAME_FUNCTION(82399958, deflate_make_code_lengths);
H3_GAME_FUNCTION(82399BB0, deflate_make_tree);
H3_GAME_FUNCTION(8239A548, deflate_make_length_tree);
H3_GAME_FUNCTION(8239A648, deflate_write_trees);
H3_GAME_FUNCTION(8239A8E8, deflate_write_stored_block);
H3_GAME_FUNCTION(8239AF48, deflate_write_block);
H3_GAME_FUNCTION(8239B440, deflate_end_byte);
H3_GAME_FUNCTION(8239B650, inflate_blocks_reset);
H3_GAME_FUNCTION(8239E9C8, session_by_id_search_start);
H3_GAME_FUNCTION(8239F1C8, menu_may_open);
H3_GAME_FUNCTION(8239F458, simulation_entities_initialize_for_new_map);
H3_GAME_FUNCTION(8239F5B0, simulation_entities_dispose_from_old_map);
H3_GAME_FUNCTION(823A0E00, network_get_local_address);
H3_GAME_FUNCTION(823A1298, random_bytes_make);
H3_GAME_FUNCTION(823A1398, network_address_get_text);
H3_GAME_FUNCTION(823A1BF8, life_cycle_initialize);
H3_GAME_FUNCTION(823A2890, network_leave_all_sessions);
H3_GAME_FUNCTION(823A3610, server_connections_clear);
H3_GAME_FUNCTION(823A3668, servers_reset);
H3_GAME_FUNCTION(823A3A10, title_server_get_address);
H3_GAME_FUNCTION(823A46E8, networking_dispose);
H3_GAME_FUNCTION(823A5518, network_settings_set_defaults);
H3_GAME_FUNCTION(823A68F8, network_settings_set_usual_numbers);
H3_GAME_FUNCTION(823A6AC8, network_settings_set_usual_limits);
H3_GAME_FUNCTION(823A82E8, network_get_address_texts);
H3_GAME_FUNCTION(823A8400, system_name_make);
H3_GAME_FUNCTION(823A84E0, upload_send_one);
H3_GAME_FUNCTION(823A8620, upload_make_headers);
H3_GAME_FUNCTION(823A8980, upload_send_file);
H3_GAME_FUNCTION(823A8B70, upload_find_checksum);
H3_GAME_FUNCTION(823A9150, run_name_make);
H3_GAME_FUNCTION(823A9298, text_print_16);
H3_GAME_FUNCTION(823A9300, text_print_32);
H3_GAME_FUNCTION(823A9368, text_append_64);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(823ABB70, network_tell_grenade_begin);
H3_GAME_FUNCTION(823AC360, network_ask_grenade_throw);
H3_GAME_FUNCTION(823AD5A0, file_read_block);
H3_GAME_FUNCTION(823AEE70, level_get_box);
H3_GAME_FUNCTION(823AF0D0, table384_new);
H3_GAME_FUNCTION(823B67A0, network_memory_allocate);
H3_GAME_FUNCTION(823BEF68, session_slots_clear);
H3_GAME_FUNCTION(823BF128, simulation_slots_begin);
H3_GAME_FUNCTION(823BFB50, session_stop);
H3_GAME_FUNCTION(823C0148, voice_initialize);
H3_GAME_FUNCTION(823C3070, wanted_file_construct);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(823C41A0, http_stream_set_file);
H3_GAME_FUNCTION(823CC920, session_construct_with_members);
H3_GAME_FUNCTION(823D1EC8, shared_thing_make_for_entry);
H3_GAME_FUNCTION(823D1FB0, shared_object_note_change);
H3_GAME_FUNCTION(823D2050, shared_thing_tell_change);
H3_GAME_FUNCTION(823D2510, friends_search_destroy);
H3_GAME_FUNCTION(823D2828, session_searches_initialize);
H3_GAME_FUNCTION(823D5030, session_update_console_choice);
H3_GAME_FUNCTION(823D8DC0, connections_construct);
H3_GAME_FUNCTION(823DCFD0, network_send_speed_update);
H3_GAME_FUNCTION(823EDC18, server_connections_reset);
H3_GAME_FUNCTION(823EDF20, network_ports_open);
H3_GAME_FUNCTION(823EF138, network_message_types_register_out_of_band);
H3_GAME_FUNCTION(823EF610, network_message_types_register_connect);
H3_GAME_FUNCTION(823F0968, network_message_types_register_session_protocol);
H3_GAME_FUNCTION(823F2C70, network_message_types_register_session_membership);
H3_GAME_FUNCTION(823F3D70, network_message_types_register_simulation_synchronous);
H3_GAME_FUNCTION(823F5958, session_parameter_types_register);
H3_GAME_FUNCTION(82400B98, user_files_initialize);
H3_GAME_FUNCTION(82403068, found_games_construct);
H3_GAME_FUNCTION(824043A8, web_requests_reset);
H3_GAME_FUNCTION(82404620, file_manifest_request);
H3_GAME_FUNCTION(82404800, web_cache_initialize);
H3_GAME_FUNCTION(82408128, stats_tasks_initialize);
H3_GAME_FUNCTION(82409838, shared_object_set_up);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8243C8B0, rate_counter_initialize);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824834A0, progress_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(82498D20, pause_menu_close_for_script);
H3_GAME_FUNCTION(82499030, pause_menu_open_files_of_player);
H3_GAME_FUNCTION(82518ED8, character_get_morph_properties);
H3_GAME_FUNCTION(825277C8, swarm_spawner_new);
H3_GAME_FUNCTION(825281E0, swarm_target_end);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
H3_GAME_FUNCTION(8259E540, Sleep);
H3_GAME_FUNCTION(8259FEC0, XEnableGuestSignin);
H3_GAME_FUNCTION(825A01A8, XUserGetName);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);  // the console's own
PPC_EXTERN_FUNC(__imp__XCustomGetCurrentGamercard);  // the console's own
PPC_EXTERN_FUNC(__imp__XCustomGetLastActionPressEx);  // the console's own

namespace
{
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
    using namespace h3::native::cseries::whole_numbers;
    namespace vars = h3::native::vars;  // this file has its own kOwnAddress, so the names that it needs are taken one by one
    using vars::kActiveParts, vars::kAfterMatchLimit, vars::kAfterMatchLimitGuest, vars::kAnswerPause, vars::kAskingUser,
        vars::kBetrayalsUntilBoot, vars::kChannelSettings, vars::kChannelSpreadLeast, vars::kChannelSpreadLeastOther, vars::kChannelSpreadShift,
        vars::kChannelSpreadTimes, vars::kChannelSpreadTimesOther, vars::kChannelWaitLeast, vars::kChannelWaitLeastOther, vars::kClockIsHeld,
        vars::kConnectionSettings, vars::kConnectionWarningSeconds, vars::kConsoleUsers, vars::kControllerUsers, vars::kCrashReportsAreShown,
        vars::kDropLimit, vars::kDropRepeat, vars::kElectionLimit, vars::kElectionRepeat, vars::kEndOfMatchSeconds, vars::kEventKindEquipment,
        vars::kFirstRoundTrip, vars::kGameDetailsState, vars::kGameGlobalsTag, vars::kTestHasNoCustomGames, vars::kGamercardIsShown,
        vars::kGatheringMessageTime, vars::kHeldTime, vars::kHistoryRequest, vars::kHistoryUser, vars::kHostBandwidthStep,
        vars::kHostGoodBandwidth, vars::kHostGoodRate, vars::kHostLeastBandwidth, vars::kHostLeastRate, vars::kHostMustBeOpen,
        vars::kInviteTask, vars::kInviteTaskAnswer, vars::kInviteTaskCount, vars::kInviteTaskKind, vars::kInviteTaskNumber,
        vars::kInviteTaskPlace, vars::kInviteTaskState, vars::kJoinWaitLimit, vars::kJoiningLimit, vars::kJoiningLimitOther, vars::kLeaveRepeat,
        vars::kLevelChecksum, vars::kLifeCycleState, vars::kMostPlayersForFilm, vars::kMostPlayersForEditor, vars::kMostPlayersForCampaign,
        vars::kLocalSearch, vars::kLocalSearchMessages, vars::kMapKinds, vars::kMatchesForLevel, vars::kMeasureSpeed, vars::kMeasureTries,
        vars::kMessageTask, vars::kMessageTaskKind, vars::kMessageTaskMark, vars::kMessageTaskNumber, vars::kMessageTaskOwner,
        vars::kMessageTaskState, vars::kMessageTaskText, vars::kMessageTaskUser, vars::kMostPlayersOfConsole, vars::kNearbyWhere,
        vars::kNetworkCanBeUsed, vars::kNetworkConnections, vars::kNetworkHasBegun, vars::kNetworkIsReady, vars::kNetworkLinks,
        vars::kNetworkMessageGates, vars::kNetworkMessageHandler, vars::kNetworkMessageTypes, vars::kNetworkObservers, vars::kNetworkPartCount,
        vars::kNetworkPartValues, vars::kNetworkQuality, vars::kNetworkResetFunctions, vars::kNetworkSaves, vars::kNetworkSavesKind,
        vars::kNetworkSavesKindSecond, vars::kNetworkSavesPlaylist, vars::kNetworkSavesUsers, vars::kNetworkSavesVersion,
        vars::kNetworkSavesVersionSecond, vars::kNetworkSessions, vars::kNetworkSettings, vars::kNetworkSpareMemory, vars::kNetworkSpeed,
        vars::kNetworkSpeedCounts, vars::kNetworkSpeedHistory, vars::kNetworkSpeedIsKnown, vars::kNetworkSpeedIsNoted,
        vars::kNetworkSpeedSettings, vars::kNetworkStartFunctions, vars::kNetworkStopFunctions, vars::kNetworkValueTypes, vars::kOnlineCache,
        vars::kOwnReports, vars::kOwnUserTeam, vars::kParameterTypes, vars::kPartyResultsLimit, vars::kPartyResultsTime, vars::kPreparingLimit,
        vars::kProgramTitle, vars::kQualityDelayPoints, vars::kQualityLeastConsoles, vars::kQualityLeastConsolesOther,
        vars::kQualityLeastRating, vars::kQualityLeastRatingOther, vars::kQualityNetworkPoints, vars::kQualityRestPercent,
        vars::kQualityStepFirst, vars::kQualityStepSecond, vars::kQualityWeights, vars::kRankExperience, vars::kRankLevel, vars::kRecordRequest,
        vars::kRegisteredSeconds, vars::kRegisteringSeconds, vars::kReportAddress, vars::kReportListener, vars::kReportNextTry,
        vars::kReportPackedSize, vars::kReportPause, vars::kReportPlaylist, vars::kReportProblem, vars::kReportServer, vars::kReportStep,
        vars::kReportTries, vars::kReportsAreAllowed, vars::kReportsAreOff, vars::kReportsAreWanted, vars::kRequestWaitLimit,
        vars::kResultsLeadToLobby, vars::kResultsSeconds, vars::kScenario, vars::kSearchEnoughGames, vars::kSearchFailurePause,
        vars::kSearchFirstSlowest, vars::kSearchFirstSkillTo, vars::kSearchLastSlowest, vars::kSearchSecondSlowest, vars::kSearchLeastTime,
            vars::kSearchLevelFrom,
        vars::kSearchMostAsked, vars::kSearchQuietTime, vars::kSearchRoundPause, vars::kSearchSeconds, vars::kSearchShortestRound,
        vars::kSearchSkillFrom, vars::kSearchSkillTo, vars::kSearchSkillWidest, vars::kSearchThirdSteps, vars::kServerIsWanted,
        vars::kServerQueue, vars::kServerQueueState, vars::kServiceIdleTime, vars::kSessionName, vars::kSessionSetting50,
        vars::kSessionSetting54, vars::kSessionSetting58, vars::kSigningKeys, vars::kSimulationIsConnected, vars::kSimulationIsStopped,
        vars::kSimulationLostEvents, vars::kSimulationWatcher, vars::kSimulationWorld, vars::kSpeedDivisor, vars::kSpeedIsLimited,
        vars::kSpeedLeastPercent, vars::kStatisticsAreReady, vars::kStatisticsForSecond, vars::kStatisticsForThird, vars::kStatisticsRequest,
        vars::kSystemName, vars::kTalkLongestSeconds, vars::kTalkOpenSeconds, vars::kThreadsMustEnd, vars::kTransportIsOpen,
        vars::kUpdateQuietTime, vars::kUpdateRepeat, vars::kUploads, vars::kUploadsAreReady, vars::kTestVersionAllows, vars::kWebCache;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::atomics;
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
    constexpr uint32_t kPackingLevels = 0x82028478;  // how thorough the packing is, 12 bytes for each level
    constexpr uint32_t kPackingLevels2 = 0x8202847A;
    constexpr uint32_t kPackingLevels3 = 0x8202847C;
    constexpr uint32_t kPackingLevels4 = 0x8202847E;
    constexpr uint32_t kBaseFunctions = 0x8203E204;
    constexpr uint32_t kSharedPlaceFunctions = 0x82044154;
    constexpr uint32_t kLengthTree = 0x8273BB28;
    constexpr uint32_t kDistanceTree = 0x8273BB3C;
    constexpr uint32_t kCodeTree = 0x8273BB50;
    constexpr uint32_t kPackedReport = 0x827A25FC;
    constexpr uint32_t kOwnAddress = 0x827FC390;
    constexpr uint32_t kFirstServerPort = 0x82809CD8;  // the first port at which the servers of the game are asked
    constexpr uint32_t kLockCount = 0x82949EEC;
    constexpr uint32_t kLock = 0x82949EF0;
    constexpr uint32_t kIsShownTold = 0x82F0C648;
    constexpr uint32_t kWantedPlace = 0x82F112F0;
    constexpr uint32_t kNetworkFlags = 0x82F1ACD0;
    constexpr uint32_t kProgramBuild = 0x82F24A90;
    constexpr uint32_t kFlashVersion = 0x82F24BF0;
    constexpr uint32_t kUploadFolder = 0x82F24CF0;
    constexpr uint32_t kUploadHeaders = 0x82F24DF4;
    constexpr uint32_t kUploadTries = 0x82F26C28;
    constexpr uint32_t kUploadNow = 0x82F26C2C;
    constexpr uint32_t kSessionIdText = 0x8319AFB4;
}

// A character that the Flood has taken begins to let small ones out of its body, unless there are two such groups already.
//   In:  r3 unit
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237CD60, action_infection_spew_begin, {
    constexpr uint32_t k10 = 0x82022850, k15 = 0x82022BBC, k2_5 = 0x82022C0C, k0_1 = 0x82022DBC, k1_5 = 0x82026484,
        kMinus0_7853982 = 0x82029240, k0_7853982 = 0x82029244, k0_2 = 0x8203385C, k6 = 0x820397E4;
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t unitData = Data(ctx, unit);
    const uint32_t actorNumber = Load32(unitData + 364);
    if (actorNumber == kNone)
        return 0;
    const uint32_t morphProperties = Call(ctx, base, character_get_morph_properties, Load32(Actor(ctx, actorNumber) + 92));
    if (morphProperties == 0)
        return 0;
    // +156 which small ones come out, +164 the name of the place on the body
    const uint32_t swarmTag = Load32(morphProperties + 156);
    if (swarmTag == kNone)
        return 0;
    uint32_t groupCount = 0;
    // How many groups of this kind are there now?
    for (uint32_t groupNumber = 0; groupNumber < 5; ++groupNumber)
    {
        uint32_t countNow = groupCount;
        const uint32_t groupOffset = groupNumber * 120;
        const uint32_t group = groupOffset + TlsSlot(ctx, tls::kSwarmSpawners);
        if (Short(group + 4) > 0 && Load32(group + 12) == swarmTag)
            countNow = Signed16(groupCount + 1);
        groupCount = countNow;
    }
    // How the small ones come out: where, how fast, how many
    if (int16_t(groupCount) >= 2 || Load32(TagData(swarmTag) + 48) == kNone)
        return 0;
    const uint32_t markerName = Load32(morphProperties + 164);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(16), swarmTag);
    Store32(frame.Address(20), unit);
    Store32(frame.Address(24), markerName);
    Store16(frame.Address(32), kNone);
    StoreFloat(frame.Address(68), Real(k0_1));
    const uint32_t gameTime = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double half = Real(kHalf);
    const double ten = Real(k10);
    StoreFloat(frame.Address(72), half);
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(gameTime))));
    Store32(frame.Address(0), ToWhole(Single(ToReal(gameTime) * ten + half)));
    Store16(frame.Address(34), Load32(frame.Address(0)));
    if (markerName == 0)
        Store32(frame.Address(24), 157);
    else
    {
        // The place on the body; the usual one if it isn't there
        const uint32_t markerCount = Call(ctx, base, object_markers_get, unit, markerName, frame.Address(144), 1u, 0u);
        if (int16_t(markerCount) == 0)
            Store32(frame.Address(24), 157);
    }
    StoreFloat(frame.Address(52), Real(k1_5));
    StoreFloat(frame.Address(56), Real(k2_5));
    const double downAngle = Real(kMinus0_7853982);
    StoreFloat(frame.Address(36), downAngle);
    StoreFloat(frame.Address(44), downAngle);
    StoreFloat(frame.Address(48), Real(kZero));
    StoreFloat(frame.Address(60), Real(k6));
    const double fifteen = Real(k15);
    StoreFloat(frame.Address(40), Real(k0_7853982));
    StoreFloat(frame.Address(64), fifteen);
    // The group itself
    const uint32_t spawner = Call(ctx, base, swarm_spawner_new, frame.Address(16));
    if (int16_t(spawner) == -1)
        return 0;
    const double duration = Real(k0_2);
    Store32(SignedShort(unitData + 362) + unitData + 100, Signed16(spawner));
    StoreFloat(frame.Address(100), duration);
    Store8(frame.Address(81), 0);
    Store8(frame.Address(105), 0);
    Store8(frame.Address(104), 0);
    Store32(frame.Address(88), actions::kInfectionSpew);
    Store32(frame.Address(84), motor_tasks::kBipedAnimation);
    // Task 35 "biped_animation" (+4) with action 52 "infection_spew" (+8); 602 is the name of the animation, "infection_spew"
    Store32(frame.Address(96), 602);
    Store32(frame.Address(92), 602);
    Store8(frame.Address(80), 1);
    // May the character do it? If not, the group goes away again
    const uint32_t asked = Call(ctx, base, motor_submit_task, unit, frame.Address(80));
    const uint32_t notAllowed = asked - 2;
    if (notAllowed != 0)
        Call(ctx, base, swarm_target_end, spawner);
    return (notAllowed == 0 ? 1u : 0u);
})

// A character has stood up again after its death: a form of the Flood may not change its shape within the next three seconds.
//   In:  r3 unit
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8237D298, action_resurrect_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t kThree = 0x820242D4;  // 3
    constexpr uint32_t kChangingKinds = 1u << 20 | 1u << 21 | 1u << 22;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t actorNumber = Load32(Data(ctx, unit) + 364);
    // Only for a character with a mind of its own that is one of the three "pure forms" of the Flood
    if (actorNumber == kNone)
        return ctx.r3.u32;
    const uint32_t actor = Actor(ctx, actorNumber);
    if ((ShiftBit(SignedShort(actor + 4)) & kChangingKinds) == 0)
        return ctx.r3.u32;
    // Three seconds, in ticks
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    Store16(actor + 1156, ToWhole(Single(ticksPerSecond * Real(kThree) + Real(kHalf))));
    // It isn't turning into another form
    Store16(actor + 1168, kNone);
    Store16(actor + 1170, kNone);
    Store8(actor + 1165, 0);
    Store8(actor + 1166, 0);
    return frame.Address(0);
})

// A character jumps, if it may.
//   In:  r3 unit
//        r4 request: +4 whether there is a direction, +8 the direction, +16 the kind of jump
//   Out: r3 = 1 if it jumps
H3_REPLACE_INT(8237D488, action_jump_begin, {
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t hasDirection = Load8(request + 4);
    Store8(frame.Address(1), 0);
    const uint32_t directionAt = hasDirection == 0 ? 0 : request + 8;
    const uint32_t kindOfJump = Load8(request + 16);
    // Task 1 "biped_ground_jump" (+4) with action 31 "jump" (+8). +1 is "at once"
    Store32(frame.Address(8), actions::kJump);
    Store32(frame.Address(4), motor_tasks::kBipedGroundJump);
    // With a direction
    if (directionAt != 0)
    {
        // Two numbers of 4 bytes
        const uint64_t direction = Load64(directionAt);
        Store8(frame.Address(13), 1);
        Store64(frame.Address(16), direction);
        Store8(frame.Address(12), kindOfJump);
        Store8(frame.Address(0), 1);
        const uint32_t isAllowed = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
        return (isAllowed != 0 ? 1u : 0u);
    }
    Store8(frame.Address(13), 0);
    Store8(frame.Address(12), kindOfJump);
    Store8(frame.Address(0), 1);
    const uint32_t isAllowed = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (isAllowed != 0 ? 1u : 0u);
})

// A character has ended a quick dash: its shield may load again later, and it slows down.
//   In:  r3 unit
H3_REPLACE_INT(8237DD50, action_surge_ended, {
    const uint32_t unit = ctx.r3.u32;
    constexpr uint32_t k0_2 = 0x8203385C;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const double zero = Real(kZero), usualTime = Real(k0_2);
    const uint32_t unitData = Data(ctx, unit), part = SignedShort(unitData + 362) + unitData;
    StoreFloat(unitData + 252, zero);
    // The actor that leads this body, if it is that of a character
    const auto Leader = [&] { return (ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & 0x1003) != 0 ? Load32(unitData + 364) : kNone; };
    uint32_t last = unit;
    // From when on the shield may load, in ticks, rounded
    if (const uint32_t actor = Leader(); actor != kNone)
    {
        const uint32_t vitality = Call(ctx, base, character_get_vitality_properties, Load32(Actor(ctx, actor) + 92));
        const double delay = Real(vitality + 72);
        const uint32_t ticksInSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticksInSecond))));
        Store32(frame.Address(0), ToWhole(Single(delay * ToReal(ticksInSecond) + Real(kHalf))));
        Store16(unitData + 272, Load32(frame.Address(0)));
        last = vitality;
    }
    // Where was it going? That is noted in the state of the movement itself, or stands in the orders of the character
    const uint32_t wantedPlace = frame.Address(0);
    double time = usualTime;
    bool hasPlace = false;
    if (Load8(part + 44) != 0)
    {
        Copy(wantedPlace, part + 48, 12);
        hasPlace = true;
    }
    else if (const uint32_t actor = Leader(); actor != kNone)
    {
        const uint32_t actorData = Actor(ctx, actor);
        // The properties for this in the definition of the character (+336 how many, +340 where); if it has none, those of the kind from which it is
        // derived (+16)
        uint32_t dashProperties = 0;
        for (uint32_t tag = Load32(actorData + 92); tag != kNone; tag = Load32(TagData(tag) + 16))
        {
            if (int32_t(Load32(TagData(tag) + 336)) > 0)
            {
                dashProperties = Load32(TagData(tag) + 340);
                break;
            }
        }
        // Do the orders name a place? Then these properties may have a time of their own
        if ((Load32(actorData + 1720) & 0x2000000) != 0)
        {
            last = Call(ctx, base, ai_point_get_world_position, actorData + 2564, wantedPlace);
            hasPlace = true;
            if (dashProperties != 0 && Real(dashProperties + 12) > zero)
                time = Real(dashProperties + 12);
        }
    }
    if (!hasPlace)
        return last;
    // Goes there in the usual way: a request of 52 bytes {which action, +4 where to, +16 the time, ..}
    const uint32_t request = frame.Address(16);
    SetToZero(request, 52);
    StoreFloat(request + 16, time);
    Store32(request, 49);
    Copy(request + 4, wantedPlace, 12);
    return Call(ctx, base, object_submit_action, unit, request);
})

// Takes a grenade or a piece of equipment out of the hand of a character, and lets it fly.
//   In:  r3 unit
//        r6 position: where it begins to fly, or 0: where it is
//        r7 direction
//        r8 up
//        r9 velocity: how fast it flies; on a thing that moves, that one's speed is added to it
//        r10 isDropped: 1 if it is only dropped
//        r1 + 87 (byte) isOnlyTaken: 1 to take it out of the hand, but not to throw it
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(8237F7B0, unit_throw_away_grenade, {
    const uint32_t unit = ctx.r3.u32, position = ctx.r6.u32, direction = ctx.r7.u32, up = ctx.r8.u32, velocity = ctx.r9.u32, isDropped = ctx.r10.u32;
    const uint32_t callersStack = ctx.r1.u32;
    constexpr uint32_t k0_6 = 0x82022514;
    constexpr uint32_t kIsAttached = 1 << 17, kLiesStill = 1 << 1, kIsOnMover = 1 << 3;  // bits of an object: the first at +4, the others at +172
    constexpr uint32_t kIsThrown = 3;                                                   // a state of the hand
    constexpr uint32_t kProjectile = 5;                                                 // a type of object
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t speed = frame.Address(0), eye = frame.Address(16);
    // The hand {.., +6 (byte) its state, +7 (byte) 1 if the thing is used up, .., +12 the object in it, +16 which kind of grenade}
    const uint32_t data = Data(ctx, unit), hand = data + Short(data + 362);
    if (Load32(hand + 12) != kNone && Call(ctx, base, object_try_and_get_and_verify_type, Load32(hand + 12), kNone) == 0)
        Store32(hand + 12, kNone);
    const uint32_t thing = Load32(hand + 12);
    if (thing == kNone)
    {
        Store8(hand + 6, kIsThrown);
        return kNone;
    }

    // It doesn't belong to the hand any more. (While it comes off, the bit "is attached" is off, then it is as before)
    const uint32_t kind = Load32(hand + 16), thingData = Data(ctx, thing);
    Store32(hand + 12, kNone);
    Store32(hand + 16, kNone);
    const uint32_t bitsBefore = Load32(thingData + 4);
    Store32(thingData + 4, bitsBefore & ~kIsAttached);
    Store32(thingData + 172, Load32(thingData + 172) & ~kLiesStill);
    Call(ctx, base, objects_detach, thing);
    Store32(thingData + 4, (Load32(thingData + 4) & ~kIsAttached) | (bitsBefore & kIsAttached));

    bool isKept = false;
    if (True(Call(ctx, base, object_player_is_here_on_client, unit, 1u)))
    {
        // The host decides: ask it, and delete the own one
        Call(ctx, base, unit_get_eye_place, unit, eye);
        Copy(speed, data + 424, 12);
        const uint32_t from = True(isDropped) || position == 0 ? eye : position;
        Call(ctx, base, network_ask_grenade_throw, unit, True(isDropped) ? 0u : 1u, kind, from, speed);
    }
    else if (Load8(hand + 7) == 0)
    {
        isKept = Load8(callersStack + 87) != 0;
        if (!isKept)
        {
            // Put it where it should begin to fly
            if (position != 0 || (direction != 0 && up != 0))
            {
                Call(ctx, base, object_move_and_tell, thing, position, direction, up, 0u, 0u);
                Call(ctx, base, object_place_body, thing, 0u, 0u, 1u);
            }
            // On something that moves, add the speed of the point where it is
            if ((Load32(thingData + 172) & kIsOnMover) != 0)
            {
                Call(ctx, base, object_get_center_of_mass, thing, eye);
                if (True(Call(ctx, base, object_early_mover_transform_point, thing, eye, speed, frame.Address(32), 1u, 0u)))
                {
                    const Vector own = ReadVector(velocity), added = ReadVector(speed);
                    WriteVector(velocity, { Single(own.x + added.x), Single(own.y + added.y), Single(own.z + added.z) });
                }
            }
            // A projectile flies by its own rules, and turns around the axis at right angles to the character's "forward" (+96) and "up" (+108).
            // Everything else falls as things do
            WriteVector(speed, Cross(ReadVector(data + 108), ReadVector(data + 96)));
            Call(ctx, base, object_set_velocities_and_wake, thing, kZeroVector, kZeroVector);
            if (Load8(thingData + 154) == kProjectile)
                Call(ctx, base, object_throw, thing, velocity, speed);
            else
                Call(ctx, base, object_set_velocities_and_wake, thing, velocity, 0u);
            // It must not begin behind a wall
            Call(ctx, base, unit_get_eye_place, unit, eye);
            isKept = True(Call(ctx, base, object_stays_in_level, thing, eye, unit));
        }
    }
    if (isKept)
        Call(ctx, base, game_mode_objects_attach, thing);
    else
        Call(ctx, base, object_delete, thing);

    // Whoever throws something is seen better for a while
    ctx.f1.f64 = Real(k0_6);
    ctx.f2.f64 = Real(kZero);
    Call(ctx, base, unit_fade_reduce, unit);
    Store8(hand + 6, kIsThrown);
    return isKept ? thing : kNone;
})

// A character begins to throw a grenade, if its hands are free and it has one.
//   In:  r3 unit
//        r4 request: +4 and +5 how it began, +6 whether it doesn't need one, +8 and +20 where to
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(82380470, action_grenade_begin, {
    // Of a unit: +362 where the state of its hands is, +582 the seat, +602 the place of the weapon in the hand, +608 its weapons, +650 which
    // kind of grenade, +652 how many of each kind
    constexpr uint32_t kHands = 362, kSeat = 582, kInHand = 602, kWeapons = 608, kGrenadeKind = 650, kGrenades = 652;
    // Of the state of the hands: +6 1 it throws, +7 how it began, +8 since when, +9 when the grenade flies, +10 when it is over, +16 the grenade
    constexpr uint32_t kThrows = 6, kHow = 7, kTicks = 8, kTicksToFly = 9, kTicksInAll = 10, kGrenadeInHand = 16;
    constexpr uint32_t kGrenadeKindBytes = 68, kSeatBytes = 228, kSeatThrowsFromMarker = 0x800, kSeatAllowsGrenades = 0x20;
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t data = Data(ctx, unit), hands = data + SignedShort(data + kHands);
    const auto WeaponInHand = [&] {
        const uint32_t place = Signed8(Load8(data + kInHand));
        return place != kNone ? Load32(data + kWeapons + place * 4) : kNone;
    };
    const auto Does = [&](uint32_t action) { return True(Call(ctx, base, unit_does_action, unit, action)); };
    const auto Interrupt = [&](uint32_t action) {
        if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, action); slot != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    };
    const auto IsAtOnce = [&] { return Load8(request + 5) != 0; };
    const auto IsByWish = [&] { return Load8(request + 4) != 0; };

    // Which kind of grenade is it?
    const uint32_t kind = Signed8(Load8(data + kGrenadeKind)), globals = Load32(kGameGlobalsTag);
    const uint32_t grenade = kind != kNone && Load32(globals + 284) != 0 ? Load32(globals + 288) + kind * kGrenadeKindBytes : 0;

    // Does the weapon allow it, and isn't there anything else in the way?
    const auto AreHandsFree = [&] {
        if (Load8(data + 154) != 0)
            return false;
        if (const uint32_t weapon = WeaponInHand(); weapon != kNone)
        {
            // The weapon must be ready (its states 5 to 10 are the busy ones), and its kind mustn't forbid it (bit 6)
            const uint32_t weaponData = Data(ctx, weapon), state = SignedShort(weaponData + 384);
            if (state - 5 <= 5 || (Load32(TagData(Load32(weaponData)) + 428) & 0x40) != 0)
                return false;
        }
        if (IsAtOnce())
            return true;
        // Some players are not allowed to at the moment
        const uint32_t player = Load32(data + 380);
        const bool isForbidden = !IsByWish() && player != kNone && Byte(TlsElement(ctx, kPlayers, player, 880) + 62) > 0;
        return (Load8(data + 372) & 1) == 0 && !isForbidden;
    };
    // In a vehicle: only on some seats. Those that throw from a marked spot must have it exactly once
    const auto AllowsSeat = [&] {
        const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + kSeat);
        if (vehicle == kNone || seat == kNone)
            return true;
        const uint32_t definition = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + seat * kSeatBytes, bits = Load32(definition);
        if ((bits & kSeatThrowsFromMarker) == 0)
            return (bits & kSeatAllowsGrenades) != 0;
        const uint32_t marker = Load32(definition + 16);
        return marker != 0 && int16_t(Call(ctx, base, object_markers_get, vehicle, marker, frame.Address(96), 1u, 0u)) == 1;
    };
    // Nor while it uses a piece of equipment
    if (!AreHandsFree() || !AllowsSeat() || Does(actions::kEquipment) || grenade == 0)
        return 0;
    // Has it a grenade of this kind, or doesn't it need one?
    const uint32_t kindNow = Signed8(Load8(data + kGrenadeKind));
    if ((kindNow == kNone || Byte(data + kGrenades + kindNow) <= 0) && Load8(request + 6) == 0)
        return 0;

    // It is still busy with the last throw: end that one
    if (!IsAtOnce() && IsByWish() && Does(actions::kGrenade))
        Interrupt(actions::kGrenade);
    if (IsAtOnce())
    {
        // It is thrown at once, without the movement of the arm. A throw that is under way ends early
        Call(ctx, base, unit_begin_plain_task, unit, actions::kSecondaryWeaponDrop);
        if (Does(actions::kGrenade))
            Call(ctx, base, unit_let_grenade_fly, unit, 1u, 0u, 0u);
        Store8(hands + kThrows, 1);
        Store8(hands + kTicks, 0);
        Store8(hands + kHow, 0);
        Store32(hands + kGrenadeInHand, kNone);
        // Take one out, and throw it right away
        Call(ctx, base, unit_put_grenade_in_hand, unit, uint32_t(Load8(request + 6)));
        Call(ctx, base, unit_let_grenade_fly, unit, 0u, request + 8, request + 20);
        return 0;
    }
    if (Does(actions::kGrenade))
        return 0;
    // The request for the movement: {1 it is one, +1 0, +4 the task, +8 the wished action}
    const uint32_t wish = frame.Address(32);
    Store8(wish, 0);
    Store8(wish + 1, 0);
    Call(ctx, base, unit_begin_plain_task, unit, actions::kSecondaryWeaponDrop);
    Store8(wish, 1);
    Store32(wish + 8, Load32(request));
    Store32(wish + 4, motor_tasks::kGrenade);
    if (Call(ctx, base, motor_submit_task, unit, wish) == 0)
        return 0;

    // It begins. The other actions of the hands stop, and the weapon stops firing
    const uint32_t weapon = WeaponInHand();
    Interrupt(actions::kMeleePlayer);
    Interrupt(actions::kPrimaryWeaponPrimaryReload);
    Interrupt(actions::kPrimaryWeaponSecondaryReload);
    Interrupt(actions::kSecondaryWeaponPrimaryReload);
    Interrupt(actions::kSecondaryWeaponSecondaryReload);
    if (weapon != kNone)
        Call(ctx, base, weapon_stop_all, weapon, 0u);
    // How long does the movement take, and at which moment does the grenade leave the hand? In steps of the game, rounded
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, Load32(request));
    const uint32_t movement = Call(ctx, base, object_get_definition_of_record, unit, slot);
    Call(ctx, base, animation_channel_get_duration, movement);
    const double seconds = ctx.f1.f64;
    Call(ctx, base, animation_channel_get_primary_keyframe_time, movement);
    const double secondsToFly = ctx.f1.f64;
    const auto Ticks = [&](double time) {
        return ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * time + Real(kHalf)));
    };
    // The state of the hands: it throws; the grenade isn't in the hand yet
    Store32(hands + kGrenadeInHand, kNone);
    Store8(hands + kThrows, 1);
    Store8(hands + kTicks, 0);
    Store8(hands + kHow, Load8(request + 4));
    Store8(hands + kTicksInAll, Ticks(seconds));
    Store8(hands + kTicksToFly, secondsToFly < Real(kZero) ? 0 : Ticks(secondsToFly));
    // Standing on its own feet: no zoom any more, and the sound of the throw
    if (Load32(data + 16) == kNone)
    {
        const bool isOverheated = True(Call(ctx, base, unit_weapon_in_hand_is_overheated, unit, 0u));
        Call(ctx, base, unit_stop_zoom, unit, 0u);
        Call(ctx, base, unit_play_weapon_effect, unit, isOverheated ? 27u : 26u);
    }
    // The effect of this kind of grenade
    if (const uint32_t effect = Load32(grenade + 16); effect != kNone)
    {
        Store32(frame.Address(4), 1);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kZero);
        Call(ctx, base, effect_start_at_object, effect, 0u, 0u, unit);
    }
    // Tells the other consoles
    Call(ctx, base, network_tell_grenade_begin, unit, Signed8(Load8(data + kGrenadeKind)));
    return 1;
})

namespace
{
    // The game's names of the movements around a cover. The kinds of cover: 1 a corner with the character on its left, 2 on its right,
    // 3 a bunker. "enter" is the part of a movement that begins
    constexpr uint32_t kCornerCoverLeft = names::kCornerCoverLeft, kCornerCoverRight = names::kCornerCoverRight, kBunkerCover = names::kBunkerCover;
    constexpr uint32_t kCornerOpenLeft = names::kCornerOpenLeft, kCornerOpenRight = names::kCornerOpenRight, kBunkerOpen = names::kBunkerOpen;
    constexpr uint32_t kEnterMovement = 84;

    // Lets a character go behind its cover or come out: begins the movement for the kind of cover, and notes in the state of its body
    // whether it is hidden. The request: +1 how important it is, +8 the owner, +12 the place, +24 the direction, +36 the kind of cover.
    // Gives 0 if it can't, 1 if it is there at once, 2 if it moves
    uint32_t MoveAtCover(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t unit, uint32_t request, uint32_t carryOn,
        uint32_t left, uint32_t right, uint32_t bunker, uint32_t isHidden)
    {
        const uint32_t unitData = Data(ctx, unit);
        // Where it should stand, and where it should look
        const uint32_t place = frame.Address(56), direction = frame.Address(40);
        for (uint32_t offset = 0; offset < 12; offset += 4)
        {
            Store32(place + offset, Load32(request + 12 + offset));
            Store32(direction + offset, Load32(request + 24 + offset));
        }
        const uint32_t kindOfCover = Load16(request + 36);
        if (kindOfCover < 1 || kindOfCover > 3)
            return 0;
        const uint32_t movement = kindOfCover == 1 ? left : kindOfCover == 2 ? right : bunker;

        // Three arguments lie on the stack. 1 comes to the last one if only the usual animation could begin
        const uint32_t isAtOnceAt = frame.Address(32);
        Store8(isAtOnceAt, 0);
        Store32(frame.Address(20), isAtOnceAt);
        Store16(frame.Address(6), 15);
        Store8(frame.Address(15), Load8(request + 1));
        const uint32_t begun = Call(ctx, base, unit_begin_body_movement, unit, carryOn, Load32(request + 8), kEnterMovement, movement, 1u,
            place, direction);
        // There is no such movement: it is there at once, if that was allowed
        if (begun == 0 && Load8(isAtOnceAt) == 0)
            return 0;
        const uint32_t answer = begun != 0 ? 2 : 1;

        // Its body takes state 6; there is noted whether it is hidden, and behind which kind of cover
        const uint32_t isChanged = Call(ctx, base, unit_state_change, SignedShort(unitData + 358) + unitData, unit, 6u);
        if (True(isChanged))
        {
            const uint32_t state = SignedShort(unitData + 358) + unitData;
            Store8(state + 9, isHidden);
            Store8(state + 10, Load16(request + 36));
        }
        return answer;
    }
}

// A character goes back behind its cover.
//   In:  r3 unit
//        r4 request: see MoveAtCover
//   Out: r3 = 0 it can't, 1 it is there at once, 2 it moves
H3_REPLACE_INT(823825A0, motor_task_biped_bunker_close_submit_begin, {
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    return MoveAtCover(ctx, base, frame, unit, request, 18, kCornerCoverLeft, kCornerCoverRight, kBunkerCover, 1);
})

// A character comes out from behind its cover.
//   In:  r3 unit
//        r4 request: see MoveAtCover
//   Out: r3 = 0 it can't, 1 it is there at once, 2 it moves
H3_REPLACE_INT(823826F8, motor_task_biped_bunker_open_begin, {
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    return MoveAtCover(ctx, base, frame, unit, request, 17, kCornerOpenLeft, kCornerOpenRight, kBunkerOpen, 0);
})

// A character pulls itself up on something: chooses the movement for its height, or the lowest one if that isn't there.
//   In:  r3 unit
//        r4 request: +1 how important it is, +8 the owner, +12 the height, 0 to 2, +16 the place, +28 the direction
//   Out: r3 = 0 it can't, 1 only the usual animation could begin, 2 it moves
H3_REPLACE_INT(82382AE8, motor_task_biped_ground_hoist_begin, {
    // The game's names of the three movements: "hoist", "hoist_crouch" and "hoist_stand", for something low, as high as a character who
    // crouches, and as high as one who stands
    constexpr uint32_t kCarryOn = 38;
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t height = Load32(request + 12);
    // 1 comes here if only the usual animation could begin
    const uint32_t onlyUsualAt = frame.Address(32);
    Store8(onlyUsualAt, 0);
    if (height > 2)
        return 0;
    const uint32_t movement = height == 0 ? names::kHoist : height == 1 ? names::kHoistCrouch : names::kHoistStand;

    // Lets one of the movements begin, and gives 0 if the character doesn't have it. Three of its arguments lie on the stack
    const auto begin = [&](uint32_t which)
    {
        Store32(frame.Address(20), onlyUsualAt);
        Store16(frame.Address(6), 1);
        Store8(frame.Address(15), Load8(request + 1));
        return Call(ctx, base, unit_begin_body_movement, unit, kCarryOn, Load32(request + 8), kEnterMovement, which, 1u, request + 16,
            request + 28);
    };

    uint32_t begun = begin(movement);
    if (begun == 0)
    {
        if (Load8(onlyUsualAt) != 0)
            return 1;
        // It isn't there: tries the lowest one, if that wasn't the one
        if (movement == names::kHoist)
            return 0;
        begun = begin(names::kHoist);
        if (begun == 0)
            return Load8(onlyUsualAt) != 0 ? 1u : 0u;
    }
    // The character makes a sound with it
    Call(ctx, base, unit_cry_if_silent, unit, h3::native::cries::kLift, kNone, 11u, 0u);
    return 2;
})

// Gives a character the speed of its leap, and lets its body fly.
//   In:  r3 unit
//        r4 leap: +104 the speed
// (name unconfirmed)
H3_REPLACE_INT(8238D000, biped_leap_begin_flight, {
    constexpr uint32_t kAlmostNothing = 0x82000A6C;  // 0.00000001
    const uint32_t unit = ctx.r3.u32, leap = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    Store32(frame.Address(0), Load32(leap + 104));
    const uint32_t speedZ = Load32(leap + 112);
    Store32(frame.Address(4), Load32(leap + 108));
    Store32(frame.Address(8), speedZ);
    Call(ctx, base, object_get_center_of_mass, unit, frame.Address(32));
    const uint32_t isOnMover = Call(ctx, base, object_early_mover_transform_point, unit, frame.Address(32), frame.Address(16),
        frame.Address(48), 0u, 1u);
    double z = 0;
    double y = 0;
    double x = 0;
    // It stands on something that moves: without its speed
    if (True(isOnMover))
    {
        // The difference in all three directions
        const double leapX = Real(frame.Address(0));
        const double moverX = Real(frame.Address(16));
        const double leapY = Real(frame.Address(4));
        const double moverY = Real(frame.Address(20));
        const double leapZ = Real(frame.Address(8));
        const double moverZ = Real(frame.Address(24));
        const double ownX = Single(leapX - moverX);
        StoreFloat(frame.Address(0), ownX);
        const double ownY = Single(leapY - moverY);
        StoreFloat(frame.Address(4), ownY);
        const double ownZ = Single(leapZ - moverZ);
        StoreFloat(frame.Address(8), ownZ);
        z = ownZ;
        y = ownY;
        x = ownX;
    }
    else
    {
        z = Real(frame.Address(8));
        y = Real(frame.Address(4));
        x = Real(frame.Address(0));
    }
    // Give this speed to the character and to its body
    Call(ctx, base, object_set_velocities, unit, frame.Address(0), 0u, 0u);
    Call(ctx, base, object_set_body_velocities, unit, frame.Address(0), 0u, 1u);
    // Compare the square of the speed: that saves a root
    if (!(Single(y * y + Single(x * x + Single(z * z))) > Real(kAlmostNothing)))
        return 1;
    // It is fast enough to fly
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    Call(ctx, base, object_wake, unit);
    Call(ctx, base, object_family_wake, unit);
    return 1;
})

// A character takes a posture that somebody else wants, such as that of an animation in a cutscene.
//   In:  r3 unit
//        r4 request: +8 the owner, +12 the animation, +16 the place, +28 the direction, +40 whether at once, +41 how
//   Out: r3 = 0 it can't, 1 it is done, 2 it moves
H3_REPLACE_INT(8238E8E0, motor_task_external_biped_posture_begin, {
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t isAtOnce = Load8(request + 40);
    const uint32_t animation = Load32(request + 12);
    const uint32_t how = Load8(request + 41);
    Store32(frame.Address(56), Load32(request + 16));
    const uint32_t placeZ = Load32(request + 24);
    Store32(frame.Address(60), Load32(request + 20));
    Store32(frame.Address(64), placeZ);
    Store32(frame.Address(40), Load32(request + 28));
    Store32(frame.Address(44), Load32(request + 32));
    Store32(frame.Address(48), Load32(request + 36));
    const uint32_t unitData = Data(ctx, unit);
    if (animation == kNone)
        return 0;
    constexpr uint32_t kShowAtOnce = 12, kShowAfterWalk = 84;  // two actions of a unit, each with its own animations
    // At once, without going there
    if (isAtOnce != 0)
    {
        // Is it allowed to break off what it does?
        if (Load8(request + 1) == 0)
        {
            const uint32_t mayBegin = Call(ctx, base, motor_action_may_begin, unit, Load32(request + 8), 15u);
            if (!True(mayBegin))
                return 0;
        }
        const uint32_t isBegun = Call(ctx, base, unit_begin_animation_at, unit, kShowAtOnce, animation, how, frame.Address(56),
            frame.Address(40), 0u);
        if (!True(isBegun))
            return 0;
        const double nothing = Real(kZero);
        // From the beginning of the animation
        const uint32_t data = Data(ctx, unit);
        const uint32_t stateOffset = SignedShort(data + 336);
        const uint32_t animationState = stateOffset + data;
        StoreFloat(animationState + 104, nothing);
        Store16(animationState + 114, 0);
        StoreFloat(animationState + 108, nothing);
        Call(ctx, base, object_wake, unit);
        const uint32_t isChanged = Call(ctx, base, unit_state_change, SignedShort(unitData + 358) + unitData, unit, 9u);
        if (True(isChanged))
            return 1;
        return 0;
    }
    // With what it needs to walk there and to turn
    const uint32_t priority = Load8(request + 1);
    const uint32_t owner = Load32(request + 8);
    Store32(frame.Address(20), frame.Address(32));
    Store16(frame.Address(6), 15);
    Store8(frame.Address(15), priority);
    // It goes there first
    const uint32_t begun = Call(ctx, base, unit_begin_body_movement, unit, motor_tasks::kExternalBipedPosture, owner, kShowAfterWalk, animation, how,
        frame.Address(56), frame.Address(40));
    if (begun != 0)
    {
        const uint32_t isChangedB = Call(ctx, base, unit_state_change, SignedShort(unitData + 358) + unitData, unit, 9u);
        if (True(isChangedB))
            return 2;
        return 0;
    }
    // It stands there already
    if (Load8(frame.Address(32)) == 0)
        return 0;
    const uint32_t isChangedC = Call(ctx, base, unit_state_change, SignedShort(unitData + 358) + unitData, unit, 9u);
    if (True(isChangedC))
        return 1;
    return 0;
})

// Moves a character in small steps to the place where it should be for its animation.
//   In:  r3 unit
//   Out: r3 = always 1
// (name unconfirmed)
H3_REPLACE_INT(82392010, motor_state_12_move, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t newPlace = frame.Address(0), way = frame.Address(16), animation = frame.Address(32), order = frame.Address(80);
    Call(ctx, base, record36_initialize, animation);
    // The state {.., +8 (byte) 1 once it has begun, +10 (2 bytes) steps left, +12 the place where the character should be}
    const uint32_t data = Data(ctx, unit), state = data + Short(data + 358);
    Call(ctx, base, object_get_origin, unit, newPlace);
    if (Load8(state + 8) == 0)
    {
        // The first time: it shall stay where it is now
        Store16(state + 10, 0);
        Copy(state + 12, newPlace, 12);
        Store8(state + 8, 1);
    }
    else
    {
        // How far is it to that place, and in which direction?
        const Vector now = ReadVector(newPlace), wanted = ReadVector(state + 12);
        WriteVector(way, { Single(wanted.x - now.x), Single(wanted.y - now.y), Single(wanted.z - now.z) });
        Call(ctx, base, vector3d_normalize, way);
        const double distance = ctx.f1.f64;
        // Go one of the steps that are left; all of them are equally long
        if (const int32_t stepsLeft = Short(state + 10); distance > Real(kZero) && stepsLeft > 0)
        {
            const Vector direction = ReadVector(way);
            Store64(way, uint64_t(int64_t(stepsLeft)));  // (the console turns a whole number into a real one by way of the memory)
            const double step = Single(distance / ToReal(stepsLeft));
            WriteVector(newPlace, { Single(direction.x * step + now.x), Single(direction.y * step + now.y), Single(direction.z * step + now.z) });
            Call(ctx, base, object_move_and_tell, unit, newPlace, 0u, 0u, 0u, 0u);
        }
    }
    Call(ctx, base, object_family_wake, unit);
    // The animation goes on, with two empty orders {44 bytes each} and no movement of its own
    Call(ctx, base, record44_reset, order + 16);
    Call(ctx, base, record44_reset, order + 60);
    Store16(order + 104, 0);
    SetToZero(newPlace, 12);
    Call(ctx, base, object_write_down_animation, unit, animation, newPlace, order);
    Call(ctx, base, unit_begin_task, unit, 0u, kNone, order, 1u, uint32_t(Load8(animation + 8)));
    return 1;
})

// Sets the packing of data back to its beginning (zlib).
//   In:  r3 stream
//   Out: r3 = 0, or -2 if the stream isn't set up
H3_REPLACE_INT(82397948, deflate_reset, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (stream == 0)
        return 0xFFFFFFFE;
    const uint32_t state = Load32(stream + 28);
    // Is it set up?
    if (state == 0 || Load32(stream + 32) == 0 || Load32(stream + 36) == 0)
        return 0xFFFFFFFE;
    // Nothing has been read or written yet, there is no message, and the kind of data isn't known
    Store32(stream + 20, 0);
    Store32(stream + 8, 0);
    Store32(stream + 24, 0);
    Store32(stream + 44, 2);
    // The packed data that waits is thrown away
    const uint32_t pendingBegin = Load32(state + 8);
    const uint32_t hasNoHead = Load32(state + 24);
    Store32(state + 20, 0);
    Store32(state + 16, pendingBegin);
    // (A negative number means that the end was written already)
    if (int32_t(hasNoHead) < 0)
        Store32(state + 24, 0);
    // Next comes the head of the stream, or right away the data if there shall be no head
    constexpr uint32_t kBegins = 42, kBusy = 113;  // zlib: INIT_STATE and BUSY_STATE
    Store32(state + 4, Load32(state + 24) != 0 ? kBusy : kBegins);
    // The check sum of nothing is 1
    Store32(stream + 48, 1);
    Store32(state + 32, 0);
    // The three trees: where they are, and what is known about each beforehand
    Store32(state + 2832, state + 140);
    Store32(state + 2840, kLengthTree);
    Store32(state + 2844, state + 2432);
    Store32(state + 2852, kDistanceTree);
    Store32(state + 2856, state + 2676);
    Store32(state + 2864, kCodeTree);
    // No bit waits to be written
    Store16(state + 5808, 0);
    Store32(state + 5812, 0);
    Store32(state + 5804, 8);
    // The trees for the codes
    Call(ctx, base, deflate_begin_block, state);
    const uint32_t hashSize = Load32(state + 68);
    const uint32_t hashHeads = Load32(state + 60);
    Store32(state + 52, Load32(state + 36) << 1);
    Store16((hashSize << 1) + hashHeads - 2, 0);
    // Nothing was seen yet
    Call(ctx, base, memory_fill, Load32(state + 60), 0u, (Load32(state + 68) - 1) << 1);
    // How thorough it is
    const uint32_t level = Load32(state + 124);
    const uint32_t levelOffset = level * 12;
    Store32(state + 120, Load16(kPackingLevels2 + levelOffset));
    Store32(state + 132, Load16(kPackingLevels + levelOffset));
    Store32(state + 136, Load16(kPackingLevels3 + levelOffset));
    const uint32_t longestChain = Load16(kPackingLevels4 + levelOffset);
    Store32(state + 100, 0);
    Store32(state + 84, 0);
    Store32(state + 108, 0);
    Store32(state + 112, 2);
    Store32(state + 116, longestChain);
    Store32(state + 88, 2);
    Store32(state + 96, 0);
    Store32(state + 64, 0);
    return 0;
})

// Sets the unpacking of data back to its beginning (zlib).
//   In:  r3 stream
//   Out: r3 = 0, or -2 if the stream isn't set up
H3_REPLACE_INT(82398FD0, inflate_reset, {
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (stream == 0)
        return 0xFFFFFFFE;
    const uint32_t state = Load32(stream + 28);
    // Is it set up?
    if (state == 0)
        return 0xFFFFFFFE;
    Store32(stream + 20, 0);
    Store32(stream + 8, 0);
    Store32(stream + 24, 0);
    Store32(state, Load32(state + 12) != 0 ? 7 : 0);
    // The blocks begin anew, too
    Call(ctx, base, inflate_blocks_reset, Load32(Load32(stream + 28) + 20), stream, 0u);
    return 0;
})

// (zlib: the best codes for some values, after Huffman) Gives each value a code of bits. The ones that occur often get short codes, so that the
// whole becomes as small as possible.
//   In:  r3 state: the state of packing
//        r4 description: +0 the values, 4 bytes each: how often it occurs, or later its code; and what is above it in the tree, or later
//          how long its code is. The largest value that occurs goes to +4. +8 fixed facts: +0 the lengths of the fixed codes, +12 how
//          many values there can be
H3_REPLACE_INT(82399BB0, deflate_make_tree, {
    constexpr uint32_t kLongest = 15, kNodes = 573;
    // In the state: how many codes there are of each length, a heap of nodes (from place 1 on) with how many there are, the nodes sorted by how
    // often they come at the end of the same memory with where these begin, how high the tree is below each node, and the sizes
    constexpr uint32_t kCounts = 2868, kHeap = 2900, kHeapCount = 5192, kSortedBegin = 5196, kHeights = 5200, kSize = 5792, kFixedSize = 5796;
    const uint32_t state = ctx.r3.u32, description = ctx.r4.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t facts = Load32(description + 8);
    const uint32_t nodes = Load32(description);
    const uint32_t valueCount = Load32(facts + 12);
    const uint32_t fixedCodes = Load32(facts);
    Store32(state + kHeapCount, 0);
    Store32(state + kSortedBegin, kNodes);
    const auto addToHeap = [&](uint32_t node)
    {
        const uint32_t count = Load32(state + kHeapCount) + 1;
        Store32(state + kHeapCount, count);
        Store32(state + kHeap + count * 4, node);
    };
    // Lets the node at this place of the heap sink until no rarer one is below it. So the rarest one is always at the top, place 1
    const auto letSink = [&](uint32_t place) { Call(ctx, base, deflate_heap_move_down, state, nodes, place); };
    const auto addToSorted = [&](uint32_t node)
    {
        const uint32_t begin = Load32(state + kSortedBegin) - 1;
        Store32(state + kSortedBegin, begin);
        Store32(state + kHeap + begin * 4, node);
    };

    // All values that occur go on the heap
    uint32_t largest = kNone;
    for (uint32_t value = 0; int32_t(value) < int32_t(valueCount); value++)
    {
        if (Load16(nodes + value * 4) == 0)
            Store16(nodes + value * 4 + 2, 0);
        else
        {
            addToHeap(value);
            Store8(state + kHeights + value, 0);
            largest = value;
        }
    }
    // There must be at least two. If there are fewer, one more is added as if it had occurred once. It isn't written later, so its bits go off
    // from the sizes
    while (int32_t(Load32(state + kHeapCount)) < 2)
    {
        const uint32_t added = int32_t(largest) < 2 ? ++largest : 0;
        addToHeap(added);
        Store16(nodes + added * 4, 1);
        Store8(state + kHeights + added, 0);
        Store32(state + kSize, Load32(state + kSize) - 1);
        if (fixedCodes != 0)
            Store32(state + kFixedSize, Load32(state + kFixedSize) - Load16(fixedCodes + added * 4 + 2));
    }
    Store32(description + 4, largest);
    // Order the heap. Only the first half has others below it: begin with the last one of these
    for (int32_t place = int32_t(Load32(state + kHeapCount)) / 2; place >= 1; place--)
        letSink(uint32_t(place));

    // Join the two rarest nodes to a new one, again and again, until one is left: the top of the tree. The new nodes come behind the values
    uint32_t joined = valueCount;
    do
    {
        // Take the rarest one off, put the last one in its place, and order the heap: now the second rarest is at the top
        const uint32_t count = Load32(state + kHeapCount);
        const uint32_t rarest = Load32(state + kHeap + 4);
        const uint32_t last = Load32(state + kHeap + count * 4);
        Store32(state + kHeapCount, count - 1);
        Store32(state + kHeap + 4, last);
        letSink(1);
        const uint32_t second = Load32(state + kHeap + 4);
        addToSorted(rarest);
        addToSorted(second);
        // The new one occurs as often as both together, and is one step higher than the higher one of them
        Store16(nodes + joined * 4, Load16(nodes + second * 4) + Load16(nodes + rarest * 4));
        const uint32_t heightOfSecond = Load8(state + kHeights + second), heightOfRarest = Load8(state + kHeights + rarest);
        Store8(state + kHeights + joined, (heightOfRarest >= heightOfSecond ? heightOfRarest : heightOfSecond) + 1);
        // It is above both, and takes their place on the heap
        Store16(nodes + second * 4 + 2, joined);
        Store16(nodes + rarest * 4 + 2, joined);
        Store32(state + kHeap + 4, joined);
        letSink(1);
        joined++;
    } while (int32_t(Load32(state + kHeapCount)) >= 2);
    addToSorted(Load32(state + kHeap + 4));

    // Find out how long each code is; this counts, too, how many there are of each length
    Call(ctx, base, deflate_make_code_lengths, state, description);
    // The first code of each length: the codes of one length follow one another, and come after all the shorter ones
    const uint32_t nextCodes = frame.Address(0);
    uint32_t code = 0;
    for (uint32_t length = 1; length <= kLongest; length++)
    {
        code = uint16_t((code + Load16(state + kCounts + (length - 1) * 2)) << 1);
        Store16(nextCodes + length * 2, code);
    }
    // Each value gets the next code of its length, with the bits turned around, because they are read from the other end
    for (uint32_t value = 0; int32_t(value) <= int32_t(largest); value++)
    {
        const uint32_t length = Load16(nodes + value * 4 + 2);
        if (length == 0)
            continue;
        uint32_t bits = Load16(nextCodes + length * 2);
        Store16(nextCodes + length * 2, bits + 1);
        uint32_t turned = 0;
        for (uint32_t i = 0; i < length; i++)
        {
            turned = (turned << 1) | (bits & 1);
            bits >>= 1;
        }
        Store16(nodes + value * 4, turned);
    }
    return state;
})

// Writes a piece of packed data in the shortest of three ways: as it is, with the fixed codes, or with codes of its own (zlib).
//   In:  r3 state: what the packing knows {.., +8 where the packed bytes go, .., +20 how many there are, .., +28 (byte) the kind of data: 0
//          other, 1 text, 2 not known yet, .., +124 how well to pack, .., +140 how often each letter came, 4 bytes each, .., +2432 the codes
//          for distances, .., +2832, +2844 the two trees, .., +5792 how many bits with codes of its own, +5796 with the fixed ones, ..,
//          +5808 (2 bytes) bits that aren't written yet, +5812 how many}
//        r4 content: the data as it was, or 0
//        r5 dataSize: how many bytes
//        r6 isLast: 1 for the last piece
H3_REPLACE_INT(8239AC98, deflate_flush_block, {
    constexpr uint32_t kFixedLengthTree = 0x82027758, kFixedDistanceTree = 0x82027BD8;
    constexpr uint32_t kNotKnownYet = 2, kHeadBits = 3, kBufferBits = 16;
    constexpr uint32_t kWithFixedCodes = 1, kWithOwnCodes = 2;  // the ways; "as it is" is 0
    const uint32_t state = ctx.r3.u32, content = ctx.r4.u32, dataSize = ctx.r5.u32, isLast = ctx.r6.u32;
    const uint32_t bitsAt = state + 5808, bitCountAt = state + 5812, writtenAt = state + 20;
    GuestFrame frame(ctx, base, 48);

    // The head of a piece: is it the last one (1 bit), and which way (2 bits). When the 16 waiting bits are full, both bytes are written
    const auto WriteHead = [&](uint32_t way) {
        const uint32_t head = isLast + way * 2, used = Load32(bitCountAt), bits = ShiftLeft(head, used) | Load16(bitsAt);
        Store16(bitsAt, bits);
        if (int32_t(used) <= int32_t(kBufferBits - kHeadBits))
        {
            Store32(bitCountAt, used + kHeadBits);
            return;
        }
        for (const uint32_t byte : {bits, bits >> 8})
        {
            Store8(Load32(state + 8) + Load32(writtenAt), byte);
            Store32(writtenAt, Load32(writtenAt) + 1);
        }
        Store32(bitCountAt, used - (kBufferBits - kHeadBits));
        Store16(bitsAt, ShiftRight(head & 0xFFFF, (kBufferBits - used) & 0xFFFF));
    };

    uint32_t lastLengthCode = 0, fixedBytes = dataSize + 5, shortest = fixedBytes;
    // Not when packing is off
    if (int32_t(Load32(state + 124)) > 0)
    {
        if (Load8(state + 28) == kNotKnownYet)
        {
            // Is it text? The signs 0 to 6 and from 128 on hardly come in texts: at most a quarter as often as the others
            uint32_t others = 0, ofTexts = 0;
            for (uint32_t i = 0; i < 256; ++i)
                (i >= 7 && i < 128 ? ofTexts : others) += Load16(state + 140 + i * 4);
            Store8(state + 28, (ofTexts >> 2) >= others ? 1 : 0);
        }
        // Make the best codes. How many whole bytes would it be with these, and with the fixed ones, with the head?
        Call(ctx, base, deflate_make_tree, state, state + 2832);
        Call(ctx, base, deflate_make_tree, state, state + 2844);
        lastLengthCode = Call(ctx, base, deflate_make_length_tree, state);
        const uint32_t ownBytes = (Load32(state + 5792) + 10) >> 3;
        fixedBytes = (Load32(state + 5796) + 10) >> 3;
        shortest = fixedBytes <= ownBytes ? fixedBytes : ownBytes;
    }

    if (dataSize + 4 <= shortest && content != 0)
        Call(ctx, base, deflate_write_stored_block, state, content, dataSize, isLast);
    else if (fixedBytes == shortest)
    {
        WriteHead(kWithFixedCodes);
        Call(ctx, base, deflate_write_block, state, kFixedLengthTree, kFixedDistanceTree);
    }
    else
    {
        // Codes of its own: the codes themselves come first, in packed form, too
        WriteHead(kWithOwnCodes);
        Call(ctx, base, deflate_write_trees, state, Load32(state + 2836) + 1, Load32(state + 2848) + 1, lastLengthCode + 1);
        Call(ctx, base, deflate_write_block, state, state + 140, state + 2432);
    }
    // Begin the next piece
    Call(ctx, base, deflate_begin_block, state);
    if (isLast != 0)
        Call(ctx, base, deflate_end_byte, state);
    return state;
})

// The player has pressed a button on a page of the console itself, such as "join": does what belongs to it.
//   Out: r3 = 0 or a number of the console
// (name unconfirmed)
H3_REPLACE_INT(8239E3D8, console_action_handle, {
    GuestFrame frame(ctx, base, 192);
    Store16(frame.Address(0), 144);
    const uint32_t error = Call(ctx, base, __imp__XCustomGetLastActionPressEx, frame.Address(4), frame.Address(8), frame.Address(16),
        frame.Address(32), frame.Address(0));
    if (error != 0)
        return error;
    const uint32_t action = Load32(frame.Address(8));
    if (action > 3)
        return error;
    // The first action (going to a player): say on the screen that the player's record is being fetched
    if (action == 0)
    {
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
        if (request != 0)
        {
            Call(ctx, base, progress_request_construct, request, menu::kInProgress, 255u, 0u, menu::kRetrievingServiceRecordTitle,
                menu::kRetrievingServiceRecord);
            Call(ctx, base, menu_message_post, request);
        }
        Store32(kRecordRequest, 1);
        return Call(ctx, base, pause_menu_close_for_script);
    }
    if (action == 1)
    {
        // Take memory for it; without memory it is left out
        const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
        if (request != 0)
        {
            Call(ctx, base, progress_request_construct, request, menu::kInProgress, 255u, 0u, menu::kRetrievingServiceRecordTitle,
                menu::kRetrievingServiceRecord);
            Call(ctx, base, menu_message_post, request);
        }
        // The second action (letting the player come here)
        Store32(kRecordRequest, 2);
        return Call(ctx, base, pause_menu_close_for_script);
    }
    if (action != 2)
    {
        // Any other one
        return Call(ctx, base, pause_menu_open_files_of_player, Load32(frame.Address(4)), 0u, frame.Address(32),
            frame.Address(80), Load32(frame.Address(40)));
    }
    // The third one: not while a menu can't be opened
    const uint32_t mayOpen = Call(ctx, base, menu_may_open);
    if (!True(mayOpen))
        return mayOpen;
    const uint32_t request = Call(ctx, base, menu_memory_allocate, 72u);
    if (request != 0)
    {
        Call(ctx, base, progress_request_construct, request, menu::kInProgress, 255u, 0u, menu::kRetrievingGameDetailsTitle,
            menu::kRetrievingGameDetails);
        Call(ctx, base, menu_message_post, request);
    }
    return Call(ctx, base, session_by_id_search_start, Load32(frame.Address(4)), kWantedPlace);
})

// Begins to send a list of a user's own places to the console's service, if nothing is under way.
//   In:  r3 user
//        r5 kindOfList
//        r6 listName
//        r7 header: 92 bytes
//        r8 content: 7728 bytes
// (name unconfirmed)
H3_REPLACE_INT(8239E5D8, shared_place_begin, {
    constexpr uint32_t kMessageTaskHeader = 0x82F09D48, kMessageTaskPart1 = 0x82F0BBD4, kMessageTaskPart2 = 0x82F0BE48,
        kMessageTaskPart3 = 0x82F0C0BC, kMessageTaskPart4 = 0x82F0C330,
        kMessageTaskWord = 0x82F0C5A4, kMessageTaskEnd = 0x82F0C5A8;
    const uint32_t user = ctx.r3.u32, kindOfList = ctx.r5.u32, listName = ctx.r6.u32, header = ctx.r7.u32, content = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint64_t owner = ctx.r4.u64;
    GuestFrame frame(ctx, base, 10592);
    const uint32_t stateBefore = SignedShort(kMessageTaskState);
    const uint32_t isUnderWay = stateBefore == 1 || stateBefore == 2 || stateBefore == 3 ? 1u : 0u;
    uint32_t out = user;
    // Is nothing under way?
    if (True(isUnderWay))
        return out;
    Store16(frame.Address(4), 0);
    Store16(frame.Address(6), 0);
    Store32(frame.Address(8), user);
    Store64(frame.Address(16), owner);
    Store32(frame.Address(24), kindOfList);
    Store32(frame.Address(0), kSharedPlaceFunctions);
    // Makes the whole thing at first on its own
    Call(ctx, base, csstrncpy, frame.Address(28), listName, 33u);
    Store8(frame.Address(60), 0);
    Call(ctx, base, memory_copy, frame.Address(64), header, 92u);
    Call(ctx, base, memory_copy, frame.Address(156), content, 7728u);
    const uint32_t stateNow = Load16(frame.Address(6));
    Store16(kMessageTaskKind, Load16(frame.Address(4)));
    const uint32_t number = Load32(frame.Address(8));
    Store16(kMessageTaskState, stateNow);
    Store32(kMessageTaskNumber, number);
    Store64(kMessageTaskOwner, Load64(frame.Address(16)));
    Store32(kMessageTaskUser, Load32(frame.Address(24)));
    // Then it takes the place of the old one, part by part
    CopyBytes(kMessageTaskMark, frame.Address(28), 33);
    Call(ctx, base, memory_copy, kMessageTaskHeader, frame.Address(64), 92u);
    Call(ctx, base, memory_copy, kMessageTaskText, frame.Address(156), 7728u);
    Call(ctx, base, memory_copy, kMessageTaskPart1, frame.Address(7884), 628u);
    Call(ctx, base, memory_copy, kMessageTaskPart2, frame.Address(8512), 628u);
    Call(ctx, base, memory_copy, kMessageTaskPart3, frame.Address(9140), 628u);
    Call(ctx, base, memory_copy, kMessageTaskPart4, frame.Address(9768), 628u);
    Store32(kMessageTaskWord, Load32(frame.Address(10396)));
    Call(ctx, base, memory_copy, kMessageTaskEnd, frame.Address(10400), 144u);
    Store32(frame.Address(0), kBaseFunctions);
    if (int16_t(stateNow) == 1 || int16_t(stateNow) == 2 || int16_t(stateNow) == 3)
    {
        // (Never for a new one, whose state is 0; every task ends like this)
        Call(ctx, base, system_task_cancel, frame.Address(0));
    }
    // On the list of those that are sent
    return Call(ctx, base, shared_places_add, kMessageTask);
})

// Ends what is sent to the console's service, and gives its memory back if that is wanted.
//   In:  r3 request
//        r4 mustFree
H3_REPLACE_INT(8239EB28, shared_place_destruct, {
    const uint32_t request = ctx.r3.u32, mustFree = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t state = SignedShort(request + 6);
    Store32(request, kBaseFunctions);
    // Still under way: stops it
    if (state == 1 || state == 2 || state == 3)
        Call(ctx, base, system_task_cancel, request);
    if ((mustFree & 1) != 0)
    {
        const uint32_t library = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, library, 0u, request);
    }
    return request;
})

// Sets the state that all consoles share back, after a game has gone away.
//   In:  r3 whatEnded: one bit for each part
// (name unconfirmed)
H3_REPLACE_INT(8239F7A8, network_step_game_ended, {
    const uint32_t whatEnded = ctx.r3.u32;
    namespace world = h3::native::simulation_world;
    GuestFrame frame(ctx, base, 80);
    const auto SimulationKind = [&] { return Load8(TlsSlot(ctx, kGame) + 20); };
    const auto WorldKind = [&] { return Load32(Load32(kSimulationWorld) + 8); };
    // The objects aren't shared with other consoles any more
    const auto EndSharing = [&] {
        Call(ctx, base, simulation_entities_dispose_from_old_map);
        // Only in matches, and not in a film
        if ((SimulationKind() != simulation::kClient && SimulationKind() != simulation::kHost) || True(Call(ctx, base, game_is_playback)))
            return;
        FillWords(TlsSlot(ctx, tls::kGameEngineGlobals) + 44, kNone, 18);
        const uint32_t search = frame.Address(0);
        BeginObjectSearch(search, kNone);
        while (True(Call(ctx, base, object_iterator_next, search)))
            if (const uint32_t shared = Load32(Load32(search) + 208); shared != kNone)
                Call(ctx, base, object_parts_end_drawing, Load32(search + 20), shared);
    };
    // All groups are left
    if ((whatEnded & 2) != 0)
    {
        if (Load32(kLifeCycleState) == 3)
            Store8(kNetworkFlags, Load8(kNetworkFlags) | 2);
        Call(ctx, base, network_leave_all_sessions);
        if (SimulationKind() == simulation::kLocal && (WorldKind() == world::kLocal || WorldKind() == world::kLocalFilm))
        {
            // It was played alone: nothing was shared, the simulation only stops
            Call(ctx, base, session_stop, Load32(kSimulationWorld));
            Store8(kSimulationIsConnected, 0);
            Store8(kSimulationLostEvents, 0);
        }
        else
        {
            EndSharing();
            // From now on it is a game of this console alone, and the shared objects begin anew
            Call(ctx, base, game_set_simulation_kind, uint32_t(simulation::kLocal));
            Call(ctx, base, simulation_entities_initialize_for_new_map);
        }
    }
    // The kind of the shared game also decides which kind of simulation the game uses (see types/simulation_kinds.h for both lists)
    const auto SetSimulationKind = [&](uint32_t kind) { Call(ctx, base, game_set_simulation_kind, kind); };
    switch (WorldKind())
    {
    case world::kNone:
        SetSimulationKind(simulation::kNone);
        break;
    case world::kLocal:
        SetSimulationKind(simulation::kLocal);
        break;
    case world::kSynchronousHost:
        SetSimulationKind(simulation::kSynchronousServer);
        break;
    case world::kSynchronousClient:
        SetSimulationKind(simulation::kSynchronousClient);
        break;
    case world::kDistributedHost:
        SetSimulationKind(simulation::kHost);
        break;
    case world::kLocalFilm:
    case world::kFilmHost:
    case world::kFilmClient:
        // In a film it stays as it is
        break;
    default:
        SetSimulationKind(simulation::kClient);
        break;
    }
    // +320 of the game says how a film is watched: 0 it is no film, 1 alone, 2 as the host, 3 as a guest
    uint32_t filmKind = 0;
    switch (WorldKind())
    {
    case world::kNone:
    case world::kLocal:
    case world::kSynchronousHost:
    case world::kSynchronousClient:
    case world::kDistributedHost:
    case world::kDistributedClient:
        break;
    case world::kLocalFilm:
        filmKind = 1;
        break;
    default:
        filmKind = WorldKind() == world::kFilmHost ? 2 : 3;
        break;
    }
    Store16(TlsSlot(ctx, kGame) + 320, filmKind);
    // Begin again with everything that the consoles agree about
    Call(ctx, base, session_slots_clear, Load32(kSimulationWorld));
    Call(ctx, base, session_update_console_choice, Load32(kSimulationWatcher), whatEnded);
    Call(ctx, base, simulation_slots_begin, Load32(kSimulationWorld), Signed8(SimulationKind()));
    // In a film the controllers belong to the players in it
    uint32_t left = Call(ctx, base, game_is_playback);
    if (True(left))
        left = Call(ctx, base, controllers_give_to_players, 1u);
    Store8(kSimulationIsStopped, 0);
    return left;
})

// Makes an 8-byte number by chance that isn't 0.
// (name unconfirmed)
H3_REPLACE_INT64(823A1250, random_number_make_not_zero, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    uint32_t isGood = 0;
    // Again as long as it is 0
    do
    {
        Call(ctx, base, random_bytes_make, 8u, frame.Address(0));
        isGood = 1;
        if (Load64(frame.Address(0)) == 0)
            isGood = 0;
    } while (!True(isGood));
    return Load64(frame.Address(0));
})

// Gives the address of a console as text, with as much as is wanted.
//   In:  r3 address: 36 bytes
//        r4 text: goes here
//        r5 textSize
//        r6 withOnline
//        r7 withIdentity
H3_REPLACE_INT(823A1398, network_address_get_text, {
    const uint32_t address = ctx.r3.u32, text = ctx.r4.u32, size = ctx.r5.u32, withOnline = ctx.r6.u32, withIdentity = ctx.r7.u32;
    constexpr uint32_t kPlace = 0x82044224, kTextMAC = 0x82044234, kTextOnlineDDDD = 0x82044258, kTextOnlineIdent = 0x82044274;
    constexpr uint32_t kAddressSize = 36;
    GuestFrame frame(ctx, base, 160);
    // {the address that others see, +4 the one of the service, +8 (2 bytes) its port, +10 the number of the network card (6 bytes), +16 five numbers
    // that make it known there}
    const uint32_t copy = frame.Address(80);
    Call(ctx, base, memory_copy, copy, address, kAddressSize);
    const auto Part = [&](uint32_t at) { return uint32_t(Load8(copy + at)); };
    Call(ctx, base, text_print_limited, text, size, kPlace, Part(0), Part(1), Part(2), Part(3));
    if (True(withIdentity))
    {
        // (The last one is the 9th argument: there are too many for the registers)
        Store32(frame.Address(4), Part(15));
        Call(ctx, base, csnzappendf, text, size, kTextMAC, Part(10), Part(11), Part(12), Part(13), Part(14));
    }
    if (!True(withOnline))
        return text;
    Call(ctx, base, csnzappendf, text, size, kTextOnlineDDDD, Part(4), Part(5), Part(6), Part(7), uint32_t(Load16(copy + 8)));
    if (True(withIdentity))
    {
        const auto Number = [&](uint32_t index) { return Load32(copy + 16 + index * 4); };
        Call(ctx, base, csnzappendf, text, size, kTextOnlineIdent, Number(0), Number(1), Number(2), Number(3), Number(4));
    }
    return text;
})

// Gives the number of a session as text.
//   In:  r3 sessionId: 8 bytes
//   Out: r3 = the text
H3_REPLACE_INT(823A1538, session_id_get_text, {
    const uint32_t sessionId = ctx.r3.u32;
    constexpr uint32_t kSessionIdFormat = 0x8204429C;
    GuestFrame frame(ctx, base, 128);
    // One byte after the other. (The last three wait on the stack, because only eight arguments fit into registers)
    const auto Byte = [&](uint32_t i) { return uint32_t(Load8(sessionId + i)); };
    Store32(frame.Address(20), Byte(7));
    Store32(frame.Address(12), Byte(6));
    Store32(frame.Address(4), Byte(5));
    Call(ctx, base, text_print_limited, kSessionIdText, 32u, kSessionIdFormat, Byte(0), Byte(1), Byte(2), Byte(3), Byte(4));
    return kSessionIdText;
})

// Finds one of the servers of the game for a job, and begins the job. Looks for the servers first, if they aren't known yet.
//   In:  r3 servers: {1 if somebody is here, +1 1 if there may be several jobs for one kind of server, +64 since when the servers are
//                    looked for, +68 when this was called last, +72 how many servers were found, +76 how many the game knows itself,
//                    +80 how often each one has failed, +160 sixteen jobs, +1120 the number of the next job}
//        r4 kindOfServer: 0 to 4
//        r5 jobNumberAt: the number of the new job goes here
//        r6 addressAt: the address of the server goes here
//        r7 portAt: and its port here
//        r8 jobName: a text of up to 47 letters
//   Out: r3 = 0 if it is still under way, 1 if the job has a server now, 2 if it failed
// (name unconfirmed)
H3_REPLACE_INT(823A3070, server_get_for_job, {
    // A job: {its state (0 free, 1 has a server, 2 runs), +4 which kind of server, +8 its number, +12 its name}
    constexpr uint32_t kJobs = 160, kJobSize = 60, kJobCount = 16, kJobHasServer = 1, kJobRuns = 2, kKindsOfServers = 5;
    constexpr uint32_t kUnderWay = 0, kHasServer = 1, kFailed = 2;
    constexpr uint32_t kServerPortCount = 0x82809CDC, kMostServerFailures = 0x82809CE0, kServerSearchAgain = 0x82809CE4;
    const uint32_t jobName = ctx.r8.u32, portAt = ctx.r7.u32, addressAt = ctx.r6.u32, jobNumberAt = ctx.r5.u32;
    const uint32_t kindOfServer = ctx.r4.u32, servers = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);

    // A free place for the job
    uint32_t freeJob = kNone;
    for (uint32_t job = 0; job < kJobCount && freeJob == kNone; ++job)
    {
        if (Load32(servers + kJobs + job * kJobSize) == 0)
            freeJob = job;
    }
    const uint32_t firstPort = Load32(kFirstServerPort), portCount = Load32(kServerPortCount);
    Store32(NetworkRandomSeed(), Load32(NetworkRandomSeed()) * 0x19660D + 0x3C6EF35F);
    const uint32_t random = Load16(NetworkRandomSeed());

    // From here on only one thread at a time
    Call(ctx, base, lock_take, 28u);
    // The settings are still empty: usual numbers
    if (Load32(kFirstServerPort) == 0 && Load32(kServerPortCount) == 0 && Load32(kMostServerFailures) == 0 && Load32(kServerSearchAgain) == 0
        && Load32(kServiceIdleTime) == 0)
    {
        Store32(kFirstServerPort, 1001);
        Store32(kServerPortCount, 2);
        Store32(kMostServerFailures, 3);
        Store32(kServerSearchAgain, 300000);
        Store32(kServiceIdleTime, 60000);
    }

    // Does one of the jobs have this kind of server and this state?
    const auto HasJob = [&](uint32_t kind, uint32_t state) {
        for (uint32_t job = servers + kJobs; job < servers + kJobs + kJobCount * kJobSize; job += kJobSize)
        {
            if (Load32(job + 4) == kind && Load32(job) == state)
                return true;
        }
        return false;
    };
    // Asks for the address of a server of this kind, with one of the ports by chance, and gives the job to it
    const auto BeginJob = [&]() -> uint32_t {
        const uint32_t portsHere = Signed16(portCount + firstPort) - Signed16(firstPort);
        const uint32_t port = uint32_t(uint16_t(((portsHere * random) >> 16) + Signed16(firstPort)));
        if (!True(Call(ctx, base, title_server_get_address, servers, kindOfServer, port, addressAt, portAt)))
            return kFailed;
        const uint32_t job = servers + kJobs + freeJob * kJobSize;
        Store32(job + 4, kindOfServer);
        Store32(job, kJobHasServer);
        Store32(job + 8, Load32(servers + 1120));
        Store32(servers + 1120, Load32(servers + 1120) + 1);
        Call(ctx, base, csstrncpy, job + 12, jobName, 48u);
        Store8(job + 59, 0);
        Store32(jobNumberAt, Load32(job + 8));
        return kHasServer;
    };

    const auto Find = [&]() -> uint32_t {
        // All sixteen jobs are taken
        if (freeJob == kNone)
            return kFailed;
        // This kind of server has a job already that hasn't begun
        if (Load8(servers + 1) == 0 && HasJob(kindOfServer, kJobHasServer))
            return kUnderWay;
        // Has somebody come, or have all gone? Then what is known about the servers doesn't count any more
        const uint32_t isSomebodyHere = Call(ctx, base, any_controller_present);
        if (uint32_t(uint8_t(isSomebodyHere)) != uint32_t(Load8(servers)))
        {
            Call(ctx, base, servers_reset, servers);
            Store8(servers, isSomebodyHere);
        }
        if (!True(Call(ctx, base, any_controller_present)))
            return BeginJob();

        uint32_t wanted = Load32(kServerIsWanted);
        bool isAnyRunning = false;
        for (uint32_t kind = 0; kind < kKindsOfServers; ++kind)
            isAnyRunning = HasJob(kind, kJobRuns) || isAnyRunning;
        // The servers are known, but for a long time now: look for them again, unless a job runs
        if (!isAnyRunning && wanted == 2)
        {
            const uint32_t now = Call(ctx, base, system_milliseconds);
            if (int32_t(now - Load32(servers + 64)) >= int32_t(Load32(kServerSearchAgain)))
            {
                Call(ctx, base, servers_reset, servers);
                wanted = 0;
            }
        }
        // 0: nobody has looked for the servers yet, so begin with it. None has failed so far
        if (wanted == 0)
        {
            Store32(kServerIsWanted, 1);
            Call(ctx, base, memory_fill, servers + 80, 0u, 80u);
            const uint32_t now = Call(ctx, base, system_milliseconds);
            Store32(servers + 64, now);
            return kUnderWay;
        }
        // 1: still looking for them
        if (wanted == 1)
            return kUnderWay;
        // Another number: it didn't work. Close what is open; only the servers that the game knows itself are left
        if (wanted != 2)
        {
            Store32(kServerIsWanted, 0);
            const uint32_t state = Load32(kServerQueueState);
            if (state == 2 || state == 3)
                Call(ctx, base, server_connections_reset);
            Call(ctx, base, server_connections_clear, servers);
            const uint32_t ownCount = Load32(servers + 76);
            Store32(servers + 72, 0);
            return int32_t(ownCount) > 0 ? BeginJob() : kFailed;
        }
        // 2: they were found
        const uint32_t foundCount = Load32(Load32(kServerQueue) + 3344);
        Store32(servers + 76, 0);
        Store32(servers + 72, foundCount);
        const uint32_t answer = BeginJob();
        // None of them has an address: close what is open, and look for them again the next time
        if (answer == kFailed)
        {
            Store32(kServerIsWanted, 0);
            const uint32_t state = Load32(kServerQueueState);
            if (state == 2 || state == 3)
                Call(ctx, base, server_connections_reset);
            Call(ctx, base, server_connections_clear, servers);
        }
        return answer;
    };
    const uint32_t answer = Find();

    // Remember when this was, and let the other threads in
    const uint32_t now = Call(ctx, base, system_milliseconds);
    Store32(servers + 68, now);
    Add(base, kLockCount, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLock);
    return answer;
})

// Sets up everything for the network: the connections, all kinds of messages, the groups, the values that are shared, and the files.
//   In:  r3 first: only given back
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(823A3CB8, networking_initialize, {
    // For each kind of message: its name, and the functions that write and read it
    constexpr uint32_t kTextParametersUpdate = 0x82045EB4, kParametersUpdateWrite = 0x823F2EF0, kParametersUpdateRead = 0x823F2FB0;
    constexpr uint32_t kTextParametersRequest = 0x82045EC8, kParametersRequestWrite = 0x823F2FB8, kParametersRequestRead = 0x823F3050;
    constexpr uint32_t kTextViewEstablishment = 0x82045EDC, kViewEstablishmentWrite = 0x823F3058, kViewEstablishmentRead = 0x823F30F0;
    constexpr uint32_t kTextPlayerAcknowledge = 0x82045EF0, kPlayerAcknowledgeWrite = 0x823F3278, kPlayerAcknowledgeRead = 0x823F32E8;
    constexpr uint32_t kTextGameResults = 0x82045F98, kGameResultsWrite = 0x823F3F50, kGameResultsRead = 0x823F3F98;
    constexpr uint32_t kTextTest = 0x8203D600, kTestWrite = 0x823F4038, kTestRead = 0x823F4078;
    constexpr uint32_t kMessageKindBytes = 36, kAllMessageKindsBytes = 1656, kAllValueKindsBytes = 1504;
    // Function tables of things that are made here
    constexpr uint32_t kFileRequestFunctions = 0x82044674, kServerSearchFunctions = 0x82045C54, kStatisticsRequestFunctions = 0x82047090;
    // Told when a level begins and ends
    constexpr uint32_t kNetworkingBeginLevel = 0x823A4B10, kNetworkingEndLevel = 0x823A4B38;
    // More places in memory
    constexpr uint32_t kNetworkWord2 = 0x8279E8A8, kOwnNumbers = 0x82806470, kSpeedSettings = 0x828087B4, kSpeedHistorySize = 0x8280A2E0;
    constexpr uint32_t kServerAddresses = 0x8280A30C, kLocalSearchLinks = 0x8280A394, kSessionManager = 0x828C4484, kReportNumber = 0x82F28470;
    constexpr uint32_t kReportUser = 0x82F28D44, kReportSessions = 0x82F28D80, kSavesBeginTime = 0x83090D50;
    constexpr uint32_t kVersion = 0x830C8B98, kTextTracked = 0x82046DA8, kVersionFirst = 47, kVersionSecond = 0x2E4F;
    constexpr uint32_t kSessionCount = 3, kSessionBytes = 0x68378, kUsers = 4, kReportUserBytes = 392, kOwnNumberBytes = 72;
    constexpr uint32_t kServerAddressCount = 16, kRateBytes = 216, kRatePeriod = 2000;  // milliseconds
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if (Load8(kNetworkIsReady) != 0)
        return ctx.r3.u32;
    const auto Clear = [&](uint32_t at, uint32_t size) { Call(ctx, base, memory_fill, at, 0u, size); };
    // Tells the network which message has this number: {(byte) it is there, +4 its name, +8 0, +12 the smallest and +16 the largest size, +20
    // the function that writes it, +24 the one that reads it, +28 and +32 two more, not used here}
    const auto AddMessage = [&](uint32_t number, uint32_t name, uint32_t size, uint32_t write, uint32_t read) {
        const uint32_t kind = Load32(kNetworkMessageTypes) + number * kMessageKindBytes;
        Store32(kind + 4, name);
        Store32(kind + 8, 0);
        Store32(kind + 12, size);
        Store32(kind + 16, size);
        Store32(kind + 20, write);
        Store32(kind + 24, read);
        Store32(kind + 28, 0);
        Store32(kind + 32, 0);
        Store8(kind, 1);
    };

    // The usual settings, and the memory for all of it
    Call(ctx, base, network_settings_set_defaults);
    Store32(kNetworkWord2, 2);
    const uint32_t hasMemory = Call(ctx, base, network_memory_allocate);
    if (!True(hasMemory))
        return hasMemory;

    // The way out of this console, with four counters of how much is sent
    const uint32_t links = Load32(kNetworkLinks);
    for (uint32_t i = 0; i < 4; ++i)
        Call(ctx, base, rate_counter_initialize, links + 32 + i * kRateBytes, kRatePeriod);
    if (Load8(kNetworkCanBeUsed) != 0 && Load8(kNetworkHasBegun) != 0)
        Call(ctx, base, network_ports_open, links);
    Store8(links, 1);

    // All kinds of messages, in the order of their numbers
    Clear(Load32(kNetworkMessageTypes), kAllMessageKindsBytes);
    Call(ctx, base, network_message_types_register_out_of_band, Load32(kNetworkMessageTypes));
    Call(ctx, base, network_message_types_register_connect, Load32(kNetworkMessageTypes));
    Call(ctx, base, network_message_types_register_session_protocol, Load32(kNetworkMessageTypes));
    Call(ctx, base, network_message_types_register_session_membership, Load32(kNetworkMessageTypes));
    AddMessage(34, kTextParametersUpdate, 6176, kParametersUpdateWrite, kParametersUpdateRead);
    AddMessage(35, kTextParametersRequest, 6160, kParametersRequestWrite, kParametersRequestRead);
    AddMessage(36, kTextViewEstablishment, 76, kViewEstablishmentWrite, kViewEstablishmentRead);
    AddMessage(37, kTextPlayerAcknowledge, 136, kPlayerAcknowledgeWrite, kPlayerAcknowledgeRead);
    Call(ctx, base, network_message_types_register_simulation_synchronous, Load32(kNetworkMessageTypes));
    AddMessage(43, kTextGameResults, 0x63E0, kGameResultsWrite, kGameResultsRead);
    AddMessage(45, kTextTest, 8, kTestWrite, kTestRead);

    // The gate for messages, and the part that does what a message asks for, get to know the others
    const uint32_t gate = Load32(kNetworkMessageGates), handler = Load32(kNetworkMessageHandler);
    Store32(gate + 8, Load32(kNetworkLinks));
    Store32(Load32(kNetworkLinks) + 24, gate);
    Store32(gate + 12, Load32(kNetworkMessageTypes));
    Store8(gate + 20, 0);
    Store8(gate + 4, 1);
    Store32(handler + 4, Load32(kNetworkLinks));
    Store32(handler + 8, Load32(kNetworkMessageTypes));
    Store32(handler + 12, gate);
    Store32(gate + 16, handler);
    Store32(handler + 16, 0);
    Store32(handler + 20, 0);
    Store8(handler, 1);
    // The connections themselves, on top of all this
    const uint32_t hasConnections = Call(ctx, base, connections_construct, Load32(kNetworkConnections), 0u, Load32(kNetworkMessageTypes),
        Load32(kNetworkMessageGates), Load32(kNetworkMessageHandler), kConnectionSettings);
    Store32(Load32(kNetworkMessageHandler) + 16, Load32(kNetworkConnections));
    // The kinds of values that a session shares
    Clear(Load32(kNetworkValueTypes), kAllValueKindsBytes);
    Call(ctx, base, session_parameter_types_register, Load32(kNetworkValueTypes));
    Store32(kParameterTypes, Load32(kNetworkValueTypes));

    // These can go wrong. Then the ones behind it aren't made
    const auto MakeSessions = [&] {
        // The list of the three sessions, empty at first. The part that handles messages needs it, too
        const uint32_t sessions = Load32(kNetworkSessions);
        if (True(hasConnections))
            SetToZero(sessions, kSessionCount * 4);
        Store32(kSessionManager, sessions);
        Store32(Load32(kNetworkMessageHandler) + 20, sessions);
        if (!True(hasConnections))
            return false;
        // The first two are for parties (kind 1), the third is for a group in a match (kind 2)
        for (uint32_t i = 0; i < kSessionCount; ++i)
            if (!True(Call(ctx, base, session_construct_with_members, Load32(kNetworkObservers) + i * kSessionBytes, i, i == 2 ? 2u : 1u,
                    Load32(kNetworkMessageGates), Load32(kNetworkConnections), Load32(kNetworkSessions))))
                return false;
        return true;
    };
    const auto MakeOnlineParts = [&] {
        if (!True(Call(ctx, base, user_files_initialize)))
            return false;
        // The search for games in the local network
        Store32(kLocalSearchLinks, Load32(kNetworkLinks));
        Store32(kLocalSearchMessages, Load32(kNetworkMessageGates));
        Store8(kLocalSearch, 1);
        Clear(kOnlineCache, 0xC6C8);
        Store8(kOnlineCache, 1);
        SetToZero(kNearbyWhere, 28);
        // The states that a console goes through with a match work on the second and the third session
        const uint32_t sessionValues = Load32(kNetworkObservers);
        if (!True(Call(ctx, base, life_cycle_initialize, Load32(kNetworkConnections), 0u, 0u, sessionValues + kSessionBytes,
                sessionValues + kSessionBytes * 2)))
            return false;
        // What this console tells the others about itself: nothing yet
        Clear(kOwnReports, 2496);
        Store32(kReportSessions, Load32(kNetworkSessions));
        Store8(kOwnReports, 1);
        Store16(kReportNumber, 0xFFFF);
        Store16(kReportPlaylist, 0xFFFF);
        Store32(kReportProblem, 0);
        Store32(kReportUser, kNone);
        for (uint32_t i = 0; i < kUsers; ++i)
            Store32(kOwnUserTeam + i * kReportUserBytes, kNone);
        // What is kept about the network, and since when
        Clear(kNetworkSaves, 9512);
        Store8(kNetworkSaves, 1);
        Clear(kNetworkSavesUsers, 9344);
        Store32(kNetworkSavesKind, 1);
        Store32(kNetworkSavesKindSecond, 2);
        Store16(kNetworkSavesPlaylist, 0xFFFF);
        Store32(kNetworkSavesVersionSecond, kNone);
        Store32(kNetworkSavesVersion, kNone);
        Store32(kSavesBeginTime, h3::native::game::Now(ctx, base));
        // Nobody has asked for the history of a player yet
        Clear(kHistoryRequest, 408);
        Store32(kHistoryUser, kNone);
        Store8(kHistoryRequest, 1);
        // The part that watches how fast the connection is
        const uint32_t connections = Load32(kNetworkConnections);
        Store32(kNetworkSpeed, connections);
        Store32(kNetworkSpeedSettings, kSpeedSettings);
        Store8(kNetworkSpeedIsKnown, 0);
        Store8(kNetworkSpeedIsNoted, 0);
        Store32(kNetworkSpeedCounts, kNone);
        Store32(kSpeedHistorySize, 16);
        Store32(kNetworkSpeedHistory, connections + 0x21D90);
        Store8(kNetworkQuality, 1);
        return True(Call(ctx, base, found_games_construct));
    };
    // If something didn't work, all of it is taken down again
    if (!MakeSessions() || !MakeOnlineParts())
        return Call(ctx, base, networking_dispose);

    // The network is told when a level begins and ends: one more in the list of those who are told
    const uint32_t partAt = Load32(kNetworkPartCount) * 4;
    Store32(kNetworkStartFunctions + partAt, kNetworkingBeginLevel);
    Store32(kNetworkStopFunctions + partAt, kNetworkingEndLevel);
    Store32(kNetworkResetFunctions + partAt, 0);
    Store32(kNetworkPartValues + partAt, 0);
    Store32(kNetworkPartCount, Load32(kNetworkPartCount) + 1);

    // The request for statistics, if there is memory for it
    Store32(kStatisticsAreReady, 0);
    Store32(kStatisticsRequest, 0);
    const uint32_t request = Call(ctx, base, shared_heap_allocate, 4120u);
    if (request != 0)
    {
        Store16(request + 4, 0);
        Store16(request + 6, 0);
        Store32(request, kStatisticsRequestFunctions);
    }
    Store32(kStatisticsRequest, request);
    Store8(kStatisticsAreReady, 1);
    Call(ctx, base, stats_tasks_initialize);
    Call(ctx, base, session_searches_initialize);
    // Four random numbers of 64 bits that belong to this console, never 0. The two bytes 12 before say that they are there
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t number = kOwnNumbers + i * kOwnNumberBytes;
        Call(ctx, base, random_bytes_make, 8u, number);
        if (Load64(number) == 0)
            Store64(number, 3);
        Store8(number - 12, 1);
        Store8(number - 11, 1);
    }
    Clear(kSigningKeys, 128);

    // Files from the server: the list of them is asked for right away
    Call(ctx, base, web_requests_reset);
    const uint32_t settings = Call(ctx, base, network_settings_get);
    if (settings != 0)
    {
        Store32(settings, 0);
        Store32(settings + 4, 0);
        Call(ctx, base, wanted_file_construct, settings + 524, settings + 2204, 0x3AA1u);
        Store32(settings + 17216, Load32(settings + 2200));
        Store32(settings + 17220, 0);
        Store32(settings + 17224, 0);
        Store32(settings + 524, kFileRequestFunctions);
        Store32(settings + 2188, 2);
        Clear(settings + 17228, 3456);
        Call(ctx, base, file_manifest_request, settings);
    }
    Call(ctx, base, web_cache_initialize, kWebCache);
    Call(ctx, base, voice_initialize);
    // The service that knows the servers of the game, if there is memory for it: nothing is asked, no server is known
    Clear(kServerQueue, 140);
    const uint32_t service = Call(ctx, base, shared_heap_allocate, 3348u);
    if (service != 0)
    {
        Store16(service + 4, 0);
        Store16(service + 6, 0);
        Store32(service + 8, kNone);
        Store32(service + 3340, 0);
        Store32(service + 3344, 0);
        Store32(service, kServerSearchFunctions);
    }
    Store32(kServerQueue, service);
    for (uint32_t i = 0; i < kServerAddressCount; ++i)
    {
        Store8(kServerAddresses + i * 8, 0);
        Store32(kServerAddresses + i * 8 + 4, 0);
    }
    Store8(kGamercardIsShown, 0);
    Store8(kIsShownTold, 0);
    Store32(kGameDetailsState, 0);
    Store32(kRecordRequest, 0);
    // Tell the system that this is a program that uses the network, and make the text with the number of the version
    Call(ctx, base, XEnableGuestSignin, 1u);
    Call(ctx, base, text_print_256, kVersion, kTextTracked, kVersionFirst, kVersionSecond);

    // It all worked. How fast is the connection? Then tell each part that has asked for it
    Store8(kNetworkSpeedIsKnown, 0);
    Store8(Load32(kNetworkSpeed) + 138761, 0);
    Call(ctx, base, network_send_speed_update);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(kNetworkPartCount)); ++i)
        if (const uint32_t function = Load32(kNetworkPartValues - 32 + i * 4); function != 0)
            CallIndirect(ctx, base, function, Load32(kNetworkPartValues + i * 4));
    Store8(kNetworkIsReady, 1);
    return ctx.r3.u32;
})

// Gives all numbers that say how the network works their usual values: how long to wait, how much to send, and how important things are.
//   Out: r3 = the list of matches for each level, a leftover
H3_REPLACE_INT(823A5518, network_settings_set_defaults, {
    constexpr uint32_t k8192 = 0x8200099C, k0_083333336 = 0x820009E8, k0_3 = 0x82022518, k0_05 = 0x82022838, k10 = 0x82022850, k3 = 0x820242D4,
        k0_25 = 0x82033BC0, k6 = 0x820397E4, k0_32 = 0x82058668, k2_9999 = 0x82058790, k0_62 = 0x82058794, k0_84 = 0x82058798, k9216 = 0x8205879C,
        k30720 = 0x820587A0, k40960 = 0x820587A4, kSettingAt4 = 0x828087AC, kSettingAt8 = 0x828087B0, kSettingAt12 = 0x828087B4,
            kSettingAt16 = 0x828087B8,
        kSettingAt20 = 0x828087BC, kSettingAt24 = 0x828087C0, kSettingAt28 = 0x828087C4, kSettingAt32 = 0x828087C8, kSettingAt36 = 0x828087CC,
            kSettingAt40 = 0x828087D0,
        kSettingAt44 = 0x828087D4, kHostWaitInMenus = 0x828087D8, kHostWaitOther = 0x828087DC, kHostWaitOfMatch = 0x828087E0, kHostPause = 0x828087E4,
        kSettingAt64 = 0x828087E8, kSettingAt85 = 0x828087FD, kSettingAt86 = 0x828087FE, kSettingAt87 = 0x828087FF, kSettingAt88 = 0x82808800,
            kSettingAt89 = 0x82808801,
        kSettingAt90 = 0x82808802, kSettingAt91 = 0x82808803, kSettingAt92 = 0x82808804, kSettingAt93 = 0x82808805, kSettingAt94 = 0x82808806,
            kSettingAt95 = 0x82808807,
        kSettingAt96 = 0x82808808, kSettingAt97 = 0x82808809, kSettingAt98 = 0x8280880A, kSettingAt99 = 0x8280880B, kSettingAt100 = 0x8280880C,
            kSettingAt101 = 0x8280880D,
        kSettingAt102 = 0x8280880E, kSettingAt103 = 0x8280880F, kSettingAt105 = 0x82808811, kSettingAt106 = 0x82808812, kSettingAt107 = 0x82808813,
            kSettingAt116 = 0x8280881C,
        kSettingAt120 = 0x82808820, kSettingAt124 = 0x82808824, kSettingAt128 = 0x82808828, kSettingAt132 = 0x8280882C, kSettingAt136 = 0x82808830,
            kSettingAt140 = 0x82808834,
        kSettingAt144 = 0x82808838, kSettingAt148 = 0x8280883C, kSettingAt152 = 0x82808840, kSettingAt156 = 0x82808844, kSettingAt160 = 0x82808848,
            kSettingAt164 = 0x8280884C,
        kSettingAt168 = 0x82808850, kSettingAt172 = 0x82808854, kSettingAt176 = 0x82808858, kSettingAt180 = 0x8280885C, kSettingAt184 = 0x82808860,
            kSettingAt188 = 0x82808864,
        kSettingAt192 = 0x82808868, kSettingAt196 = 0x8280886C, kSettingAt200 = 0x82808870, kSettingAt204 = 0x82808874, kSettingAt208 = 0x82808878,
            kSettingAt212 = 0x8280887C,
        kSettingAt216 = 0x82808880, kSettingAt220 = 0x82808884, kSettingAt224 = 0x82808888, kSettingAt228 = 0x8280888C, kSettingAt232 = 0x82808890,
            kSettingAt236 = 0x82808894,
        kSettingAt240 = 0x82808898, kSettingAt244 = 0x8280889C, kSettingAt248 = 0x828088A0, kSettingAt252 = 0x828088A4, kSettingAt256 = 0x828088A8,
            kSettingAt260 = 0x828088AC,
        kSettingAt264 = 0x828088B0, kSettingAt268 = 0x828088B4, kSettingAt272 = 0x828088B8, kSettingAt276 = 0x828088BC, kSettingAt280 = 0x828088C0,
            kSettingAt284 = 0x828088C4,
        kSettingAt288 = 0x828088C8, kSettingAt292 = 0x828088CC, kSettingAt296 = 0x828088D0, kSettingAt300 = 0x828088D4, kSettingAt304 = 0x828088D8,
            kSettingAt308 = 0x828088DC,
        kSettingAt312 = 0x828088E0, kSettingAt316 = 0x828088E4, kSettingAt396 = 0x82808934, kSettingAt532 = 0x828089BC, kVersions = 0x828089D4,
        kSettingAt560 = 0x828089D8, kSettingAt564 = 0x828089DC, kSettingAt568 = 0x828089E0, kSettingAt572 = 0x828089E4, kSettingAt580 = 0x828089EC,
        kSettingAt584 = 0x828089F0, kSettingAt588 = 0x828089F4, kSettingAt596 = 0x828089FC, kSettingAt604 = 0x82808A04, kSettingAt624 = 0x82808A18,
        kSettingAt636 = 0x82808A24, kSecondsToVote = 0x82808A28, kSettingAt644 = 0x82808A2C, kSecondsAfterVeto = 0x82808A30,
            kSecondsToBegin = 0x82808A34,
        kSecondsWithoutVeto = 0x82808A38, kMostBadGames = 0x82808A5C, kSettingAt696 = 0x82808A60, kSettingAt700 = 0x82808A64,
            kSettingAt704 = 0x82808A68,
        kMostQueries = 0x82808A70, kSettingAt716 = 0x82808A74, kSettingAt720 = 0x82808A78, kSettingAt724 = 0x82808A7C, kSettingAt728 = 0x82808A80,
        kSettingAt732 = 0x82808A84, kSettingAt736 = 0x82808A88, kSettingAt740 = 0x82808A8C, kSettingAt744 = 0x82808A90, kSettingAt748 = 0x82808A94,
        kSettingAt752 = 0x82808A98, kSettingAt756 = 0x82808A9C, kSettingAt760 = 0x82808AA0, kSettingAt764 = 0x82808AA4, kSettingAt768 = 0x82808AA8,
        kSettingAt772 = 0x82808AAC, kSettingAt776 = 0x82808AB0, kSettingAt780 = 0x82808AB4, kSettingAt784 = 0x82808AB8, kSettingAt788 = 0x82808ABC,
        kSettingAt792 = 0x82808AC0, kSettingAt796 = 0x82808AC4, kSettingAt800 = 0x82808AC8, kSettingAt804 = 0x82808ACC, kFirstSteps = 0x82808ADC,
        kSkillFrom = 0x82808AE8, kRankFrom = 0x82808AF0, kRankTo = 0x82808AF4, kSecondSteps = 0x82808B00,
        kRankWidest = 0x82808B14, kSettingAt880 = 0x82808B18, kSettingAt884 = 0x82808B1C, kSettingAt888 = 0x82808B20, kSettingAt892 = 0x82808B24,
        kSettingAt896 = 0x82808B28, kSettingAt900 = 0x82808B2C, kSettingAt904 = 0x82808B30, kSettingAt908 = 0x82808B34, kSettingAt912 = 0x82808B38,
        kSettingAt916 = 0x82808B3C, kSpeedWhenOff = 0x82808B4C, kSettingAt948 = 0x82808B5C, kSettingAt960 = 0x82808B68, kSettingAt964 = 0x82808B6C,
        kSettingAt968 = 0x82808B70, kSettingAt972 = 0x82808B74, kIdleSeconds = 0x82808B7C, kEventMilliseconds = 0x82809574,
            kViewImportance = 0x82809578,
        kInputMilliseconds = 0x8280957C, kInputImportance = 0x82809580, kLateInputBase = 0x82809584, kLateInputFactor = 0x82809588,
        kEarlyInputBase = 0x8280958C, kEarlyInputFactor = 0x82809590, kSpeedLimit = 0x82809594, kSettingAt3568 = 0x82809598,
        kTimeBetweenJoinRequests = 0x8280959C, kConnectMilliseconds = 0x828095A0, kJoinMilliseconds = 0x828095A4, kSettingAt3584 = 0x828095A8,
        kSettingAt3588 = 0x828095AC, kTimeBetweenLeaveRequests = 0x828095B0, kSettingAt3600 = 0x828095B8, kLeaveMilliseconds = 0x828095C8,
        kLeaveAtOnceMilliseconds = 0x828095CC, kElectionTime = 0x828095D4, kAnswerMilliseconds = 0x828095E0, kSettingAt3644 = 0x828095E4,
        kElectionMilliseconds = 0x828095E8, kSettingAt3660 = 0x828095F4, kDropsSilent = 0x828095F8, kSettingAt4720 = 0x82809A18,
            kSettingAt4724 = 0x82809A1C,
        kSettingAt4728 = 0x82809A20, kSettingAt4732 = 0x82809A24, kFirstPacketSpeed = 0x82809A28, kOldestPacket = 0x82809A2C,
            kLostAfterPackets = 0x82809A30,
        kForgetMilliseconds = 0x82809A34, kSettingAt4752 = 0x82809A38, kSettingAt4784 = 0x82809A58, kSettingAt4788 = 0x82809A5C,
            kSettingAt4796 = 0x82809A64,
        kSettingAt4800 = 0x82809A68, kSettingAt4804 = 0x82809A6C, kSettingAt4808 = 0x82809A70, kSettingAt4812 = 0x82809A74,
            kSettingAt4816 = 0x82809A78,
        kSettingAt4820 = 0x82809A7C, kSettingAt4828 = 0x82809A84, kSettingAt4836 = 0x82809A8C, kSettingAt4860 = 0x82809AA4,
            kSettingAt4864 = 0x82809AA8,
        kSettingAt4868 = 0x82809AAC, kSettingAt4872 = 0x82809AB0, kSettingAt4876 = 0x82809AB4, kSettingAt4880 = 0x82809AB8,
            kSettingAt4884 = 0x82809ABC,
        kBootsAllowed = 0x82809AC4, kSettingAt4904 = 0x82809AD0, kSettingAt4908 = 0x82809AD4, kSettingAt5404 = 0x82809CC4,
            kServerPortCount = 0x82809CDC,
        kMostServerFailures = 0x82809CE0, kServerSearchAgain = 0x82809CE4, kSettingAt5700 = 0x82809DEC, kSettingAt5701 = 0x82809DED,
            kSettingAt5702 = 0x82809DEE;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // Nothing at first
    Call(ctx, base, memory_fill, kNetworkSettings, 0u, 5704u);
    // Most of these numbers aren't understood yet: kSettingAt4 is the one 4 bytes after the first, and so on. Those with a real
    // name are explained where they are used
    Store32(kNetworkSettings, 3600000);
    Store32(kSettingAt4, 5000);
    const double quarter = Real(k0_25);
    StoreFloat(kSettingAt12, quarter);
    Store32(kSettingAt8, 5000);
    const double half = Real(kHalf);
    StoreFloat(kSettingAt32, half);
    Store32(kSettingAt16, 2);
    // The first group of numbers
    Store32(kSettingAt20, 0x5000);
    Store32(kSettingAt24, 0xC800);
    Store32(kSettingAt28, 300000);
    Store32(kSettingAt36, 5);
    Store32(kSettingAt40, 0x10000);
    Store32(kSettingAt44, 0x8000);
    Store32(kHostWaitInMenus, 30000);
    Store32(kHostWaitOther, 30000);
    Store32(kHostWaitOfMatch, 30000);
    Store32(kHostPause, 60000);
    Store32(kSettingAt64, 1);
    // How good a console must be for a host, and what counts for that
    Store32(kQualityLeastRating, 0);
    Store32(kQualityLeastConsoles, 0);
    Store32(kQualityLeastRatingOther, 0);
    Store32(kQualityLeastConsolesOther, 1);
    Store8(kQualityDelayPoints, 0);
    // Small numbers, one byte each
    Store8(kSettingAt85, 15);
    Store8(kSettingAt86, 15);
    Store8(kSettingAt87, 14);
    Store8(kSettingAt88, 13);
    Store8(kSettingAt89, 12);
    Store8(kSettingAt90, 11);
    Store8(kSettingAt91, 10);
    Store8(kSettingAt92, 9);
    Store8(kSettingAt93, 8);
    Store8(kSettingAt94, 7);
    Store8(kSettingAt95, 6);
    Store8(kSettingAt96, 5);
    Store8(kSettingAt97, 4);
    Store8(kSettingAt98, 3);
    Store8(kSettingAt99, 2);
    Store8(kSettingAt100, 1);
    Store8(kSettingAt101, 0);
    Store8(kSettingAt102, 0);
    Store8(kSettingAt103, 0);
    // Points for the kinds of network, and how much each kind of points counts
    Store8(kQualityNetworkPoints, 3);
    Store8(kSettingAt105, 2);
    Store8(kSettingAt106, 1);
    Store8(kSettingAt107, 0);
    Store32(kQualityWeights, 0x10000000);
    // Limits and factors, one after the other
    Store32(kSettingAt116, 1);
    Store32(kSettingAt120, 0);
    Store32(kSettingAt124, 0);
    Store32(kSettingAt128, 0);
    Store32(kSettingAt132, 0);
    Store32(kSettingAt136, 0);
    Store32(kSettingAt140, 0x100000);
    Store32(kSettingAt144, 0x10000);
    Store32(kSettingAt148, 0);
    Store32(kSettingAt152, 0);
    Store32(kSettingAt156, 0x1000000);
    Store32(kSettingAt160, 0);
    Store32(kSettingAt164, 0x10000000);
    Store32(kSettingAt168, 1);
    Store32(kSettingAt172, 0x1000000);
    Store32(kSettingAt176, 256);
    Store32(kSettingAt180, 16);
    Store32(kSettingAt184, 4096);
    Store32(kSettingAt188, 4);
    Store32(kSettingAt192, 0);
    Store32(kSettingAt196, 2);
    Store32(kSettingAt200, 0x10000);
    Store32(kSettingAt204, 0x100000);
    Store32(kSettingAt208, 0);
    Store32(kSettingAt212, 0);
    Store32(kSettingAt216, 0x10000000);
    Store32(kSettingAt220, 1);
    Store32(kSettingAt224, 0x1000000);
    Store32(kSettingAt228, 2048);
    Store32(kSettingAt232, 128);
    Store32(kSettingAt236, 0x8000);
    Store32(kSettingAt240, 4);
    Store32(kSettingAt244, 8);
    const double mostGrowBase = Real(k40960);
    const double mostGrowStep = Real(k30720);
    // Pairs of a lowest and a highest number of bytes, and how fast they grow
    const double leastGrowBase = Real(k8192);
    const double leastGrowStep = Real(k9216);
    Store32(kSettingAt248, 2);
    const double oneTwelfth = Real(k0_083333336);
    Store32(kSettingAt252, 0x80000);
    Store32(kSettingAt256, 0x200000);
    Store32(kSettingAt260, 16);
    Store32(kSettingAt264, 0);
    Store32(kSettingAt268, 0x10000000);
    Store32(kSettingAt272, 1);
    Store32(kSettingAt276, 0);
    Store32(kSettingAt280, 0);
    Store32(kSettingAt284, 16);
    Store32(kSettingAt288, 4096);
    Store32(kSettingAt292, 4);
    Store32(kSettingAt296, 0);
    Store32(kSettingAt300, 2);
    Store32(kSettingAt304, 0x10000);
    Store32(kSettingAt308, 0x100000);
    Store32(kSettingAt312, 0);
    Store32(kSettingAt316, 0x1000000);
    Store32(kQualityStepFirst, 5);
    Store32(kQualityStepSecond, 10);
    uint32_t speedStep = 0;
    uint32_t stepEntry = kSettingAt396;
    // A table with a row for each step of the speed
    do
    {
        // The first two steps send nothing, the next two a fixed number of bytes, then it grows evenly up to a full step
        uint32_t mostBytes = 0;
        uint32_t mostBytesB = 0;
        if (int32_t(speedStep) > 1)
        {
            if (int32_t(speedStep) < 4)
            {
                Store32(frame.Address(0), 8192);
                Store32(frame.Address(4), 0xA000);
            }
            else
            {
                const uint32_t stepsAbove = speedStep - 4;
                Store64(frame.Address(8), uint64_t(int64_t(int32_t(stepsAbove))));
                const double part = Single(ToReal(stepsAbove) * oneTwelfth);
                Store32(frame.Address(0), ToWhole(Single(Single(part * leastGrowStep + leastGrowBase) + half)));
                Store32(frame.Address(4), ToWhole(Single(Single(part * mostGrowStep + mostGrowBase) + half)));
            }
            // As a sum of all steps before, with some bytes to begin with
            const uint32_t stepsBefore = speedStep - 1;
            mostBytes = stepsBefore * Load32(frame.Address(4)) + 0xF000;
            mostBytesB = stepsBefore * Load32(frame.Address(0)) + 0x3C00;
        }
        if (int32_t(speedStep) > 0)
            Store32(stepEntry - 68, mostBytesB);
        Store32(stepEntry, mostBytesB);
        Store32(stepEntry + 68, mostBytes);
        speedStep = speedStep + 1;
        stepEntry = stepEntry + 4;
    } while (stepEntry <= 0x82808974u);
    const double oneTwentieth = Real(k0_05);
    Store32(kSettingAt532, 8);
    // How fast a host must be able to send. Below the "good" numbers it still counts as slow
    Store32(kHostLeastBandwidth, 0x20000);
    StoreFloat(kSettingAt604, quarter);
    Store32(kHostLeastRate, 0x20000);
    StoreFloat(kSettingAt756, half);
    Store32(kHostBandwidthStep, 0x2800);
    StoreFloat(kSearchSkillFrom, oneTwentieth);
    Store32(kHostGoodBandwidth, 0x40000);
    StoreFloat(kSearchSkillTo, half);
    Store32(kHostGoodRate, 0x40000);
    // Sizes of the buffers and times in milliseconds
    Store32(kVersions, 0x20000);
    Store32(kSettingAt560, 0x20000);
    Store32(kSettingAt564, 0x3000);
    Store32(kSettingAt572, 10000);
    Store32(kSettingAt568, 30000);
    Store32(kJoiningLimit, 30000);
    Store32(kSettingAt580, 100);
    Store32(kSettingAt584, 100);
    Store32(kSettingAt588, 0x10000);
    Store32(kJoiningLimitOther, 10000);
    Store32(kSettingAt596, 180);
    Store8(kHostMustBeOpen, 0);
    Store32(kPreparingLimit, 5000);
    Store32(kSearchEnoughGames, 10);
    Store32(kSearchQuietTime, 4000);
    Store32(kSearchSeconds, 600);
    Store32(kSearchLeastTime, 25000);
    Store32(kSettingAt624, 15000);
    Store32(kGatheringMessageTime, 3000);
    Store8(kSettingAt636, 1);
    Store32(kSecondsToVote, 10);
    // The same limit for each kind
    Store32(kSettingAt644, 5);
    Store32(kSecondsAfterVeto, 5);
    Store32(kSecondsToBegin, 5);
    Store32(kSecondsWithoutVeto, 5);
    Store32(kEndOfMatchSeconds, 30);
    Store32(kRegisteringSeconds, 60);
    Store32(kRegisteredSeconds, 30);
    Store8(kResultsLeadToLobby, 0);
    Store32(kResultsSeconds, 5);
    // Times, most of them in milliseconds
    Store32(kConnectionWarningSeconds, 0x3840);
    Store32(kAfterMatchLimit, 4000);
    Store32(kAfterMatchLimitGuest, 8000);
    Store32(kMostBadGames, 250);
    Store32(kSettingAt696, 0x10000);
    const double six = Real(k6);
    // How a match is searched for: the parts of a second and the percent of the players
    Store32(kSettingAt700, 20000);
    Store32(kSettingAt704, 5000);
    Store32(kSearchMostAsked, 1);
    Store32(kMostQueries, 5);
    Store32(kSettingAt716, 10);
    Store32(kSettingAt720, 15);
    Store32(kSettingAt724, 75);
    Store32(kSettingAt728, 50);
    Store32(kSettingAt732, 30);
    Store32(kSettingAt736, 25);
    Store32(kSettingAt740, 30);
    Store32(kSettingAt744, 25);
    Store32(kSettingAt748, 2);
    Store32(kSettingAt752, 50);
    Store32(kSettingAt760, 50);
    Store32(kSettingAt764, 3);
    Store32(kSettingAt768, 50);
    Store32(kSettingAt772, 10);
    Store32(kSettingAt776, 10);
    Store32(kSettingAt780, 10);
    Store32(kSettingAt784, 10);
    Store32(kSettingAt788, 10);
    Store32(kSettingAt792, 10);
    Store32(kSettingAt796, 400);
    Store32(kSettingAt800, 50);
    Store32(kSettingAt804, 50);
    Store32(kSearchRoundPause, 1000);
    Store32(kSearchFailurePause, 5000);
    Store32(kSearchShortestRound, 10000);
    // The search over skill and rank: from where to where, and in how many steps
    Store32(kFirstSteps, 5);
    Store32(kSkillFrom, 0);
    Store32(kSearchFirstSkillTo, 3);
    Store32(kRankFrom, 0);
    Store32(kRankTo, 2);
    Store32(kSearchLevelFrom, 0);
    StoreFloat(kSearchSkillWidest, six);
    Store32(kSearchFirstSlowest, 200);
    Store32(kSecondSteps, 3);
    Store32(kSearchSecondSlowest, 200);
    Store32(kSearchThirdSteps, 4);
    Store32(kSearchLastSlowest, 1000);
    Store32(kRankWidest, 10);
    Store32(kSettingAt880, 50);
    // In milliseconds: how often some things are done
    Store32(kSettingAt884, 3);
    Store32(kSettingAt888, 5000);
    Store32(kSettingAt892, 300000);
    Store32(kSettingAt896, 5000);
    Store32(kSettingAt900, 1000);
    Store32(kSettingAt904, 1000);
    Store32(kSettingAt908, 1000);
    Store32(kSettingAt912, 1000);
    Store32(kSettingAt916, 5000);
    Store32(kPartyResultsTime, 2000);
    Store32(kPartyResultsLimit, 5000);
    Store32(kAnswerPause, 100);
    // In bytes: how fast it may send, and limits for that
    Store32(kSpeedWhenOff, 0x4000);
    Store32(kSessionSetting50, 0x8000);
    Store32(kSessionSetting54, 0x4000);
    Store32(kSessionSetting58, 0x10000);
    Store32(kSettingAt948, 0x4000);
    Store32(kMostPlayersForCampaign, 4);
    Store32(kMostPlayersForEditor, 8);
    Store32(kSettingAt960, 900);
    Store32(kSettingAt964, 30);
    Store32(kSettingAt968, 900);
    Store32(kSettingAt972, 30);
    Store32(kQualityRestPercent, 50);
    Store32(kIdleSeconds, 120);
    // More numbers and limits
    Call(ctx, base, network_settings_set_usual_numbers);
    Store32(kEventMilliseconds, 20000);
    StoreFloat(kViewImportance, half);
    Store32(kInputMilliseconds, 1000);
    StoreFloat(kInputImportance, Real(k0_84));
    // What counts more when the network is short of room: things in view, and the players' buttons, late ones and early ones
    StoreFloat(kLateInputBase, Real(k0_62));
    Store32(kSpeedLimit, 0);
    StoreFloat(kLateInputFactor, quarter);
    StoreFloat(kEarlyInputBase, Real(k0_32));
    StoreFloat(kEarlyInputFactor, Real(k0_3));
    Call(ctx, base, network_settings_set_usual_limits);
    Store32(kSettingAt3568, 15000);
    // The times for sessions, in milliseconds
    Store32(kTimeBetweenJoinRequests, 1000);
    Store32(kConnectMilliseconds, 8000);
    Store32(kJoinMilliseconds, 16000);
    Store32(kSettingAt3584, 60000);
    Store32(kSettingAt3588, 2000);
    Store32(kTimeBetweenLeaveRequests, 200);
    const double three = Real(k3);
    Store32(kJoinWaitLimit, 1000);
    Store32(kSettingAt3600, 6000);
    Store32(kRequestWaitLimit, 1500);
    Store32(kLeaveRepeat, 500);
    Store32(kDropRepeat, 10000);
    Store32(kLeaveMilliseconds, 30000);
    Store32(kLeaveAtOnceMilliseconds, 60000);
    Store32(kDropLimit, 10000);
    // Without a host the consoles vote for a new one: how long that may take, and when they ask again
    Store32(kElectionTime, 15000);
    Store32(kElectionRepeat, 10000);
    Store32(kElectionLimit, 45000);
    Store32(kAnswerMilliseconds, 4000);
    Store32(kSettingAt3644, 6000);
    Store32(kElectionMilliseconds, 1000);
    Store32(kUpdateQuietTime, 120000);
    Store32(kUpdateRepeat, 5000);
    Store32(kSettingAt3660, 500);
    Store32(kDropsSilent, 1);
    Store32(kChannelSettings, 500);
    Store32(kSettingAt4720, 3);
    Store32(kSettingAt4724, 2000);
    Store32(kSettingAt4728, 6000);
    Store32(kSettingAt4732, 5000);
    Store32(kFirstPacketSpeed, 20);
    Store32(kOldestPacket, 64);
    Store32(kLostAfterPackets, 3);
    Store32(kForgetMilliseconds, 5000);
    Store32(kSettingAt4752, 3);
    Store32(kChannelSpreadShift, 2);
    StoreFloat(kSettingAt4812, three);
    StoreFloat(kTalkOpenSeconds, Real(kOne));
    StoreFloat(kTalkLongestSeconds, Real(k10));
    StoreFloat(kBetrayalsUntilBoot, Real(k2_9999));
    // How long to wait for an answer: the usual time and some times its unevenness, but not less than this. There are two sets
    Store32(kChannelSpreadTimes, 4);
    Store32(kChannelSpreadLeast, 80);
    Store32(kChannelWaitLeast, 150);
    Store32(kChannelSpreadTimesOther, 2);
    Store32(kChannelSpreadLeastOther, 15);
    Store32(kChannelWaitLeastOther, 50);
    Store32(kSettingAt4784, 9999);
    Store32(kSettingAt4788, 150);
    Store32(kFirstRoundTrip, 1000);
    Store32(kSettingAt4796, 200);
    Store32(kSettingAt4800, 100);
    Store32(kSettingAt4804, 700);
    Store32(kSettingAt4808, 200);
    Store32(kSettingAt4816, 400);
    Store32(kSettingAt4820, 10000);
    Store32(kSettingAt4828, 4);
    // How the speed of the connection is measured, and how much of the result is believed
    Store32(kMeasureTries, 0);
    Store32(kSettingAt4836, 0x4000);
    Store32(kMeasureSpeed, 4096);
    Store8(kSpeedIsLimited, 1);
    Store32(kSpeedLeastPercent, 75);
    Store32(kSpeedDivisor, 4);
    Store8(kSettingAt4860, 0);
    Store32(kSettingAt4864, 4);
    Store32(kSettingAt4868, 350);
    Store32(kSettingAt4872, 600000);
    Store8(kSettingAt4876, 0);
    Store32(kSettingAt4880, 600000);
    Store32(kSettingAt4884, 3600000);
    // When more players than this were thrown out lately, nobody is asked for a while whether one more shall go
    Store32(kBootsAllowed, 2);
    Store32(kNetworkSpareMemory, 0x180000);
    Store32(kSettingAt4904, 0x180000);
    Store32(kSettingAt4908, 60000);
    Store32(kMostPlayersForFilm, 4);
    Store32(kStatisticsForSecond, 10);
    Store32(kStatisticsForThird, 5);
    // How many matches a player needs for each of the 50 levels, if they don't get there by their skill; only the first five are given.
    // (The list has 200 bytes, but the original only sets 50 of them to "none")
    constexpr uint32_t kMatchesForFirstLevels[5] = {0, 1, 2, 5, 9};
    Call(ctx, base, memory_fill, kMatchesForLevel, kNone, 50u);
    for (uint32_t level = 0; level < 5; ++level)
        Store32(kMatchesForLevel + level * 4, kMatchesForFirstLevels[level]);
    // How much experience (matches that were won) each of the four grades of a rank needs. Low ranks have fewer grades
    constexpr uint32_t kRankCount = 14;
    constexpr uint32_t kExperience[kRankCount][4] = {{}, {1}, {2, 3}, {5, 7}, {10, 15}, {20, 30, 40}, {50, 60, 150, 300}, {70, 85, 200, 400},
        {100, 150, 300, 600}, {200, 300, 600, 1200}, {300, 450, 900, 1800}, {400, 600, 1200, 2400}, {500, 1000, 2000, 4000},
        {600, 1200, 2500, 5000}};
    for (uint32_t rank = 0; rank < kRankCount; ++rank)
    {
        for (uint32_t grade = 0; grade < 4; ++grade)
        {
            if (kExperience[rank][grade] != 0)
                Store32(kRankExperience + rank * 16 + grade * 4, kExperience[rank][grade]);
        }
    }
    // The higher ranks also ask for a level
    constexpr uint32_t kLevels[kRankCount] = {0, 0, 0, 0, 0, 0, 0, 10, 20, 30, 35, 40, 45, 50};
    for (uint32_t rank = 0; rank < kRankCount; ++rank)
        Store32(kRankLevel + rank * 4, kLevels[rank]);
    Store8(kSettingAt5404, 0);
    Store8(kTestHasNoCustomGames, 0);
    Store32(kMostPlayersOfConsole, 4);
    Store32(kTestVersionAllows, 1);
    Store8(kCrashReportsAreShown, 0);
    Store32(kReportsAreOff, 2);
    // The servers
    // Two ports, from 1001 on; three failures are allowed, and after five minutes it looks for servers again
    Store32(kFirstServerPort, 1001);
    Store32(kServerPortCount, 2);
    Store32(kMostServerFailures, 3);
    Store32(kServerSearchAgain, 300000);
    Store32(kServiceIdleTime, 60000);
    // All 32 entries are empty
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t serverEntry = kMapKinds + i * 8;
        Store32(serverEntry, kNone);
        Store32(serverEntry + 4, 0);
    }
    // The first fourteen are the maps of the game itself, each with its number
    constexpr uint32_t kMaps[14] = {380, 300, 390, 310, 320, 330, 340, 350, 400, 360, 30, 301, 302, 303};
    for (uint32_t map = 0; map < 14; ++map)
        Store32(kMapKinds + map * 8, kMaps[map]);
    Store8(kSettingAt5700, 0);
    Store8(kSettingAt5701, 0);
    Store8(kSettingAt5702, 0);
    return kMatchesForLevel;
})

// Packs a report and sends it to the server, if none is under way.
//   In:  r4 report
//        r5 reportSize
//        r6 reportName
//   Out: r3 = 1 if it was sent, 0 if it must be tried later
H3_REPLACE_INT(823A7850, report_pack_and_send, {
    constexpr uint32_t kTextZlibPool = 0x8203D3A4, kReportFile = 0x827A12C8, kReportFileSize = 0x827A25F0, kReportIsSet = 0x827A25F4,
        kReportWholeSize = 0x827A25F8;
    const uint32_t report = ctx.r4.u32, reportSize = ctx.r5.u32, reportName = ctx.r6.u32;
    GuestFrame frame(ctx, base, 307664);
    if (Load8(kReportsAreWanted) == 0)
        return 1;
    // Another one is under way
    if (Load32(kReportStep) != 0)
        return 0;
    if (Load8(kReportsAreAllowed) != 0)
        return 0;
    // Memory for the packing
    Call(ctx, base, memory_pool_initialize, frame.Address(400), kTextZlibPool, 0x4AFACu, 0u, 0u);
    Store32(kReportWholeSize, reportSize);
    Store32(frame.Address(16), report);
    Store32(frame.Address(20), reportSize);
    Store32(frame.Address(0), frame.Address(400));
    Store8(frame.Address(460), 1);
    Store8(frame.Address(461), 1);
    Store32(kReportPackedSize, 0x9FF4);
    Store32(frame.Address(32), 0x9FF4);
    Store32(frame.Address(28), kPackedReport);
    // Packs it; its size stands in front
    const uint32_t packError = Call(ctx, base, deflate_pack_all, kReportPackedSize, 3u, frame.Address(0), frame.Address(16));
    uint32_t isPacked = 0;
    if (packError == 0)
    {
        Store32(kReportPackedSize, Load32(kReportPackedSize) + 4);
        isPacked = 1;
    }
    Store32(frame.Address(0), 0);
    // Sends it like a file
    if (!True(isPacked))
        return 1;
    // A file that is sent needs an address, a name and a size
    Call(ctx, base, network_address_initialize, frame.Address(80));
    Store32(frame.Address(80), 1);
    const uint32_t packedSize = Load32(kReportPackedSize);
    Store32(kReportIsSet, 1);
    Store32(frame.Address(376), kReportFileSize);
    // The packed data has a head of 8 bytes
    const uint32_t wholeSize = packedSize + 8;
    Store32(frame.Address(384), wholeSize);
    Store32(kReportPackedSize, wholeSize);
    Store32(kReportFileSize, wholeSize);
    Call(ctx, base, csstrncpy, frame.Address(84), reportName, 32u);
    Store8(frame.Address(115), 0);
    Call(ctx, base, memory_copy, kReportFile, frame.Address(80), 312u);
    // Hand it to the part that sends files, and note that this is under way
    CallMethod(ctx, base, kReportServer, 20);
    Store32(kReportListener, 0);
    Store32(kReportTries, 0);
    Store32(kReportPause, kNone);
    Store32(kReportNextTry, kNone);
    Store32(kReportAddress, 3);
    Store32(kReportStep, 1);
    return 1;
})

// Sets up the sending of files to the makers of the game: who sends, and into which folder.
//   In:  r3 programTitle
//        r4 programBuild
//        r5 systemName
//   Out: r3 = always 1
H3_REPLACE_INT(823A7EF0, upload_initialize, {
    constexpr uint32_t kTextFormat = 0x8203AE44, kTextUNKNOWN = 0x8203B9FC, kNumberFormat = 0x8203D10C, kTextSessionId = 0x820446C8,
        kProgramTitleEnd = 0x82F24A8F,
        kProgramBuildEnd = 0x82F24ACF, kSystemNameEnd = 0x82F24B6F, kFlashVersionEnd = 0x82F24CEF, kUploadFolderEnd = 0x82F24DEF;
    const uint32_t programTitle = ctx.r3.u32, programBuild = ctx.r4.u32, systemName = ctx.r5.u32;
    GuestFrame frame(ctx, base, 320);
    Call(ctx, base, csstrncpy, kProgramTitle, programTitle, 64u);
    Store8(kProgramTitleEnd, 0);
    Call(ctx, base, csstrncpy, kProgramBuild, programBuild, 64u);
    Store8(kProgramBuildEnd, 0);
    Call(ctx, base, csstrncpy, kSystemName, systemName, 160u);
    Store8(kSystemNameEnd, 0);
    Store8(kUploadNow, 0);
    // A name for this console, if it has none
    Call(ctx, base, system_name_make);
    Call(ctx, base, csstrncpy, kFlashVersion, kTextUNKNOWN, 256u);
    Store8(kFlashVersionEnd, 0);
    Store8(frame.Address(32), 0);
    Call(ctx, base, memory_fill, frame.Address(33), 0u, 255u);
    Call(ctx, base, text_print_limited, frame.Address(32), 256u, kNumberFormat, 6132u);
    Call(ctx, base, csstrncpy, kUploadFolder, frame.Address(32), 256u);
    Store8(kUploadFolderEnd, 0);
    // The folder on the server
    Call(ctx, base, run_name_make);
    Call(ctx, base, status_line_print, kTextSessionId, kTextFormat, kSessionName);
    // The thread that sends
    Call(ctx, base, thread_start, 4u);
    Store8(kUploadsAreReady, 1);
    return 1;
})

// The thread that sends files to the makers of the game: takes one after the other, and tries each three times.
H3_REPLACE_INT(823A80F8, upload_thread_run, {
    constexpr uint32_t kUploadLockCount = 0x82949B8C, kUploadLock = 0x82949B90, kUploadCallback = 0x82F26D34, kUploadCallbackValue = 0x82F26D38,
                       kUploadThreadHasEnded = 0x82F283C0, kUploadBytes = 548;
    GuestFrame frame(ctx, base, 80);
    Barrier();
    // It runs
    Exchange(base, kUploadThreadHasEnded, 0u);
    const auto MustEnd = [&] { return Load32(kThreadsMustEnd + (TlsSlot(ctx, tls::kThreadIndex) << 2)) == 1; };
    // Tells the one who wanted a file to be sent how it went, and forgets the file
    const auto Finish = [&](uint32_t hasWorked) {
        if (Load32(kUploadCallback) != 0)
            CallIndirect(ctx, base, Load32(kUploadCallback), hasWorked, Load32(kUploadCallbackValue));
        Call(ctx, base, memory_fill, kUploadNow, 0u, kUploadBytes);
    };
    while (!MustEnd())
    {
        if (Load8(kUploadNow) == 0)
        {
            // None is under way: takes the next one that waits
            Call(ctx, base, lock_take, 4u);
            uint32_t waiting = kUploads;
            while (waiting < kUploadsAreReady && Load8(waiting) == 0)
                waiting += kUploadBytes;
            if (Load8(kUploadNow) == 0 && waiting < kUploadsAreReady)
            {
                Call(ctx, base, memory_copy, kUploadNow, waiting, kUploadBytes);
                Store16(kUploadTries, 0);
                Call(ctx, base, memory_fill, waiting, 0u, kUploadBytes);
                Store8(waiting, 0);
                // A checksum goes with it
                if (Load8(kUploadNow) != 0)
                    Call(ctx, base, upload_find_checksum, kUploadNow);
            }
            Add(base, kUploadLockCount, -1);
            Call(ctx, base, __imp__RtlLeaveCriticalSection, kUploadLock);
        }
        else if (True(Call(ctx, base, upload_send_one, kUploadNow)))
            Finish(1);
        else
        {
            // It has failed three times: gives up
            Store16(kUploadTries, Load16(kUploadTries) + 1);
            if (Short(kUploadTries) >= 3)
                Finish(0);
        }
        // Waits a second
        Call(ctx, base, Sleep, 1000u);
    }
    Barrier();
    Exchange(base, kUploadThreadHasEnded, 1u);
    return 0;
})

// Gives the two addresses of this console as texts.
//   In:  r3 insecureText: 16 letters
//        r4 secureText: 128 letters
H3_REPLACE_INT(823A82E8, network_get_address_texts, {
    constexpr uint32_t kAddressFormat = 0x82044224, kNoAddress = 0x820445A4;
    const uint32_t insecureText = ctx.r3.u32, secureText = ctx.r4.u32;
    GuestFrame frame(ctx, base, 256);
    Store8(frame.Address(0), 0);
    Call(ctx, base, memory_fill, frame.Address(1), 0u, 35u);
    // Nothing is known at first
    Call(ctx, base, csstrncpy, insecureText, kNoAddress, 16u);
    Store8(insecureText + 15, 0);
    Call(ctx, base, csstrncpy, secureText, kNoAddress, 128u);
    Store8(secureText + 127, 0);
    const uint32_t isKnown = Call(ctx, base, network_get_local_address, frame.Address(0));
    if (!True(isKnown))
        return isKnown;
    // The address on this side
    Copy(frame.Address(48), kOwnAddress, 20);
    if (Load8(kTransportIsOpen) == 0)
        return isKnown;
    Store8(frame.Address(80), 0);
    Call(ctx, base, memory_fill, frame.Address(81), 0u, 127u);
    // And the one that the network knows
    Call(ctx, base, network_address_get_text, frame.Address(0), frame.Address(80), 128u, 1u, 1u);
    Call(ctx, base, csstrncpy, secureText, frame.Address(80), 128u);
    Store8(secureText + 127, 0);
    // Four numbers with points between them
    const uint32_t insecure = Load32(frame.Address(48));
    return Call(ctx, base, text_print_16, insecureText, kAddressFormat, insecure >> 24, uint32_t(uint8_t(insecure >> 16)),
        uint32_t(uint8_t(insecure >> 8)), uint32_t(uint8_t(insecure)));
})

// Makes a name for this console, if it has none: from the system's own name, or from the number of its network card.
H3_REPLACE_INT(823A8400, system_name_make, {
    constexpr uint32_t kTextUnknownSystem = 0x82044014, kCardNumberFormat = 0x820446E8;
    constexpr uint32_t kNameSize = 160, kUsers = 4;
    GuestFrame frame(ctx, base, 160);
    if (const uint32_t difference = Call(ctx, base, game_strncmp, kSystemName, kTextUnknownSystem, kNameSize); difference != 0)
        return difference;
    // It begins with "pn@". Then comes the name of the first user who is signed in
    Store8(kSystemName, 'p');
    Store8(kSystemName + 1, 'n');
    Store8(kSystemName + 2, '@');
    uint32_t error = 0;
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        error = Call(ctx, base, XUserGetName, user, kSystemName + 3, kNameSize - 3);
        if (error == 0)
            return error;
    }
    // Nobody is: take the number of the network card, six bytes at +10 of the console's own address
    const uint32_t address = frame.Address(80);
    Store8(address, 0);
    Call(ctx, base, memory_fill, address + 1, 0u, 35u);
    Call(ctx, base, network_get_own_address, address);
    const auto CardByte = [&](uint32_t i) { return uint32_t(Load8(address + 10 + i)); };
    Store32(frame.Address(4), CardByte(5));  // the 9th argument
    return Call(ctx, base, text_print_limited, kSystemName, kNameSize, kCardNumberFormat, CardByte(0), CardByte(1), CardByte(2), CardByte(3),
        CardByte(4));
})

// Sends one file to the makers of the game.
//   In:  r3 upload: +272 the file, +544 its checksum
//   Out: r3 = 1 if it worked
H3_REPLACE_INT(823A84E0, upload_send_one, {
    constexpr uint32_t kPathFormat = 0x8203AF48, kPathSign = 0x820446C4, kTextApplicationXHalo2upload = 0x82044704, kUploadAddress = 0x82F25900,
        kUploadConnection = 0x82F25BC8;
    const uint32_t upload = ctx.r3.u32;
    GuestFrame frame(ctx, base, 1152);
    Store32(frame.Address(0), 0);
    const uint32_t file = upload + 272;
    const uint32_t isOpen = Call(ctx, base, file_open, file, 1u, frame.Address(0));
    // Can it be read?
    if (True(isOpen))
    {
        Call(ctx, base, network_address_initialize, frame.Address(16));
        Call(ctx, base, file_reference_get_path, file, 12u, frame.Address(592));
        Store8(frame.Address(336), 0);
        Call(ctx, base, text_print_256, frame.Address(336), kPathFormat, kSessionName, kPathSign, frame.Address(592));
        // What goes with it
        Call(ctx, base, upload_make_headers, kUploadHeaders, upload);
        // The file itself
        Call(ctx, base, http_stream_set_file, frame.Address(16), file);
        Call(ctx, base, csstrncpy, frame.Address(52), frame.Address(336), 260u);
        Store8(frame.Address(311), 0);
        Call(ctx, base, csstrncpy, frame.Address(20), kTextApplicationXHalo2upload, 32u);
        Store8(frame.Address(51), 0);
        Call(ctx, base, memory_copy, kUploadAddress, frame.Address(16), 312u);
        CallMethod(ctx, base, kUploadHeaders, 20);
        // Sends all of it
        const uint32_t isSent = Call(ctx, base, upload_send_file, kUploadConnection, kUploadHeaders, 0u, upload);
        const uint32_t answer = True(isSent) ? 1u : 0u;
        Call(ctx, base, file_close, file);
        return answer;
    }
    Call(ctx, base, file_reference_get_path, file, 12u, frame.Address(848));
    return 0;
})

// Makes the lines that go with a file: which program, which console, and who plays.
//   In:  r3 headers: +1800 the text goes here
//        r4 upload: +544 its checksum
H3_REPLACE_INT(823A8620, upload_make_headers, {
    const uint32_t headers = ctx.r3.u32, upload = ctx.r4.u32;
    constexpr uint32_t kEmptyText = 0x820009C0, kTextXenon = 0x8202130C, kTextNone = 0x8203BD3C, kWholeNumberFormat = 0x8203CF88, kComma = 0x8203D3B8,
                       kTextUnknown = 0x82040180, kChecksumFormat = 0x82044720, kTextDigest = 0x82044724, kTextTitle = 0x8204472C,
                       kTextBuild = 0x82044734, kTextMapMinorVersion = 0x8204473C, kTextSystemid = 0x82044750, kTextSessionid = 0x8204475C,
                       kTextTestOption = 0x82044768, kTextInsecureIp = 0x82044774, kTextSecureIp = 0x82044780, kTextPlatform = 0x8204478C,
                       kTextFlash = 0x82044798, kTextXdk = 0x820447A0, kTextProfiles = 0x820447A4, kTextMissionSegment = 0x820447B0,
                       kLineFormat = 0x82045090;
    GuestFrame frame(ctx, base, 464);
    const uint32_t insecureAddress = frame.Address(0), users = frame.Address(16), levelVersion = frame.Address(96), checksum = frame.Address(144),
                   name = frame.Address(192), secureAddress = frame.Address(272);
    Store8(insecureAddress, 0);
    Store8(secureAddress, 0);
    Store8(checksum, 0);
    Store8(levelVersion, 0);
    Store8(users, 0);
    Call(ctx, base, network_get_address_texts, insecureAddress, secureAddress);
    const uint32_t text = headers + 1800;
    Store8(text, 0);
    Call(ctx, base, text_print_32, checksum, kChecksumFormat, Load32(upload + 544));
    // One line for each: a name and a value
    const auto AddLine = [&](uint32_t lineName, uint32_t value) {
        return Call(ctx, base, text_append_print_1024, text, kLineFormat, lineName, value);
    };
    AddLine(kTextDigest, checksum);
    AddLine(kTextTitle, kProgramTitle);
    AddLine(kTextBuild, kProgramBuild);
    // The version of the level, or -1 without a level
    Call(ctx, base, text_print_32, levelVersion, kWholeNumberFormat, Load32(kScenario) != 0 ? Load32(kLevelChecksum) : kNone);
    AddLine(kTextMapMinorVersion, levelVersion);
    AddLine(kTextSystemid, kSystemName);
    AddLine(kTextSessionid, kSessionName);
    AddLine(kTextTestOption, kTextNone);
    AddLine(kTextInsecureIp, insecureAddress);
    AddLine(kTextSecureIp, secureAddress);
    AddLine(kTextPlatform, kTextXenon);
    AddLine(kTextFlash, kFlashVersion);
    AddLine(kTextXdk, kUploadFolder);
    // The names of all users of this console, one behind the other
    for (uint32_t user = kConsoleUsers; user < kControllerUsers; user += 2512)
    {
        if (!True(Call(ctx, base, user_is_signed_in, user)))
            continue;
        // The name (+2448) as simple letters, 64 at most. Letters above 127 become a "?"
        Store8(name, 0);
        for (uint32_t i = 0; i < 65; ++i)
        {
            const uint32_t letter = Load16(user + 2448 + i * 2);
            Store8(name + i, i == 64 ? 0 : letter <= 127 ? letter : '?');
            if (letter == 0)
                break;
        }
        // Is there one before it? Then a sign between them
        if (Load8(users) != 0)
            Call(ctx, base, text_append_64, users, kComma);
        Call(ctx, base, text_append_64, users, name);
    }
    // Nobody plays
    if (Load8(users) == 0)
    {
        Call(ctx, base, csstrncpy, users, kTextUnknown, 65u);
        Store8(users + 64, 0);
    }
    AddLine(kTextProfiles, users);
    return AddLine(kTextMissionSegment, kEmptyText);
})

// Writes a text with values in it, 16 letters at most.
//   In:  r3 text: goes here
//        r4 pattern
H3_REPLACE_INT(823A9298, text_print_16, {
    const uint32_t text = ctx.r3.u32, pattern = ctx.r4.u32;
    const uint32_t values = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, text_format_values, text, 15u, pattern, values);
    Store8(text + 15, 0);
    return text;
})

// Notes that something about a place of a map variant has changed, so that the other consoles hear of it.
//   In:  r3 placeNumber
//        r4 changes: one bit for each kind of change
//        r5 isWanted: 0 to tell it, 1 only to note it
// (name unconfirmed)
H3_REPLACE_INT(823A9CB0, network_note_map_place_change, {
    const uint32_t placeNumber = ctx.r3.u32, changes = ctx.r4.u32, isWanted = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t kindOfGame = Load8(TlsSlot(ctx, kGame) + 20);
    // Not in the kinds of games in which all consoles work everything out for themselves
    if (Signed8(kindOfGame) == 2 || Signed8(kindOfGame) == 4)
        return placeNumber;
    // Only in a game over the network, while the map is changed
    if (!((Signed8(kindOfGame) - 4) <= 1))
        return placeNumber;
    const uint32_t isRunning = Call(ctx, base, forge_is_running);
    if (!True(isRunning))
        return isRunning;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    // In a film nobody has to be told
    if (True(isPlayback))
        return isPlayback;
    const uint32_t groupNumber = Load32(((uint32_t(int32_t(placeNumber) / 8) + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals));
    // Eight places share one thing
    if (groupNumber == kNone)
        return isPlayback;
    const uint32_t sharedNumber = Load32(TlsElement(ctx, tls::kNetworkEntities, groupNumber, 16) + 4);
    if (sharedNumber == kNone)
        return sharedNumber;
    if (True(isWanted))
    {
        const uint32_t groupOf = uint32_t(int32_t(placeNumber) / 8);
        const uint32_t firstOfGroup = groupOf << 3;
        const uint32_t placeInGroup = placeNumber - firstOfGroup;
        // Four bits for each place
        const uint32_t bitOffset = placeInGroup << 2;
        const uint32_t bits = ShiftLeft(changes, bitOffset);
        return Call(ctx, base, shared_object_note_change, sharedNumber, 0u, bits);
    }
    const uint32_t groupOf8Again = uint32_t(int32_t(placeNumber) / 8);
    const uint32_t firstOfGroup = groupOf8Again << 3;
    const uint32_t placeInGroup = placeNumber - firstOfGroup;
    const uint32_t bitOffset = placeInGroup << 2;
    const uint32_t bits = ShiftLeft(changes, bitOffset);
    return Call(ctx, base, shared_thing_tell_change, sharedNumber, 0u, bits);
})

// Makes the shared things that tell the other consoles which parts of the map are broken, 32 parts in each.
//   In:  r3 first: only given back
// (name unconfirmed)
H3_REPLACE_INT(823AA6A0, network_share_map_parts, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t kindOfGame = Load8(TlsSlot(ctx, kGame) + 20);
    if (Signed8(kindOfGame) == 2 || Signed8(kindOfGame) == 4)
        return first;
    // Only in a game over the network
    if (!((Signed8(kindOfGame) - 4) <= 1))
        return first;
    const uint32_t loadedParts = Load32(kActiveParts);
    // How many parts can break in the first part of the level that is loaded? (countl_zero finds the lowest bit that is set)
    const uint32_t partCount = Load32((TagData(Load32(Load32(Load32(kScenario)
        + 24) - (uint32_t(std::countl_zero((0 - loadedParts) & loadedParts)) * 108) + 3360))) + 700);
    const uint32_t wholeGroups = uint32_t(int32_t(partCount) / 32);
    const uint32_t groupCount = int32_t(partCount - (uint32_t(int32_t(partCount) / 32) << 5)) > 0 ? wholeGroups + 1 : wholeGroups;
    if (int32_t(groupCount) <= 0)
        return first;
    // One group after the other
    for (uint32_t group = 0; int32_t(group) < int32_t(groupCount); ++group)
    {
        const uint32_t thing = Call(ctx, base, table384_new);
        Store32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 8, group);
        const uint32_t is4Or5 = Call(ctx, base, game_state_is_4_or_5);
        if (!True(is4Or5))
            continue;
        const uint32_t isPlayback = Call(ctx, base, game_is_playback);
        if (True(isPlayback))
            continue;
        const uint32_t ruleNumber = Call(ctx, base, shared_thing_make_for_entry, 12u, 0u, thing);
        if (ruleNumber != kNone)
            Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, ruleNumber);
    }
    return ctx.r3.u32;
})

// Tells the other consoles that a character begins to throw a grenade.
//   In:  r3 unit
//        r4 grenadeKind
H3_REPLACE_INT(823ABB70, network_tell_grenade_begin, {
    const uint32_t unit = ctx.r3.u32, grenadeKind = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, unit);
    if (!((Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - 4) <= 1))
        return unit;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // Is it one of the four kinds?
    if (int16_t(grenadeKind) < 0)
        return isPlayback;
    if (int16_t(grenadeKind) >= 4)
        return isPlayback;
    const uint32_t consolesToTell = Call(ctx, base, object_get_consoles_to_tell, unit, 1u, frame.Address(0));
    if (!True(consolesToTell))
        return consolesToTell;
    const uint32_t consoles = Load32(frame.Address(0));
    Store32(frame.Address(4), Signed16(grenadeKind));
    const uint32_t eventSettings = Load32(kEventKindEquipment);
    Store16(frame.Address(0), 0);
    // Event 15
    return Call(ctx, base, simulation_event_send, 15u, 1u, home + 20, consoles, 8u, frame.Address(0), eventSettings);
})

// Tells the other consoles that a character reloads its weapon.
//   In:  r3 unit
//        r4 whichWeapon
//        r5 kindOfReload
H3_REPLACE_INT(823ABF38, network_tell_reload, {
    constexpr uint32_t kEventKindReload = 0x82808D38;
    const uint32_t unit = ctx.r3.u32, whichWeapon = ctx.r4.u32, kindOfReload = ctx.r5.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 48);
    Store32(home + 20, unit);
    if (!((Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - 4) <= 1))
        return unit;
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    const uint32_t consolesToTell = Call(ctx, base, object_get_consoles_to_tell, unit, 1u, frame.Address(0));
    // Nobody else is there
    if (!True(consolesToTell))
        return consolesToTell;
    const uint32_t consoles = Load32(frame.Address(0));
    Store8(frame.Address(1), 0);
    Store8(frame.Address(2), 0);
    const uint32_t eventSettings = Load32(kEventKindReload);
    Store8(frame.Address(1), whichWeapon);
    Store8(frame.Address(2), kindOfReload);
    // {+0 there is one, +1 which weapon, +2 how}. Event 14
    Store8(frame.Address(0), 1);
    return Call(ctx, base, simulation_event_send, 14u, 1u, home + 20, consoles, 3u, frame.Address(0), eventSettings);
})

// Asks the host whether a character may take another weapon in its hand.
//   In:  r3 unit
//        r4 hand
// (name unconfirmed)
H3_REPLACE_INT(823AC1A0, network_ask_weapon_pick_up, {
    constexpr uint32_t kEventKindWeaponPickUp = 0x82808D88;
    const uint32_t unit = ctx.r3.u32, hand = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, unit);
    const uint32_t isOwnPlayerOnClient = Call(ctx, base, object_player_is_here_on_client, unit, 1u);
    // The host itself needs no question
    if (!True(isOwnPlayerOnClient))
        return isOwnPlayerOnClient;
    const uint32_t data = Data(ctx, unit);
    const uint32_t handEntry = Signed16(hand) + data;
    const uint32_t weaponSlot = Load8(handEntry + 602);
    // Which weapon is in this hand? +602 one byte for each hand, +608 the weapons
    if (Signed8(weaponSlot) == kNone)
        return isOwnPlayerOnClient;
    const uint32_t weapon = Load32(((Signed8(weaponSlot) + 152) << 2) + data);
    if (weapon == kNone)
        return isOwnPlayerOnClient;
    const uint32_t weaponSlotNow = Load8(handEntry + 602);
    Store16(frame.Address(0), hand);
    const uint32_t weaponData = Data(ctx, weapon);
    const uint32_t eventSettings = Load32(kEventKindWeaponPickUp);
    const uint32_t weaponTag = Load32(weaponData);
    Store16(frame.Address(2), Signed8(weaponSlotNow));
    Store32(frame.Address(4), weaponTag);
    return Call(ctx, base, simulation_event_send, 18u, 1u, home + 20, kNone, 8u, frame.Address(0), eventSettings);
})

// Asks the host whether a character may drop the weapon in its hand.
//   In:  r3 unit
//        r4 hand
// (name unconfirmed)
H3_REPLACE_INT(823AC280, network_ask_weapon_drop, {
    constexpr uint32_t kEventKindWeaponDrop = 0x82808D9C;
    const uint32_t unit = ctx.r3.u32, hand = ctx.r4.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 32);
    Store32(home + 20, unit);
    const uint32_t isOwnPlayerOnClient = Call(ctx, base, object_player_is_here_on_client, unit, 1u);
    // The host itself needs no question
    if (!True(isOwnPlayerOnClient))
        return isOwnPlayerOnClient;
    const uint32_t data = Data(ctx, unit);
    const uint32_t handEntry = Signed16(hand) + data;
    const uint32_t weaponSlot = Load8(handEntry + 602);
    // Which weapon is in this hand? +602 one byte for each hand, +608 the weapons
    if (Signed8(weaponSlot) == kNone)
        return isOwnPlayerOnClient;
    const uint32_t weapon = Load32(((Signed8(weaponSlot) + 152) << 2) + data);
    if (weapon == kNone)
        return isOwnPlayerOnClient;
    const uint32_t weaponSlotNow = Load8(handEntry + 602);
    Store16(frame.Address(0), hand);
    const uint32_t weaponData = Data(ctx, weapon);
    const uint32_t eventSettings = Load32(kEventKindWeaponDrop);
    const uint32_t weaponTag = Load32(weaponData);
    Store16(frame.Address(2), Signed8(weaponSlotNow));
    Store32(frame.Address(4), weaponTag);
    return Call(ctx, base, simulation_event_send, 19u, 1u, home + 20, kNone, 8u, frame.Address(0), eventSettings);
})

// Asks the host to let a grenade or a piece of equipment of a character fly.
//   In:  r3 unit
//        r4 isEquipment
//        r5 grenadeKind
//        r6 position
//        r7 direction
// (name unconfirmed)
H3_REPLACE_INT(823AC360, network_ask_grenade_throw, {
    const uint32_t unit = ctx.r3.u32, isEquipment = ctx.r4.u32, grenadeKind = ctx.r5.u32, position = ctx.r6.u32, direction = ctx.r7.u32;
    constexpr uint32_t kEventKindGrenadeThrow = 0x82808DEC, kEventBytes = 60;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 128);
    Store32(home + 20, unit);
    const uint32_t isHere = Call(ctx, base, object_player_is_here_on_client, unit, 1u);
    if (!True(isHere))
        return isHere;
    // A grenade is one of four kinds; a piece of equipment must have a name
    const uint32_t what = isEquipment & 0xFFFF;
    if (!(what == 0 && grenadeKind <= 3) && !(what == 1 && grenadeKind != kNone))
        return isHere;
    const uint32_t data = Data(ctx, unit), event = frame.Address(0);
    // What it is, which kind of grenade, from where, and in which direction. (The words are copied as they are)
    SetToZero(event, kEventBytes);
    Store16(event, isEquipment);
    Store32(event + 4, grenadeKind);
    Copy(event + 8, position, 12);
    Copy(event + 20, direction, 12);
    // Nobody and nothing is aimed at so far {.., +32 (byte) somebody is, +36, +40 the number that all consoles have for them, +44 to +56 where}
    Store32(event + 40, kNone);
    Store32(event + 36, kNone);
    Store32(event + 44, kNone);
    // It is thrown at somebody (bit 4 at +564): also whom, and where they are hit
    const uint32_t target = Load32(data + 536);
    if ((Load32(data + 564) & 4) != 0 && target != kNone && Call(ctx, base, object_try_and_get_and_verify_type, target, kNone) != 0)
    {
        const uint32_t sharedNumber = Load32(Data(ctx, target) + 208);
        const uint32_t thing = sharedNumber != kNone ? Load32(TlsElement(ctx, tls::kNetworkEntities, sharedNumber, 16) + 4) : kNone;
        if (thing != kNone)
        {
            Store8(event + 32, 1);
            Store32(event + 40, thing);
            Store32(event + 44, Load32(data + 540));
            Copy(event + 48, data + 552, 12);
        }
    }
    // The question
    return Call(ctx, base, simulation_event_send, 23u, 1u, home + 20, kNone, kEventBytes, event, Load32(kEventKindGrenadeThrow));
})

// Looks for a block in a file whose content is in the memory: goes from block to block until it is the wanted one, or until the end.
//   In:  r3 data: the first block to look at
//        r4 size: how many bytes are left from there on
//        r5 isSwapped: 1 if the bytes are the other way round
//        r6 wantedName: the four letters of the wanted block
//        r7 wantedVersion: its version
//        r8 blockSizeAt: gets the size of the last block, or 0
//        r9 contentAt: gets the place of the content, or 0
//        r1 + 92 isAtEndAt: gets 1 if this was the end of the file, or 0
//   Out: r3 = 1 if the block was found
// (name unconfirmed)
H3_REPLACE_INT(823AD778, file_find_block, {
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, isSwapped = ctx.r5.u32, wantedName = ctx.r6.u32, wantedVersion = ctx.r7.u32;
    const uint32_t blockSizeAt = ctx.r8.u32, contentAt = ctx.r9.u32;
    const uint32_t isLastAt = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 96);
    const uint32_t isLastHere = frame.Address(16), sizeHere = frame.Address(20), contentHere = frame.Address(24);
    uint32_t block = data, sizeLeft = size;
    while (true)
    {
        // Read the head of a block. Only the wanted one gives a content (see file_read_block). The last two of its ten arguments lie on the stack: 0,
        // and where to say that this was the end of the file
        Store32(frame.Address(4), 0);
        Store32(contentHere, 0);
        Store32(sizeHere, 0);
        Store8(isLastHere, 0);
        Store32(frame.Address(12), isLastHere);
        const bool isRight = True(Call(ctx, base, file_read_block, block, sizeLeft, isSwapped, wantedName, wantedVersion, sizeHere, contentHere, 0u));

        // Hand out what the caller wants to know
        const uint32_t blockSize = Load32(sizeHere), content = Load32(contentHere);
        const bool isLast = Load8(isLastHere) != 0;
        if (blockSizeAt != 0)
            Store32(blockSizeAt, blockSize);
        if (contentAt != 0)
            Store32(contentAt, content);
        if (isLastAt != 0)
            Store8(isLastAt, Load8(isLastHere));

        // Without a size there is no way to the next block; the file is broken then, too
        const bool hasSize = int32_t(blockSize) > 0;
        if (content != 0 && hasSize)
            return 1;
        if (!isRight || isLast || !hasSize)
            return 0;
        block += blockSize;
        sizeLeft -= blockSize;
    }
})

// Tells whether two places are the same for the other consoles: packed into 16 bits each, they differ by one step at most.
//   In:  r3 place1
//        r4 place: place2
//        r6 box: in which box they lie, or 0 for the whole level
//   Out: r3 = 1 if so
H3_REPLACE_INT(823ADE48, place_is_same_when_packed, {
    const uint32_t first = ctx.r3.u32, place = ctx.r4.u32, box = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    // Without a box the whole level counts
    const uint32_t firstPacked = frame.Address(0), secondPacked = frame.Address(16), limits = frame.Address(32);
    if (box == 0)
        Call(ctx, base, level_get_box, limits);
    else
        Copy(limits, box, 24);
    // Both of them packed, 16 bits for each of the three numbers
    Call(ctx, base, point_pack, first, limits, 16u, firstPacked);
    Call(ctx, base, point_pack, place, limits, 16u, secondPacked);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        // -1, 0 and 1 are near enough: with one more they are 0 to 2
        const uint32_t difference = Load32(firstPacked + i) - Load32(secondPacked + i);
        if (difference + 1 > 2)
            return 0;
    }
    return 1;
})

// Makes a list of all shared things that the others haven't heard of yet, one bit for each, and notes that they have now.
//   In:  r3 bits: goes here, 256 bytes
// (name unconfirmed)
H3_REPLACE_INT(823AEFA0, entities_mark_new, {
    const uint32_t bits = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // Begin with everything 0
    Call(ctx, base, memory_fill, bits, 0u, 256u);
    Store32(frame.Address(12), kNone);
    Store32(frame.Address(8), kNone);
    Store32(frame.Address(4), TlsSlot(ctx, tls::kNetworkEntities));
    // Go through all entries of the table that are in use
    const uint32_t first = Call(ctx, base, data_iterator_next, frame.Address(4));
    Store32(frame.Address(0), first);
    uint32_t thing = first;
    if (first != 0)
    {
        // One thing after the other
        do
        {
            if (Load8(thing + 12) == 0)
            {
                const uint32_t thingNumber = Load32(frame.Address(8));
                const uint32_t wordNumber = uint32_t(int16_t(thingNumber) >> 5);
                const uint32_t wordOffset = wordNumber << 2;
                Store32(wordOffset + bits, (ShiftBit(Signed16(thingNumber) & 0x1F)) | Load32(wordOffset + bits));
                Store8(thing + 12, 1);
            }
            const uint32_t next = Call(ctx, base, data_iterator_next, frame.Address(4));
            Store32(frame.Address(0), next);
            thing = next;
        } while (thing != 0);
    }
    return thing;
})

// The player has changed what the console's own pages show of them: looks what is shown now, and tells the console's service.
// (name unconfirmed)
H3_REPLACE_INT(8239E2A8, console_gamercard_changed, {
    constexpr uint32_t kFriendsSearchFunctions = 0x82045838, kAskedAbout = 0x82F0C640;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 19664);
    Store32(frame.Address(0), 0);
    const uint32_t wasTold = Load8(kIsShownTold);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    // What was told before goes away
    if (wasTold != 0)
    {
        Call(ctx, base, system_task_cancel, kInviteTask);
        Store8(kIsShownTold, 0);
    }
    const uint32_t isShown = Call(ctx, base, __imp__XCustomGetCurrentGamercard, frame.Address(0), frame.Address(8));
    Store8(kGamercardIsShown, (isShown != 0 ? 1u : 0u));
    if (isShown == 0)
        return 0;
    const uint32_t shownNumber = Load32(frame.Address(0));
    const uint64_t shownUser = Load64(frame.Address(8));
    Store16(frame.Address(20), 0);
    Store16(frame.Address(22), 0);
    Store32(kAskingUser, shownNumber);
    Store64(kAskedAbout, shownUser);
    Store32(frame.Address(16), kFriendsSearchFunctions);
    Store32(frame.Address(24), shownNumber);
    Store32(frame.Address(28), kNone);
    // The new one
    Call(ctx, base, memory_fill, frame.Address(32), 0u, 0x4C90u);
    const uint32_t partNumber = Load16(frame.Address(20));
    // 19,600 bytes for the answer
    Store32(frame.Address(19632), 0);
    Store16(kInviteTaskKind, partNumber);
    Store16(kInviteTaskState, Load16(frame.Address(22)));
    Store32(kInviteTaskNumber, Load32(frame.Address(24)));
    Store32(kInviteTaskCount, Load32(frame.Address(28)));
    // On the list of those that are sent
    Call(ctx, base, memory_copy_words, kInviteTaskAnswer, frame.Address(32), 0x4C90u);
    Store32(kInviteTaskPlace, 0);
    Call(ctx, base, friends_search_destroy, frame.Address(16));
    const uint32_t isAdded = Call(ctx, base, shared_places_add, kInviteTask);
    Store8(kIsShownTold, 1);
    return isAdded;
})
