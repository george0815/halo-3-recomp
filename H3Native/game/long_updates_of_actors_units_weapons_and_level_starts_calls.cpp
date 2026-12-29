// Long functions that run in every step or when a level begins: how a character moves, how a unit's animations follow its aim, a
// weapon's step, the loading of a level's data, and changed maps.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/character_names.h"
#include "types/mixing_boards.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_ai.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/weapon_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8208A410, ustrlen);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820B7FD8, ai_point_distance_squared_to_position);
H3_GAME_FUNCTION(820C1570, actor_unit_is_busy);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C7428, actor_update_berserk_and_weapon);
H3_GAME_FUNCTION(820C7868, target_kind_is_allowed);
H3_GAME_FUNCTION(820C78E0, actor_get_stance);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820D6D80, animations_step);
H3_GAME_FUNCTION(820D7278, smooth_number_update);
H3_GAME_FUNCTION(820D83C0, unit_weapon_ready_part);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DBB28, matrix4x3_from_orientation);
H3_GAME_FUNCTION(820DBB78, aim_yaw_set);
H3_GAME_FUNCTION(820DBCA0, aim_pitch_set);
H3_GAME_FUNCTION(820DBDC8, object_animation_has_playback_flag);
H3_GAME_FUNCTION(820DBED0, smooth_number_set_goal);
H3_GAME_FUNCTION(820DBF90, animation_channel_record_update);
H3_GAME_FUNCTION(820DF848, animation_state_holds);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820EDA90, animation_part_frame);
H3_GAME_FUNCTION(820EDF58, animation_layers_move_on);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F08C0, object_update_phantoms);
H3_GAME_FUNCTION(820F8140, effect_mark_stopping);
H3_GAME_FUNCTION(82100748, weapon_is_dual_wielded);
H3_GAME_FUNCTION(82100858, weapon_barrel_start_recovery);
H3_GAME_FUNCTION(821302F0, weapon_owner_play_animation);
H3_GAME_FUNCTION(821538E0, first_person_animation_get_ticks);
H3_GAME_FUNCTION(821A80D8, file_writer_write);
H3_GAME_FUNCTION(821A9940, main_idle);
H3_GAME_FUNCTION(821AC948, physical_memory_take_piece);
H3_GAME_FUNCTION(821AE008, file_close);
H3_GAME_FUNCTION(821AE2D8, file_write);
H3_GAME_FUNCTION(821AF210, pieces_reader_begin);
H3_GAME_FUNCTION(821AF880, kept_blocks_shrink_to);
H3_GAME_FUNCTION(821B12E0, resource_kinds_get_space);
H3_GAME_FUNCTION(821B1F80, loader_open_level_files);
H3_GAME_FUNCTION(821B21E0, sound_playback_load_parts);
H3_GAME_FUNCTION(821B2290, loader_get_last_shared_file);
H3_GAME_FUNCTION(821B3790, loader_set_wanted_map);
H3_GAME_FUNCTION(821B3828, map_file_update_wanted);
H3_GAME_FUNCTION(821B4750, kept_blocks_sort_by_file);
H3_GAME_FUNCTION(821C00D8, shape_wrap_single);
H3_GAME_FUNCTION(821C0898, physics_model_get_shape);
H3_GAME_FUNCTION(821C1520, physics_holder_end);
H3_GAME_FUNCTION(821CEB10, saved_thing_set_name);
H3_GAME_FUNCTION(821CECB8, map_variant_make_check_sum);
H3_GAME_FUNCTION(821D2928, map_variant_get_scenario_settings);
H3_GAME_FUNCTION(821D4038, forge_map_copy_for_storing);
H3_GAME_FUNCTION(821EC360, data_fill_header);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221C7F0, resource_loader_initialize);
H3_GAME_FUNCTION(8221D0C8, resource_cache_add_entry);
H3_GAME_FUNCTION(8221D1C8, resource_cache_add_both_parts);
H3_GAME_FUNCTION(8221EB10, list_tables_begin_level);
H3_GAME_FUNCTION(82228138, stored_work_open_file);
H3_GAME_FUNCTION(82228908, stored_file_make_new_path);
H3_GAME_FUNCTION(82228BA0, stored_map_file_make);
H3_GAME_FUNCTION(82228F08, stored_files_list);
H3_GAME_FUNCTION(8223B560, effect_system_set_scales);
H3_GAME_FUNCTION(8223E4B8, damage_response_start_for_users);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(822AACF8, stream_cache_fill);
H3_GAME_FUNCTION(822FBA78, animation_channel_get_frames_remaining);
H3_GAME_FUNCTION(822FBB38, animation_channel_get_seconds_remaining);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FCDC0, animation_state_set_frame);
H3_GAME_FUNCTION(822FD460, animation_cursor_set_fraction);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231C2A0, object_choose_versions_again);
H3_GAME_FUNCTION(82322390, object_set_player_timers);
H3_GAME_FUNCTION(82324878, unit_stop_zoom);
H3_GAME_FUNCTION(82324F70, unit_get_parent_seat_definition);
H3_GAME_FUNCTION(82328908, unit_give_weapon);
H3_GAME_FUNCTION(82337350, object_hit_from_outside);
H3_GAME_FUNCTION(823496A8, object_parts_call_148);
H3_GAME_FUNCTION(82349E00, weapon_magazine_update);
H3_GAME_FUNCTION(8234A1D8, weapon_barrel_grow_error);
H3_GAME_FUNCTION(8234AC10, weapon_wait_for_host_numbers);
H3_GAME_FUNCTION(8234BA40, object_get_model_source);
H3_GAME_FUNCTION(8234BAC8, weapon_get_holder);
H3_GAME_FUNCTION(8234BB00, unit_get_controlling_unit);
H3_GAME_FUNCTION(8234BC18, weapon_trigger_get_charge_fraction);
H3_GAME_FUNCTION(8234BF00, weapon_barrel_can_fire);
H3_GAME_FUNCTION(8234C250, weapon_load_if_empty);
H3_GAME_FUNCTION(8234C410, weapon_barrel_may_fire_now);
H3_GAME_FUNCTION(8234C730, weapon_trigger_update);
H3_GAME_FUNCTION(8234CFA8, weapon_trigger_is_charged);
H3_GAME_FUNCTION(8234D090, weapon_trigger_release_charge);
H3_GAME_FUNCTION(8234D358, weapon_barrel_ask_for_shot);
H3_GAME_FUNCTION(8234D3B8, weapon_barrel_let_go);
H3_GAME_FUNCTION(8234D410, weapon_barrel_discharge);
H3_GAME_FUNCTION(8234E188, weapon_play_effect_or_sound);
H3_GAME_FUNCTION(8234E2F8, weapon_trigger_reset);
H3_GAME_FUNCTION(8234E3D8, weapon_trigger_may_fire);
H3_GAME_FUNCTION(8234E498, weapon_trigger_begin_tracking);
H3_GAME_FUNCTION(8234E510, weapon_trigger_hold_lock_on);
H3_GAME_FUNCTION(8234E608, weapon_trigger_begin_lock_on);
H3_GAME_FUNCTION(8234E700, weapon_trigger_begin_charging);
H3_GAME_FUNCTION(8234E8B8, weapon_barrel_end_recovery);
H3_GAME_FUNCTION(8234E9D8, weapon_blow_up);
H3_GAME_FUNCTION(82350348, weapon_barrel_open_slide);
H3_GAME_FUNCTION(823503E8, weapon_set_state);
H3_GAME_FUNCTION(82350E30, object_update_pending_animation);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(82351028, unit_get_trackable_target);
H3_GAME_FUNCTION(82351120, weapon_get_recent_target);
H3_GAME_FUNCTION(82351268, weapon_get_age);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8235CF48, item_begin_detonation);
H3_GAME_FUNCTION(82361B98, biped_flinch_overlay_is_over);
H3_GAME_FUNCTION(82361E60, object_has_animation_or_for_fighting);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(825174E0, actor_jump_to_point);
H3_GAME_FUNCTION(82517540, actor_jump_to_place);
H3_GAME_FUNCTION(82518400, actor_path_get_length);
H3_GAME_FUNCTION(82518520, actor_path_step_vector_get);
H3_GAME_FUNCTION(825285F0, clump_uses_firing_point);
H3_GAME_FUNCTION(825286C8, actor_pending_pair_set);
H3_GAME_FUNCTION(82529B80, actor_find_mount_marker);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(82567F30, actor_remember_obstacle);
H3_GAME_FUNCTION(82568098, actor_climb_on_way);
H3_GAME_FUNCTION(8256A038, pathfinding_hint_reference_valid);
H3_GAME_FUNCTION(8256DB00, actor_get_speed_behind_others_on_foot);
H3_GAME_FUNCTION(8256DF90, actor_may_cut_corner);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259EB68, CompareFileTime);  // map_shared_files_match_helper
H3_GAME_FUNCTION(8261F518, shape_area_begin);
H3_GAME_FUNCTION(8261FE00, shape_list_measure);
H3_GAME_FUNCTION(826203C8, shape_list_begin);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace weapon_kinds = h3::native::weapon_kinds;
    namespace characters = h3::native::characters;  // the kinds of characters
    namespace names = h3::native::names;      // numbers of the game's own names
    namespace mixing_boards = h3::native::mixing_boards;  // how several animations play at the same time
    namespace wishes = h3::native::ai::wishes;  // what a character wants to look at
    namespace actions = h3::native::actions;    // the names of what a character can be asked to do
    namespace motor_states = h3::native::motor_states;  // how a body moves, and the tasks for that
    namespace motor_tasks = h3::native::motor_tasks;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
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
    constexpr uint32_t kUnitsPerMeter = 0x820010C8;  // 0.328
    constexpr uint32_t kListFunctions = 0x8200119C;  // the functions of the list in it
    constexpr uint32_t kListShapeFunctions = 0x82001284;  // the functions of a list of shapes
    constexpr uint32_t kAreaShapeFunctions = 0x820012A4;  // the functions of a shape that only notices what is in it
    constexpr uint32_t kTreeShapeFunctions = 0x8200139C;  // the functions of a shape with a tree for quick searches
    constexpr uint32_t kPolygonFunctions = 0x8200156C;  // the functions of a body with many corners
    constexpr uint32_t kPillFunctions = 0x820015A8;  // the functions of a pill
    constexpr uint32_t kBoxFunctions = 0x820015E4;  // the functions of a box
    constexpr uint32_t kMovedShapeFunctions = 0x82001620;  // the functions of a shape that is moved and turned
    constexpr uint32_t kBallFunctions = 0x8200165C;  // the functions of a ball
    constexpr uint32_t kHolderFunctions = 0x820150F8;  // the functions of a small object that holds on to one shape
    constexpr uint32_t kNameRuntimeData = 0x8203BB50;  // "resource runtime data"
    constexpr uint32_t kNameInteropData = 0x8203BB68;  // "resource interop data"
    constexpr uint32_t kPiecesOfLevel = 0x8203BBF8;  // the functions of a walk over the level's pieces
    constexpr uint32_t kPagesOfLevel = 0x8203BBFC;  // the functions of a walk over the level's pages
    constexpr uint32_t kReadKept = 0x8203BC4C;  // the functions of the work that reads kept blocks again
    constexpr uint32_t kAreaFunctions = 0x8203C344;  // the functions of the part that notices things
    constexpr uint32_t kManyBallsFunctions = 0x8203C36C;  // the functions of several balls in one shape
    constexpr uint32_t kTriangleFunctions = 0x8203C394;  // the functions of a triangle
    constexpr uint32_t kNamePlaces = 0x8203E484;  // "runtime resource locations"
    constexpr uint32_t kShapeSkin = 0x827246FC;  // 0.05: how far shapes reach over their edge

    // The entries of an animation state's mixing board (see types/mixing_boards.h): weights, overlays, values and aims
    uint32_t Board(uint32_t animations)
    {
        const uint32_t which = Load32(animations + 116);
        return which <= 2 ? mixing_boards::kBoards + which * mixing_boards::kBoardSize : 0;
    }
    uint32_t BoardEntry(uint32_t animations, uint32_t kind, uint32_t which)
    {
        return animations + 176 + Load32(Board(animations) + 20 + kind * 8) + Load32(mixing_boards::kEntrySizes + kind * 4) * which;
    }
    uint32_t Weight(uint32_t animations, uint32_t which) { return BoardEntry(animations, 0, which); }
    uint32_t Overlay(uint32_t animations, uint32_t which) { return BoardEntry(animations, 1, which); }
    uint32_t ValuePose(uint32_t animations, uint32_t which) { return BoardEntry(animations, 2, which); }
    uint32_t AimPose(uint32_t animations, uint32_t which) { return BoardEntry(animations, 3, which); }
    // Goals of a weight
    enum WeightGoal : uint32_t
    {
        kNothing = 1,
        kHalfOfIt = 2,
        kAll = 3,
    };
    // A weight is at a number at once, and on its way to nothing else
    void SetWeightNow(uint32_t weight, uint32_t goal, uint32_t number)
    {
        Store16(weight + 2, Load16(weight));
        Store16(weight + 4, 0);
        Store16(weight + 6, 0);
        Store8(weight + 9, goal);
        Store16(weight, number);
    }
    // Does an entry of the board play something?
    bool IsPlaying(uint32_t entry) { return Load8(entry + 17) != 0 && Load32(entry) != kNone && Load16(entry + 10) < 0x8000; }

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    // Sets or takes away bits of a number with 2 bytes
    void SetBits16(uint32_t address, uint32_t bits) { Store16(address, Load16(address) | bits); }
    void ClearBits16(uint32_t address, uint32_t bits) { Store16(address, Load16(address) & ~bits); }

    // One step of a weapon, for weapon_update. The parts of the step are its functions, in the order in which they run.
    // The weapon's data {.., +336 (2 bytes) where its animation is, .., +353 (byte) how it is held, 0 not at all, .., +364 by whom, +372
    // (2 bytes) WeaponBits, +374 (2 bytes) Orders, +376 (byte) how far the trigger is pulled, +377 (byte) how far before, .., +379 (byte) which
    // way it goes, +380 (byte) for how long, +381 (byte) how far the barrels have turned, +382 (byte) which part of the target, .., +384
    // (2 bytes) its state, .., +396 how hot it is, +400 how much of its battery is used, .., +412 and +416 its power, now and wanted, +420 the
    // target that it follows, .., +436 the barrels, +540 the triggers, +564 the magazines, +612 the effect while it is too hot}
    struct WeaponStep
    {
        enum WeaponBits : uint32_t
        {
            kIsOverheated = 1 << 1,
            kVentCloses = 1 << 2,      // it was too hot, and the end of the animation for that has begun
            kFiredSecond = 1 << 3,     // a plasma pistol or Spartan Laser has fired its second barrel
            kPowerIsHeard = 1 << 4,    // the effect for switching it on or off was played
            kIsReady = 1 << 5,
            kCanBeSeen = 1 << 8,
        };
        // What its holder wants; weapon_set_input writes it before each step
        enum Orders : uint32_t
        {
            kSwitchesPower = 1 << 0,
            kPullsRight = 1 << 1,      // the trigger for the right finger, and the one for the left
            kPullsLeft = 1 << 2,
            kLoadsRight = 1 << 3,      // the same, but only to load the weapon up. (The buttons of a controller don't do this)
            kLoadsLeft = 1 << 4,
            kMayNotFire = 1 << 5,
            kZooms = 1 << 7,           // the holder looks through the scope
            kMelee = 1 << 8,
        };
        // A trigger {(byte) TriggerState, +1 (byte) time in which a quick shot is possible, +2 (byte) time since a stream of shots began, +4
        // (2 bytes) how long the state lasts, +6 (2 bytes) TriggerBits, +8 the effect while it loads up}
        enum TriggerState : uint32_t
        {
            kRests = 0,
            kLoadsUp = 1,
            kIsLoaded = 2,             // it can be let go, or kept until it is too long
            kFollows = 3,              // looks for a target ("track")
            kGivesOut = 4,             // the load is on its way out: nothing to do here
            kLocksOn = 5,              // has a target, and needs some time to be sure of it
            kIsLockedOn = 6,
            kFollowsToo = 7,           // the same as 3 here, but without a shot at the end. (When the game uses it isn't known)
        };
        enum TriggerBits : uint32_t
        {
            kWasLetGo = 1 << 0,        // most triggers must be let go before they work again
            kDidShortPull = 1 << 3,    // this pull has done its work: once for a short and once for a long one
            kDidLongPull = 1 << 4,
            kStreamBegan = 1 << 5,
            kOnlyLoads = 1 << 6,       // letting go doesn't fire
            kIsHeldForIt = 1 << 7,     // counts as pulled without a finger
            kMayFireQuickly = 1 << 8,
            kQuickTimeRuns = 1 << 9,
        };
        // The kinds of triggers with the names of the weapon's file (+6 of a trigger there)
        enum TriggerKind : uint32_t
        {
            kSpew = 0,                 // fires as long as it is pulled
            kLatch = 1,                // one shot for each pull
            kLatchAutofire = 2,        // a short pull does one thing, a long one another
            kCharge = 3,               // loads up, and fires when it is let go
            kLatchZoom = 4,            // one shot, with another barrel while the holder looks through the scope
            kLatchRocketLauncher = 5,  // looks for a target as long as it is pulled
            kSpewCharge = 6,           // fires while it loads up
            kSwordCharge = 7,
        };
        // A barrel {(byte) for how many ticks it hasn't fired, +1 (byte) BarrelState, +2 (2 bytes) time to wait, +4 (2 bytes) BarrelBits, +6
        // (2 bytes) shots of this burst, .., +16 how fast it fires, from 0 to 1, +20 how far the slide is open, +24 how bright its light is, +28
        // how far shots go astray, .., +32 how far they are turned to a side, .., +47 (byte) time until it recovers}
        enum BarrelState : uint32_t { kIsAtRest = 0, kFires = 1, kRecovers = 2, kRecoversAndLoads = 3, kEndsRecovery = 4 };
        enum BarrelBits : uint32_t { kIsAsked = 1 << 0, kLooksFast = 1 << 3, kIsKeptPulled = 1 << 6, kSeventhBit = 1 << 7 };

        static constexpr uint32_t kTriggers = 540, kTriggerSize = 12, kTriggerKindSize = 144;
        static constexpr uint32_t kBarrels = 436, kBarrelSize = 52, kBarrelKindSize = 308;
        static constexpr uint32_t kMagazines = 564, kMagazineSize = 24;
        static constexpr uint32_t kNoBarrel = 0xFFFF;

        PPCContext& ctx;
        uint8_t* base;
        GuestFrame& frame;
        const uint32_t weapon;
        const uint32_t data = Data(ctx, weapon), definition = TagData(Load32(data));
        const double zero = Real(kZero), one = Real(kOne);
        double secondShare = 0;     // 1 with a weapon in each hand, 0 with one, or something between while the second one is taken out
        uint32_t player = kNone;    // who holds it, if it is a player
        uint32_t isActive = 0;      // has it something to do in the next tick, too?
        bool mayNotFire = false;

        bool Is(uint32_t bit) const { return (Load16(data + 372) & bit) != 0; }
        bool TagHas(uint32_t bit) const { return Bit(Load32(definition + 428), bit); }
        double TickSeconds() const { return Real(TlsSlot(ctx, kGameTime) + 8); }
        // What is left of a number after a tick, if it gets less by this much in each second
        double Less(double number, double eachSecond) const { return -Single(TickSeconds() * eachSecond - number); }
        // The same for a number of a barrel, down to 0
        void GoBack(uint32_t address, double number, double eachSecond)
        {
            const double left = Less(number, eachSecond);
            StoreFloat(address, left > zero ? left : zero);
            isActive = 1;
        }
        // Counts a time down, in a byte. Was there something left?
        bool CountDown8(uint32_t address)
        {
            const uint32_t left = Load8(address);
            if (left != 0)
                Store8(address, left - 1);
            return left != 0;
        }
        // The same with 2 bytes
        void CountDown16(uint32_t address)
        {
            if (const int32_t left = Short(address); left > 0)
            {
                Store16(address, uint32_t(left - 1));
                isActive = 1;
            }
        }
        uint32_t PlayEffect(uint32_t effect)
        {
            ctx.f1.f64 = ctx.f2.f64 = zero;
            return Call(ctx, base, weapon_play_effect_or_sound, weapon, kNone, effect);
        }

        void Begin();
        void Animate();
        void SwitchOn();
        void CoolDown();
        void Overheat(uint32_t kindOfWeapon);
        void TakeHostNumbers();
        void ReadTriggers();
        void UpdateTrigger(uint32_t number);
        void UpdateBarrel(uint32_t number);
        bool Shoot(uint32_t number);
    };

    // Who holds the weapon, and does the target still exist?
    void WeaponStep::Begin()
    {
        constexpr uint32_t kOldDualRule = 27;  // bit of the weapon's file: the numbers for two weapons count fully at once, not little by little
        Store32(frame.Address(40), definition);
        const bool isOneOfTwo = True(Call(ctx, base, weapon_is_dual_wielded, weapon));
        Call(ctx, base, unit_weapon_ready_part, Load8(data + 353) != 0 ? Load32(data + 364) : kNone, weapon);
        const double readyPart = ctx.f1.f64;
        const bool hasZones = Bit(Load32(data + 172), 13);
        Store32(frame.Address(36), kNone);
        Store8(frame.Address(16), 0);
        // It has zones of force of its own: let them act on what is in them
        if (const uint32_t body = hasZones ? Load32(data + 160) : kNone; body != kNone)
        {
            Call(ctx, base, object_update_phantoms, uint32_t(uint16_t(body)) * 144 + Load32(Load32(kPhysicsBodies) + 68), 1u);
            isActive = 1;
        }
        secondShare = !TagHas(kOldDualRule) ? readyPart : isOneOfTwo ? one : zero;
        if (const uint32_t unit = Call(ctx, base, unit_get_controlling_unit, weapon); unit != kNone)
            player = Load32(Data(ctx, unit) + 380);
        Store32(frame.Address(36), player);
        // The target that it follows is gone or dead: forget it
        if (const uint32_t target = Load32(data + 420); target != kNone)
        {
            const uint32_t targetData = Call(ctx, base, object_try_and_get_and_verify_type, target, kNone);
            if (targetData == 0 || Bit(Load32(targetData + 276), 2))
                Store32(data + 420, kNone);
        }
        isActive |= uint8_t(Call(ctx, base, object_update_pending_animation, weapon));
    }

    // Its own animation goes on. At the end of one, the weapon goes back to its usual state
    void WeaponStep::Animate()
    {
        constexpr uint32_t kObjectAnimationEvent = 0x820EBB20;  // is called for each event in the animation
        constexpr int32_t kFirstChamber = 3, kSecondChamber = 4, kFirstLoaded = 7, kSecondLoaded = 8, kPutAway = 10;  // states of a weapon
        if (Load16(Data(ctx, weapon) + 336) == 0xFFFF)
            return;
        // {its animations' tag, .., +8 which animation, .., +44 (2 bytes) what has happened in this step, .., +50 (byte) bits}
        const uint32_t playing = data + SignedShort(data + 336);
        const uint32_t animation = Load16(playing + 10) < 0x8000
            ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(playing)), Load32(playing + 8)) : 0;
        Call(ctx, base, animations_step, playing, kObjectAnimationEvent, weapon, 0u, 0u, 0u);
        const bool isMoving = animation != 0 && Short(animation + 16) > 1;  // one with a single picture stands still
        if ((Load16(playing + 44) & 1) != 0)
        {
            // The middle of the animation. If that puts the next round into a barrel, the slide opens now
            const int32_t state = Short(Data(ctx, weapon) + 384);
            if (state == kFirstChamber || state == kSecondChamber)
                Call(ctx, base, weapon_barrel_open_slide, weapon, state == kFirstChamber ? 0u : 1u, 1u);
        }
        else if (Bit(Load8(playing + 50), 1) || !isMoving)
        {
            // The end. Back to state 0, but two states stay: loaded up (unless the first trigger still is), and put away
            const uint32_t dataNow = Data(ctx, weapon);
            const int32_t state = Short(dataNow + 384);
            int32_t next = 0;
            bool beginsAgain = isMoving;
            if (state == kFirstLoaded || state == kSecondLoaded)
            {
                const int32_t trigger = Byte(dataNow + kTriggers);
                const bool isStillLoaded = trigger == kLoadsUp || trigger == kIsLoaded;
                next = isStillLoaded ? 0 : state;
                beginsAgain = isMoving && !isStillLoaded;
            }
            else if (state == kPutAway)
            {
                next = state;
                beginsAgain = false;
            }
            if (beginsAgain || next != state)
                Call(ctx, base, weapon_set_state, weapon, uint32_t(next), 1u);
        }
        if (IsPlaying(playing) && True(Call(ctx, base, animation_state_holds, playing)) && Short(animation + 16) > 1)
            isActive = 1;
    }

    // The times until it is ready and until it can be seen, after it was taken out, and its power
    void WeaponStep::SwitchOn()
    {
        constexpr uint32_t kDetonatesWhenDropped = 10;  // bit of the weapon's file
        const auto WaitFor = [&](uint32_t bit, uint32_t time) {
            if (Is(bit))
                return;
            if (!CountDown8(data + time))
                SetBits16(data + 372, bit);
            isActive = 1;
        };
        WaitFor(kIsReady, 394);
        WaitFor(kCanBeSeen, 395);
        // It lies around, and it is one that blows up then
        if (TagHas(kDetonatesWhenDropped) && Load32(data + 16) == kNone && Bit(Load32(data + 4), 8))
            Call(ctx, base, item_begin_detonation, weapon);

        // Some weapons can be switched on and off: the power goes from 0 to 1 or back as fast as the weapon's file says, with an effect
        if ((Load16(data + 374) & kSwitchesPower) != 0)
        {
            const double wanted = Real(data + 416);
            ClearBits16(data + 372, kPowerIsHeard);
            StoreFloat(data + 416, wanted == zero ? one : zero);
        }
        const double before = Real(data + 412), wanted = Real(data + 416);
        if (before == wanted)
            return;
        const bool goesUp = before < wanted;
        if (!Is(kPowerIsHeard))
        {
            if (const uint32_t effect = Load32(definition + (goesUp ? 924 : 940)); effect != kNone)
                PlayEffect(effect);
            SetBits16(data + 372, kPowerIsHeard);
        }
        const double power = Real(data + 412), goal = Real(data + 416);
        const double next = goesUp ? Single(TickSeconds() * Real(definition + 1128) + power) : Less(power, Real(definition + 1132));
        const bool isAbove = next > goal;
        StoreFloat(data + 412, isAbove == goesUp ? goal : next);
        isActive = 1;
    }

    // It is too hot: it can't fire until it has cooled down, and the holder takes the eye from the scope
    void WeaponStep::Overheat(uint32_t kindOfWeapon)
    {
        constexpr uint32_t kOverheats = 14;  // what happens to a weapon, for the animation of its holder
        SetBits16(data + 372, kIsOverheated);
        const uint32_t dataNow = Data(ctx, weapon);
        if (const uint32_t holder = Load8(dataNow + 353) != 0 ? Load32(dataNow + 364) : kNone; holder != kNone)
            Call(ctx, base, unit_stop_zoom, holder, 0u);
        if (kindOfWeapon == weapon_kinds::kPlasmaPistol || kindOfWeapon == weapon_kinds::kSpartanLaser)
            ClearBits16(data + 372, kFiredSecond);
        Call(ctx, base, weapon_owner_play_animation, weapon, kOverheats);
        Call(ctx, base, object_hit_from_outside, weapon, Load32(definition + 540));
    }

    // Is it too hot? It cools down in each tick
    void WeaponStep::CoolDown()
    {
        constexpr uint32_t kIsCoolAgain = 15;                      // what happens to a weapon, for the animation of its holder
        constexpr uint32_t kOverheatEnds = 117, kUntilEvent = 1;   // the name of an animation, "o_h_exit", and up to where it is measured
        const uint32_t kindOfWeapon = SignedShort(definition + 1030);
        if (const double heat = Real(data + 396); heat > zero)
        {
            // Does a barrel fire, and does that make it hotter?
            bool isFiring = false, isHeating = false;
            const int32_t barrels = int32_t(Load32(definition + 1116));
            for (int32_t i = 0; i < barrels; ++i)
                if (const uint32_t barrel = data + kBarrels + uint32_t(i) * kBarrelSize; Load8(barrel + 1) == kFires || Load16(barrel + 6) != 0)
                {
                    isFiring = true;
                    if (Real(Load32(definition + 1120) + uint32_t(i) * kBarrelKindSize + 228) > zero)
                        isHeating = true;
                }
            // A Spartan Laser may end its shot first
            const bool isHot = !(heat < Real(definition + 488));
            const bool mayGoOn = isHot && kindOfWeapon == weapon_kinds::kSpartanLaser && isFiring && isHeating;
            if (isHot && !mayGoOn && !Is(kIsOverheated))
                Overheat(kindOfWeapon);
            if (!mayGoOn && !(Real(data + 408) > zero))
            {
                const uint32_t bits = Load16(data + 372);
                const bool isOverheated = (bits & kIsOverheated) != 0;
                double eachSecond = isOverheated ? Real(definition + 508) : zero;
                if (!(eachSecond > zero))
                    eachSecond = Real(definition + 500);
                // The more of the battery is used, the slower
                const double slower = Real(definition + 944);
                double cools = Single(TickSeconds() * eachSecond);
                if (slower > zero)
                {
                    Call(ctx, base, weapon_get_age, weapon);
                    cools = Single(-Single(ctx.f1.f64 * slower - one) * cools);
                }
                const double left = Single(Real(data + 396) - cools);
                StoreFloat(data + 396, left < zero ? zero : left);
                // The last animation begins so early that it is over when the weapon is cool
                if (isOverheated && (bits & kVentCloses) == 0)
                {
                    const int32_t found = int16_t(Call(ctx, base, first_person_animation_get_ticks, weapon, kOverheatEnds, kUntilEvent));
                    const int32_t ticks = found <= 1 ? 1 : found;
                    const double heatNow = Real(data + 396), limit = Real(definition + 484);
                    Store64(frame.Address(72), uint64_t(int64_t(ticks)));
                    if (!(-Single(Single(double(ticks)) * cools - heatNow) > limit))
                    {
                        SetBits16(data + 372, kVentCloses);
                        Call(ctx, base, weapon_owner_play_animation, weapon, kIsCoolAgain);
                    }
                }
            }
            if (Is(kIsOverheated) && Real(data + 396) < Real(definition + 484))
                ClearBits16(data + 372, kIsOverheated | kVentCloses);
            isActive = 1;
        }

        // An effect as long as it is too hot, such as steam. Not for the second of the ways to hold it
        constexpr uint32_t kSecondWay = 2;
        if (const uint32_t effect = Load32(definition + 524); effect != kNone)
        {
            const bool isSeen = Is(kIsOverheated) && Load8(data + 353) != kSecondWay;
            const uint32_t running = Load32(data + 612);
            if (isSeen && running == kNone)
                Store32(data + 612, PlayEffect(effect));
            else if (!isSeen && running != kNone)
            {
                Call(ctx, base, effect_mark_stopping, running, 1u);
                Store32(data + 612, kNone);
            }
        }
    }

    // More times to wait, and the numbers that the host has told
    void WeaponStep::TakeHostNumbers()
    {
        StoreFloat(data + 408, zero);
        CountDown16(data + 388);
        CountDown16(data + 386);
        // As a guest in a match this console counts shots by itself at first, so that nobody has to wait for the host. Some time after the last
        // shot it takes the host's numbers: the battery's, and for each magazine the rounds in reserve and the ones that are loaded
        if (!CountDown8(data + 383))
            return;
        if (Load8(data + 383) != 0)
        {
            isActive = 1;
            return;
        }
        const uint32_t dataNow = Data(ctx, weapon), definitionNow = TagData(Load32(dataNow));
        StoreFloat(dataNow + 400, Real(dataNow + 404));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definitionNow + 1092)); ++i)
        {
            const uint32_t magazine = dataNow + kMagazines + i * kMagazineSize, reserve = Load16(magazine + 8);
            Store16(magazine + 10, Load16(magazine + 12));
            Store16(magazine + 6, reserve);
        }
        Store8(dataNow + 383, 0);
    }

    // Which triggers are pulled: three bytes each at +26 and +30 of the frame, for the right one, the left one and the blow
    void WeaponStep::ReadTriggers()
    {
        const uint32_t orders = Load16(data + 374), dataNow = Data(ctx, weapon), ordersNow = Load16(dataNow + 374);
        const auto Note = [&](uint32_t at, uint32_t order) { Store8(frame.Address(at), (orders & order) != 0 ? 1 : 0); };
        Note(26, kPullsRight);
        Note(27, kPullsLeft);
        Note(28, kMelee);
        Note(30, kLoadsRight);
        Note(31, kLoadsLeft);
        Store8(frame.Address(32), 0);
        mayNotFire = (ordersNow & kMayNotFire) != 0 || Short(dataNow + 386) > 0 || Short(dataNow + 388) > 0
            || (Load16(dataNow + 372) & kIsOverheated) != 0;
        if (mayNotFire)
        {
            Store8(data + 380, 0);
            Store8(frame.Address(16), 1);
            isActive = 1;
        }
    }

    // One trigger of the weapon: counts its times down, and does what its state and its kind ask for
    void WeaponStep::UpdateTrigger(uint32_t number)
    {
        constexpr uint32_t kFollowsLikeHumans = 1;    // how the weapon follows targets (+1032): as the weapons of the humans do
        constexpr uint32_t kFirst = 8, kSecond = 10;  // where the numbers of its two barrels are in the weapon's file
        enum Action : uint32_t { kFire = 0, kChargeUp = 1, kTrack = 2, kFireOther = 3 };  // what a short or a long pull can do
        const uint32_t trigger = data + kTriggers + number * kTriggerSize, bitsAt = trigger + 6;
        // Its part of the weapon's file {.., +4 (2 bytes) which finger, +6 (2 bytes) TriggerKind, +8 and +10 (2 bytes each) its two barrels, ..,
        // +24 and +26 (2 bytes each) Action for a long and a short pull, .., +36 (2 bytes) what happens when it is loaded for too long, +38
        // (2 bytes) how far a finger goes back to let go, .., +60 and +92 the effects while it loads up, +96 what that takes from the battery in
        // each second, .., +140 the time for a quick shot}
        const uint32_t kindData = Load32(definition + 1108) + number * kTriggerKindSize, kind = SignedShort(kindData + 6);
        const auto Has = [&](uint32_t bit) { return (Load16(bitsAt) & bit) != 0; };
        CountDown16(trigger + 4);
        if (CountDown8(trigger + 2))
            isActive = 1;
        const bool followsAim = Load16(definition + 1032) == kFollowsLikeHumans && kind == kLatch && player != kNone;
        if (followsAim)
            isActive = 1;
        // Is it pulled, or pulled only to load it up?
        bool isPulled = false, onlyLoads = false;
        if (!mayNotFire)
        {
            const uint32_t finger = SignedShort(kindData + 4);
            isPulled = Has(kIsHeldForIt) || Load8(finger + frame.Address(26)) != 0;
            onlyLoads = Load8(finger + frame.Address(30)) != 0;
        }
        const bool isLetGo = !isPulled && !mayNotFire;

        // Asks a barrel for a shot, if it can fire now. UpdateBarrel does the rest
        const auto Ask = [&](uint32_t barrel) { Call(ctx, base, weapon_barrel_ask_for_shot, weapon, barrel, 1u); };
        const auto Fire = [&](uint32_t which) {
            const uint32_t barrel = Load16(kindData + which);
            if (barrel == kNoBarrel || !True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, barrel, 0u)))
                return false;
            Ask(Load16(kindData + which));
            return true;
        };
        // One shot for this pull: the next one only after it was let go
        const auto FireOnce = [&](uint32_t which) {
            if (Fire(which))
                ClearBits16(bitsAt, kWasLetGo);
        };
        // Tells a barrel that its trigger was let go
        const auto LetGo = [&](uint32_t which) {
            Call(ctx, base, weapon_barrel_let_go, weapon, uint32_t(Load16(kindData + which)));
        };
        const auto MayLoadUp = [&] { return True(Call(ctx, base, weapon_trigger_may_fire, weapon, number)); };
        const auto LoadUp = [&] { Call(ctx, base, weapon_trigger_begin_charging, weapon, number); };
        const auto GiveOut = [&] { Call(ctx, base, weapon_trigger_release_charge, weapon, number); };
        const auto LockOn = [&] { Call(ctx, base, weapon_trigger_begin_lock_on, weapon, number); };
        const auto HoldLock = [&] { Call(ctx, base, weapon_trigger_hold_lock_on, weapon, number); };
        const auto Reset = [&](uint32_t forgetsPull) { Call(ctx, base, weapon_trigger_reset, weapon, number, forgetsPull); };
        const auto Rest = [&] {
            const uint32_t now = Data(ctx, weapon) + kTriggers + number * kTriggerSize;
            Store16(now + 4, 0);
            Store8(now, kRests);
        };
        const auto ForgetFinger = [&] {
            Store8(data + 377, 0);
            Store8(data + 376, 0);
        };
        const auto HasRecentTarget = [&](uint32_t targetAt, uint32_t partAt) {
            return True(Call(ctx, base, weapon_get_recent_target, weapon, frame.Address(targetAt), frame.Address(partAt)));
        };
        // What a unit aims at becomes the weapon's target, if such a weapon can follow that part of it
        const auto TakeAimedTarget = [&](uint32_t unit, uint32_t targetAt, uint32_t partAt) {
            if (!True(Call(ctx, base, unit_get_trackable_target, unit, frame.Address(targetAt), frame.Address(partAt))))
                return;
            const uint32_t part = Load8(frame.Address(partAt));
            Store32(data + 420, Load32(frame.Address(targetAt)));
            Store8(data + 382, part);
            HoldLock();
        };
        // Tells the players in a unit that a weapon follows it or holds it as a target. Is that target alive?
        enum Warning : uint32_t { kIsFollowed = 2, kIsHeld = 4 };
        const auto Warn = [&](uint32_t warning) {
            constexpr uint32_t kUnitTypes = 0x1003;  // one bit for each type of object: bipeds, vehicles and giants
            const uint32_t target = Load32(data + 420);
            if (target == kNone)
                return false;
            const uint32_t targetData = Call(ctx, base, object_try_and_get_and_verify_type, target, kNone);
            if (targetData == 0)
                return true;  // (gone: the next step will notice that)
            if ((ShiftBit(Signed8(Load8(targetData + 154))) & kUnitTypes) != 0)
                Call(ctx, base, object_set_player_timers, target, kNone, warning);
            return !Bit(Load32(targetData + 276), 2);
        };
        // Seconds in ticks, at most 255
        const auto TicksOf = [&](double seconds, uint32_t wideAt, uint32_t numberAt) {
            const uint32_t eachSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
            Store64(frame.Address(wideAt), uint64_t(int64_t(int32_t(eachSecond))));
            Store32(frame.Address(numberAt), ToWhole(Single(ToReal(eachSecond) * seconds + Real(kHalf))));
            const uint32_t ticks = Load32(frame.Address(numberAt));
            return int32_t(ticks) >= 255 ? 255 : ticks;
        };
        // A player who loads it up can feel that more and more, for example as a rumble. The weapon's file says how
        const auto FeelLoad = [&] {
            const uint32_t response = Load32(kindData + 92);
            if (response == kNone || player == kNone)
                return;
            constexpr uint32_t kNobody = 0x82029720, kUp = 0x8203AAE4;  // who did it, and from which direction: 0, 0, 1
            Call(ctx, base, weapon_trigger_get_charge_fraction, weapon, number);
            const double part = ctx.f1.f64;
            const uint32_t holder = Call(ctx, base, weapon_get_holder, weapon);
            Store8(frame.Address(7), 0);
            ctx.f1.f64 = zero;
            ctx.f2.f64 = part;
            Call(ctx, base, damage_response_start_for_users, holder, kNone, response, kNobody, kUp, 0u, 0u, 0u);
        };

        // What a finger does while the trigger is at rest
        const auto BeginPull = [&] {
            switch (kind)
            {
            case kSpew:
            {
                const uint32_t barrel = isPulled || onlyLoads ? Load16(kindData + kFirst) : kNoBarrel;
                if (barrel != kNoBarrel && True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, barrel, 0u)))
                {
                    // Notes for a tenth of a second that a stream of shots has just begun
                    if (!Has(kStreamBegan))
                    {
                        SetBits16(bitsAt, kStreamBegan);
                        Store8(trigger + 2, TicksOf(Real(kWeaponHoldSeconds), 80, 44));
                    }
                    Ask(Load16(kindData + kFirst));
                }
                else
                    ClearBits16(bitsAt, kStreamBegan);
                if (!isPulled || onlyLoads)
                    LetGo(kFirst);
                break;
            }
            case kLatch:
                if (!isPulled)
                {
                    SetBits16(bitsAt, kWasLetGo);
                    LetGo(kFirst);
                }
                else if (Has(kWasLetGo))
                    FireOnce(kFirst);
                if (followsAim)
                    TakeAimedTarget(Call(ctx, base, unit_get_controlling_unit, weapon), 48, 18);
                break;
            case kLatchAutofire:
                if (mayNotFire)
                {
                    ForgetFinger();
                    Store8(data + 379, 0);
                }
                else if (Load8(data + 376) != 0 || Load8(data + 377) != 0)
                {
                    const uint32_t isShort = frame.Address(19), isLong = frame.Address(20), endsNow = frame.Address(21);
                    Call(ctx, base, weapon_trigger_update, weapon, number, isShort, isLong, endsNow);
                    const auto Do = [&](uint32_t action, uint32_t own, uint32_t other, bool needsNoTarget) {
                        if (action == kFire)
                            Fire(own);
                        else if (action == kFireOther)
                            Fire(other);
                        else if (action == kChargeUp && MayLoadUp())
                            LoadUp();
                        else if (action == kTrack && needsNoTarget)
                            HoldLock();
                        else if (action == kTrack)
                            Call(ctx, base, weapon_trigger_begin_tracking, weapon, number);
                    };
                    if (Load8(isShort) != 0)
                    {
                        SetBits16(bitsAt, kDidShortPull);
                        Do(SignedShort(kindData + 26), kFirst, kSecond, false);
                    }
                    if (Load8(isLong) != 0)
                    {
                        SetBits16(bitsAt, kDidLongPull);
                        Do(SignedShort(kindData + 24), kSecond, kFirst, player == kNone);
                    }
                    if (Load8(endsNow) != 0)
                    {
                        ClearBits16(bitsAt, kDidShortPull | kDidLongPull);
                        LetGo(kFirst);
                        LetGo(kSecond);
                    }
                }
                else if (!onlyLoads)
                {
                    ClearBits16(bitsAt, kDidShortPull | kDidLongPull);
                    LetGo(kFirst);
                    LetGo(kSecond);
                }
                else if (Load16(kindData + 24) == kChargeUp && MayLoadUp())
                {
                    LoadUp();
                    SetBits16(bitsAt, kOnlyLoads);
                }
                break;
            case kCharge:
            case kSwordCharge:
                if ((isPulled || onlyLoads) && MayLoadUp())
                {
                    if (onlyLoads)
                        SetBits16(bitsAt, kOnlyLoads);
                    LoadUp();
                }
                else
                    LetGo(kFirst);
                break;
            case kLatchZoom:
                if (isPulled && Has(kWasLetGo))
                    FireOnce((Load16(data + 374) & kZooms) != 0 ? kSecond : kFirst);
                else if (Load8(SignedShort(kindData + 4) + frame.Address(26)) == 0)
                {
                    SetBits16(bitsAt, kWasLetGo);
                    LetGo(kFirst);
                    LetGo(kSecond);
                }
                break;
            case kLatchRocketLauncher:
                if (!isPulled)
                {
                    // A player who lets go soon wants a shot without a target
                    if (Has(kMayFireQuickly) && Load8(trigger + 1) != 0 && player != kNone)
                        Fire(kFirst);
                    Store16(bitsAt, (Load16(bitsAt) & ~(kMayFireQuickly | kQuickTimeRuns)) | kWasLetGo);
                    LetGo(kFirst);
                    LetGo(kSecond);
                }
                else if (Has(kWasLetGo) && True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, 0u, 0u)))
                {
                    if (!Has(kQuickTimeRuns))
                    {
                        const uint32_t ticks = TicksOf(Real(kindData + 140), 88, 52);
                        SetBits16(bitsAt, kQuickTimeRuns);
                        Store8(trigger + 1, ticks);
                    }
                    else
                        CountDown8(trigger + 1);
                    SetBits16(bitsAt, kMayFireQuickly);
                    // A character without a player doesn't wait for a target
                    if (player == kNone)
                        FireOnce(kSecond);
                    else if (HasRecentTarget(64, 23))
                    {
                        LockOn();
                        ClearBits16(bitsAt, kMayFireQuickly);
                    }
                }
                break;
            case kSpewCharge:
                if (!isPulled && !onlyLoads)
                {
                    SetBits16(bitsAt, kWasLetGo);
                    LetGo(kFirst);
                    if (Load16(kindData + kSecond) != kNoBarrel)
                        LetGo(kSecond);
                }
                else if (MayLoadUp() && Has(kWasLetGo))
                {
                    if (onlyLoads)
                        SetBits16(bitsAt, kOnlyLoads);
                    LoadUp();
                    ClearBits16(bitsAt, kWasLetGo);
                }
                // The battery is empty: the second barrel gets the order, and shows that nothing comes out
                else if (Has(kWasLetGo) && True(Call(ctx, base, weapon_battery_is_empty, weapon)))
                    if (const uint32_t barrel = Load16(kindData + kSecond); barrel != kNoBarrel)
                        Ask(barrel);
                break;
            }
        };

        // It is loaded up. That uses the battery, and it can't stay so forever
        const auto StayLoaded = [&] {
            if (const double eachSecond = Real(kindData + 96); eachSecond > zero && !True(Call(ctx, base, weapon_has_infinite_ammo, weapon)))
            {
                const double used = Real(data + 400);
                const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
                Store64(frame.Address(96), uint64_t(int64_t(int32_t(ticksPerSecond))));
                StoreFloat(data + 400, ClampToUnit(Single(Single(eachSecond / ToReal(ticksPerSecond)) + used)));
                if (True(Call(ctx, base, weapon_battery_is_empty, weapon)) && !Has(kOnlyLoads))
                {
                    StoreFloat(data + 400, one);
                    GiveOut();
                }
                Call(ctx, base, weapon_wait_for_host_numbers, weapon);
                Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
                isActive = 1;
            }
            FeelLoad();
            if (Has(kOnlyLoads))
            {
                // It was only kept loaded, so it ends without a shot. A plasma pistol also does that when it gets too hot
                const bool isOver = !onlyLoads && !mayNotFire;
                if (isOver || (Load16(definition + 1030) == weapon_kinds::kPlasmaPistol && Is(kIsOverheated)))
                {
                    Reset(0);
                    ClearBits16(bitsAt, kOnlyLoads);
                }
            }
            else
            {
                if (isLetGo)
                {
                    // The load comes out. Only a trigger with short and long pulls may be let go so slowly that nothing happens
                    const uint32_t finger = Load8(data + 376), back = Load8(data + 377) - finger;
                    const bool isQuick = int32_t(back) > int32_t(uint32_t(Load16(kindData + 38)));
                    if (isQuick || (back == 0 && finger == 0) || kind != kLatchAutofire)
                    {
                        GiveOut();
                        ForgetFinger();
                    }
                    else
                    {
                        Reset(1);
                        Call(ctx, base, weapon_owner_play_animation, weapon, 0u);
                        Store8(data + 379, kNone);
                    }
                }
                // Loaded for too long: the weapon's file says what happens then
                if (Load16(trigger + 4) == 0)
                {
                    constexpr uint32_t kExplode = 1, kDischarge = 2;
                    const uint32_t end = SignedShort(Load32(TagData(Load32(Data(ctx, weapon))) + 1108) + number * kTriggerKindSize + 36);
                    if (end == kExplode)
                        Call(ctx, base, weapon_blow_up, weapon);
                    else if (end == kDischarge)
                        GiveOut();
                }
            }
            if (kind == kLatchAutofire)
            {
                Store8(data + 377, Load8(data + 376));
                isActive = 1;
            }
        };

        // It looks for a target, or has one and needs some time to be sure of it
        const auto LookForTarget = [&](uint32_t state) {
            if (isLetGo)
            {
                // The shot goes out without a target: always for a rocket launcher, for others only soon after the pull
                if (state != kFollowsToo && (kind == kLatchRocketLauncher || Load8(trigger + 1) != 0))
                    FireOnce(kFirst);
                Reset(0);
                return;
            }
            CountDown8(trigger + 1);
            if (state != kLocksOn)
            {
                if (HasRecentTarget(72, 24))
                    LockOn();
                return;
            }
            if (!HasRecentTarget(56, 17))
            {
                Rest();
                return;
            }
            const uint32_t target = Load32(frame.Address(56));
            if (Load32(data + 420) == target)
            {
                Store8(data + 382, Load8(frame.Address(17)));
                if (Load16(trigger + 4) == 0)
                    HoldLock();
            }
            else
            {
                // Another one: begin again
                LockOn();
                const uint32_t part = Load8(frame.Address(17));
                Store32(data + 420, target);
                Store8(data + 382, part);
            }
            Warn(kIsFollowed);
        };

        // It holds a target
        const auto KeepLock = [&] {
            if (kind == kLatch)
            {
                if (!isPulled)
                {
                    SetBits16(bitsAt, kWasLetGo);
                    // The same as LetGo(kFirst); the original has these steps here once more
                    if (const int32_t which = Short(kindData + kFirst); which >= 0 && which < 2)
                        if (const uint32_t barrel = Data(ctx, weapon) + kBarrels + uint32_t(which) * kBarrelSize; Load8(barrel + 1) != kFires)
                            ClearBits16(barrel + 4, kIsKeptPulled);
                }
                else if (Has(kWasLetGo))
                    FireOnce(kFirst);
            }
            else if (isLetGo)
            {
                Fire(kSecond);
                Reset(0);
                return;
            }
            const uint32_t holder = Call(ctx, base, weapon_get_holder, weapon);
            CountDown8(trigger + 1);
            TakeAimedTarget(holder, 60, 22);
            if (!Warn(kIsHeld))
                Rest();
            // Its time is over. (Only for players)
            if (Load16(trigger + 4) == 0 && player != kNone)
            {
                Store32(data + 420, kNone);
                Rest();
            }
        };

        const uint32_t state = uint32_t(Byte(trigger));
        switch (state)
        {
        case kRests:
            BeginPull();
            break;
        case kLoadsUp:
            if (Load16(trigger + 4) == 0)
            {
                Call(ctx, base, weapon_trigger_is_charged, weapon, number);
                break;
            }
            FeelLoad();
            if (isPulled || onlyLoads)
            {
                if (kind == kSpewCharge)
                    Ask(Load16(kindData + kFirst));
                break;
            }
            // Let go too early: a usual shot
            if (Has(kOnlyLoads))
                ClearBits16(bitsAt, kOnlyLoads);
            else if (const uint32_t barrel = Load16(kindData + kFirst); barrel != kNoBarrel)
                Ask(barrel);
            SetBits16(bitsAt, kWasLetGo);
            Reset(0);
            break;
        case kIsLoaded:
            StayLoaded();
            break;
        case kFollows:
        case kFollowsToo:
        case kLocksOn:
            LookForTarget(state);
            break;
        case kIsLockedOn:
            KeepLock();
            break;
        }
        if (Load8(trigger) != kRests || isPulled || onlyLoads)
            isActive = 1;
        // The effect while it loads up grows with the load
        if (const uint32_t effect = Load32(trigger + 8); effect != kNone)
        {
            Call(ctx, base, weapon_trigger_get_charge_fraction, weapon, number);
            ctx.f2.f64 = zero;
            Call(ctx, base, effect_system_set_scales, effect, Load32(kindData + 60), 0u, 0u, 0u);
        }
    }

    // Lets a barrel fire, if it can in this tick, or begin to recover when its burst is over. Is it still at it?
    bool WeaponStep::Shoot(uint32_t number)
    {
        const uint32_t barrel = data + kBarrels + number * kBarrelSize;
        const uint32_t mayStop = frame.Address(17), mustStop = frame.Address(18), isHeldBack = frame.Address(16);
        Store8(mayStop, 0);
        Store8(mustStop, 0);
        Store8(isHeldBack, 0);
        if (mayNotFire)
        {
            Call(ctx, base, weapon_barrel_start_recovery, weapon, number, 0u);
            return false;
        }
        const bool canFire = True(Call(ctx, base, weapon_barrel_can_fire, weapon, number, mayStop, mustStop, isHeldBack));
        const bool isAsked = (Load16(barrel + 4) & kIsAsked) != 0;
        if ((!canFire && Load8(mustStop) != 0) || (Load8(mayStop) != 0 && !isAsked))
        {
            Call(ctx, base, weapon_barrel_start_recovery, weapon, number, uint32_t(Load8(isHeldBack)));
            return false;
        }
        if (!canFire)
        {
            // Between two shots: counts the ticks, up to 127
            const int32_t ticks = Byte(barrel) + 1;
            Store8(barrel, uint32_t(ticks > 127 ? 127 : ticks));
            return true;
        }
        ClearBits16(barrel + 4, kIsAsked);
        Call(ctx, base, weapon_barrel_discharge, weapon, number, 0u);
        return true;
    }

    // One barrel of the weapon: fires if a trigger has asked for it, recovers after that, and all its numbers go back with time
    void WeaponStep::UpdateBarrel(uint32_t number)
    {
        const uint32_t barrel = data + kBarrels + number * kBarrelSize, state = barrel + 1, wait = barrel + 2, bitsAt = barrel + 4;
        // Its part of the weapon's file {bits, .., +20 how far it turns, +24 from which speed on it looks different, .., +96 and +268 to +292 how
        // much some numbers change in a second}
        const uint32_t kindData = Load32(definition + 1120) + number * kBarrelKindSize;
        if (const double slide = Real(barrel + 20); slide > zero)
            GoBack(barrel + 20, slide, Real(kindData + 276));
        if (const double light = Real(barrel + 24); light > zero)
            GoBack(barrel + 24, light, Real(kindData + 272));
        CountDown16(wait);
        if (Load8(state) == kIsAtRest && CountDown8(barrel + 47))
        {
            if (Load8(barrel + 47) == 0)
                Call(ctx, base, weapon_barrel_start_recovery, weapon, number, 0u);
            isActive = 1;
        }

        bool isFiring = false;
        switch (uint32_t(Byte(state)))
        {
        case kIsAtRest:
        {
            const uint32_t bits = Load16(bitsAt);
            Store16(bitsAt, bits & ~kSeventhBit);
            if (mayNotFire)
                Store16(bitsAt, bits & ~(kSeventhBit | kIsAsked));
            else if ((bits & kIsAsked) != 0)
            {
                // Some barrels don't begin while the other one fires or recovers
                constexpr uint32_t kNotWhileOtherFires = 9, kNotWhileOtherRecovers = 10;
                const uint32_t rules = Load32(kindData);
                bool mustWait = false;
                if ((Bit(rules, kNotWhileOtherFires) || Bit(rules, kNotWhileOtherRecovers)) && int32_t(Load32(definition + 1116)) > 1)
                {
                    const uint32_t other = Load8(data + kBarrels + (number == 0 ? kBarrelSize : 0) + 1);
                    mustWait = (other == kFires && Bit(rules, kNotWhileOtherFires)) || (other == kEndsRecovery && Bit(rules, kNotWhileOtherRecovers));
                }
                if (!mustWait)
                    Store8(state, kFires);
                isActive = 1;
            }
            // Nobody asks for a shot: time to load the weapon, if it is empty
            else if (True(Call(ctx, base, weapon_load_if_empty, weapon, number)))
                isActive = 1;
            if (Load8(state) == kFires)
                isFiring = Shoot(number);
            break;
        }
        case kFires:
            isFiring = Shoot(number);
            break;
        case kRecoversAndLoads:
            if (True(Call(ctx, base, weapon_load_if_empty, weapon, number)))
                isActive = 1;
            [[fallthrough]];
        case kRecovers:
            if (Load16(wait) == 0)
                Call(ctx, base, weapon_barrel_end_recovery, weapon, number);
            break;
        case kEndsRecovery:
            if (Load16(wait) == 0)
            {
                constexpr uint32_t kKeepsOrder = 11;  // a finger that stays on the trigger fires again
                const uint32_t dataNow = Data(ctx, weapon), rules = Load32(Load32(TagData(Load32(dataNow)) + 1120) + number * kBarrelKindSize);
                const uint32_t barrelNow = dataNow + kBarrels + number * kBarrelSize;
                Store8(barrelNow, 0);
                Store16(barrelNow + 6, 0);
                Store8(barrelNow + 1, kIsAtRest);
                if (!Bit(rules, kKeepsOrder))
                    ClearBits16(barrelNow + 4, kIsAsked);
            }
            break;
        }
        if (Load8(state) != kIsAtRest || Short(wait) > 0)
            isActive = 1;

        // How fast it fires: more while it does, less afterwards. From some speed on it looks different, such as the turning barrels of a
        // machine gun
        const uint32_t speedAt = barrel + 16;
        const auto LookFast = [&](bool isFast) {
            const uint32_t model = Call(ctx, base, object_get_model_source, weapon);
            Call(ctx, base, object_choose_versions_again, model, 0u, 0u, isFast ? kNone : 0u, 0u);
            const uint32_t bits = Load16(bitsAt);
            Store16(bitsAt, isFast ? bits | kLooksFast : bits & ~kLooksFast);
        };
        const bool looksFast = (Load16(bitsAt) & kLooksFast) != 0;
        if (isFiring)
        {
            const double speed = Single(TickSeconds() * Real(kindData + 280) + Real(speedAt)), limit = Real(kindData + 24);
            StoreFloat(speedAt, speed > one ? one : speed);
            if (limit != zero && !looksFast && Real(speedAt) > limit)
                LookFast(true);
        }
        else
        {
            if (const double speed = Real(speedAt); speed > zero)
            {
                const double left = Less(speed, Real(kindData + 284));
                StoreFloat(speedAt, left < zero ? zero : left);
                isActive = 1;
            }
            if (looksFast && Real(speedAt) < Real(kindData + 24))
                LookFast(false);
        }
        // How far the barrels have turned: a byte, so it begins again after a whole turn
        if (const double speed = Real(speedAt); speed > zero)
        {
            constexpr uint32_t kSeventh = 0x8200097C, kByteLimit = 0x82000A2C, kPerByte = 0x82039294;  // 1/7, 255 and 1/255
            const uint32_t turned = Load8(data + 381), turnedAt = frame.Address(40);
            const double scale = Real(kindData + 20);
            Store64(frame.Address(96), uint64_t(turned));
            double step = Single(speed * Real(kSeventh));
            if (scale > zero)
                step = Single(step * scale);
            const double next = Single(step + Single(Single(double(turned)) * Real(kPerByte)));
            Store32(turnedAt, uint32_t(ppc::Fctidz(Single(next * Real(kByteLimit)))));
            Store8(data + 381, Load32(turnedAt));
        }
        // How far its shots go astray: more with each shot, and less with time
        if (isFiring)
        {
            Call(ctx, base, weapon_barrel_grow_error, weapon, number);
            isActive = 1;
            return;
        }
        if (const double astray = Real(barrel + 28); astray > zero)
        {
            // There are two numbers for that: with one weapon, and with one in each hand
            const double withTwo = Single(Real(kindData + 96) * secondShare);
            GoBack(barrel + 28, astray, Single(Single(one - secondShare) * Real(kindData + 292) + withTwo));
        }
        if (const double turned = Real(barrel + 32); turned > zero)
            GoBack(barrel + 32, turned, Real(kindData + 268));
    }

    // Every shape of the physics begins alike {its functions, +4 (2 bytes) how large its memory is, +6 (2 bytes) how many use it, +8 a number for
    // the one who made it, +12 its kind}. A shape in a tag is never given back: its size is 0, and it doesn't count its users
    void KeepShape(uint32_t shape, uint32_t owner)
    {
        Store16(shape + 6, 128);
        Store32(shape + 8, owner);
        Store16(shape + 4, 0);
    }
    void MakeShape(uint32_t shape, uint32_t kind, uint32_t functions, uint32_t owner)
    {
        Store32(shape + 12, kind);
        Store32(shape, functions);
        KeepShape(shape, owner);
    }
}

// Works out how a character on foot moves in this step of the game: in which direction and how fast, whether it may go sideways, and whether
// it jumps, climbs or leaps, because its way leads over an edge or because something is in its way. The game asks this for all characters whose
// body walks, once for each step of their way that ends just now.
//   In:  r3 the character {.., +20 its body, .., +92 its kind, .., +822 (bool) .., +825 (bool) flies, .., +856 where it is, .., +896 (bool) has no
//        control over its body, .., +904 its vehicle, .., +912 the gun that it uses, +916 (bool) can't walk, .., +940 where it looks, .., +1196 its
//        enemy, .., +1568 (bool) goes straight to a point, .., +1592 a leap that it wants {(bool) it does, +3 (bool) with a direction, +4 the
//        direction, +12 and +16 seconds, +20 ..}, .., +1622 (bool) zigzags, .., +1628 and +1629 (bools) crouches when it stands, and when it goes,
//        .., +1720 bits, +1724 (2 bytes) what kind of goal, .., +1828 its way, +1892 what is in its way, +1896 (2 bytes) bits about that, ..,
//        +2308 (2 bytes) time of the zigzag, .., +2596 its stance, .., +2616 its buttons}; r4 the way to the end of this step; r5 where to put the
//        direction in which its body points; r6 where to put how it moves
//   Out: r3 = 0 it goes on, 1 it has arrived at the end of the step, 2 it can't move now
// (name unconfirmed)
H3_REPLACE_INT(820C5240, actor_choose_movement, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kGoing = 0, kArrived = 1, kCannotMove = 2 };  // how a step ends
    enum ActorBits : uint32_t  // +1720 of the character
    {
        kGoes = 1 << 0,
        kKeepsFacing = 1 << 1,      // goes sideways or backwards, so that it can look at its enemy
        kBit4 = 1 << 4,             // only taken away here; what it means isn't known
        kHasLeapDirection = 1 << 6,
        kLooksAlongWay = 1 << 9,
        kLooksElsewhere = 1 << 10,
        kRunsToPlace = 1 << 26      // far from its place and from its enemy: it runs there, and looks ahead
    };
    enum MovementBits : uint32_t  // the first number of the character's settings for movement
    {
        kNoSideStep = 1 << 1,
        kHopsToCover = 1 << 3,
        kHopsToEnd = 1 << 4,
        kPrefersWalls = 1 << 8,
        kHasFlyingMode = 1 << 9
    };
    enum StepKinds : uint32_t { kJumpStep = 1, kHoistStep = 5, kWallStep = 6, kWalkStep = 0xFFFF };  // how a step of the way is done
    enum EdgeBits : uint32_t { kBit0 = 1 << 0, kIsTurned = 1 << 2 };  // of a marked edge; what the first one means isn't known
    enum ObstacleBits : uint32_t { kCanLeapOver = 1 << 1, kCanMount = 1 << 4 };                      // +1896 of the character
    constexpr uint32_t kFlying = 1 << 1;         // a bit of the character's general settings
    constexpr uint32_t kMountHints = 0xE0;       // it can climb on things as high as a step, half as high as it is, or as high
    constexpr uint32_t kFiringPosition = 3;      // a kind of goal
    constexpr uint32_t kOnWall = 4;              // how a character's body moves
    constexpr uint32_t kStepSize = 28, kEdgeSize = 20, kPropSize = 60;
    constexpr uint32_t kForwardVector = 0x8203AACC, kUpVector = 0x8203AAE4;  // {1, 0, 0} and {0, 0, 1}
    constexpr uint32_t kMinusOne = 0x82032938, kLeastSway = 0x82022510, kFullSwayFrom = 0x8202A254;  // -1, 0.8 and 1.6
    constexpr uint32_t kSwayGrowth = 0x8202B210, kTurnFor = 0x82026484, kNearlySame = 0x82028BEC;    // 1.25, 1.5 and 0.99
    constexpr uint32_t kTwo = 0x820242D8, kFar = 0x82024264, kFarSquared = 0x82022BA0;               // 2, 5 and 16
    constexpr uint32_t kSimilar = 0x82058C40;    // 0.95, as a double
    constexpr uint32_t kDirections = 0x8203AAC8;  // {1, the x axis, the y axis, the z axis, ..}
    constexpr uint32_t kProtected = 140;         // "protected", a set of movements

    const uint32_t handle = ctx.r3.u32, wayAhead = ctx.r4.u32, forwardOut = ctx.r5.u32, speedOut = ctx.r6.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 976);
    const uint32_t point = frame.Address(8);         // three numbers for several purposes
    const uint32_t direction = frame.Address(32);    // where it goes, with length 1
    const uint32_t sway = frame.Address(64);
    Store32(home + 20, handle);
    Store32(home + 28, wayAhead);
    Store32(frame.Address(80), uint32_t(uint16_t(handle)) * 2700);
    const uint32_t actor = Actor(ctx, handle), bitsAt = actor + 1720, look = actor + 940;
    // What it can do: how it walks, jumps and climbs {bits, +4 how wide it is, .., +28 what it can climb}, or 0
    const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    const uint32_t unit = Load32(actor + 20);
    const uint32_t lookAtFirst[3] = { Load32(look), Load32(look + 4), Load32(look + 8) };
    Store32(frame.Address(76), movement);
    Store8(frame.Address(48), 0);
    Store32(frame.Address(56), kDirections);
    Store8(frame.Address(49), 0);

    const auto Unit = [&] { return Load32(actor + 20); };
    const auto SetBits = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) | bits); };
    const auto ClearBits = [&](uint32_t bits) { Store32(bitsAt, Load32(bitsAt) & ~bits); };
    const auto HasBits = [&](uint32_t bits) { return (Load32(bitsAt) & bits) != 0; };
    const auto Can = [&](uint32_t bits) { return movement != 0 && (Load32(movement) & bits) != 0; };
    const auto IsReacting = [&] { return True(Call(ctx, base, unit_has_active_stimulus, Unit())); };  // to a hit, for example
    // It has found a way {+1836 (bool), .., +1898 (byte) how many steps, +1899 (byte) which one, +1900 the steps}, and isn't there yet
    const auto IsOnWay = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };
    const auto BodyState = [&](uint32_t body) {
        const uint32_t data = Data(ctx, body);
        return Load32(data + SignedShort(data + 358));
    };
    // In a fight it can go in any direction while it looks at its enemy
    const auto IsFightingStance = [](uint32_t stance) {
        return stance == names::kCombat || stance == names::kArmored || stance == kProtected;
    };

    // On a wall, "up" is away from the wall; for all others it is up
    const uint32_t bodyState = BodyState(unit);
    const bool hasOwnUp = bodyState == motor_states::kClimb || bodyState == motor_states::kLeap;
    const uint32_t up = hasOwnUp ? Data(ctx, unit) + 108 : kUpVector;
    // Which step of its way is it at {(2 bytes) kind, .., +4 where it leads to, +8 which marked edge, +12 the place}, and is it the last?
    uint32_t step = 0;
    if (IsOnWay())
    {
        const int32_t index = Byte(actor + 1899);
        Store8(frame.Address(48), Byte(actor + 1898) - 1 - index == 0 ? 1 : 0);
        step = actor + 1900 + uint32_t(index) * kStepSize;
    }

    // The direction, without what points up or down
    Copy(direction, wayAhead, 12);
    const double zero = Real(kZero);
    Store32(frame.Address(52), kFarSquared);
    if (hasOwnUp)
    {
        // up x (way x up): what is left when the part along "up" is taken away
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
        const double sideY = Single(x * upZ - Single(upX * z)), sideZ = Single(upX * y - Single(x * upY));
        const double sideX = Single(upY * z - Single(upZ * y));
        StoreFloat(direction, Single(upZ * sideY - Single(upY * sideZ)));
        StoreFloat(direction + 8, Single(sideX * upY - Single(upX * sideY)));
        StoreFloat(direction + 4, Single(upX * sideZ - Single(sideX * upZ)));
    }
    else
        StoreFloat(direction + 8, zero);
    Call(ctx, base, vector3d_normalize, direction);
    double distance = ctx.f1.f64;
    // On a wall the whole length counts, if the step isn't simply walked
    if (hasOwnUp && step != 0 && Load16(step) != kWalkStep)
    {
        const double y = Real(wayAhead + 4), x = Real(wayAhead), z = Real(wayAhead + 8);
        distance = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    }
    // Nowhere to go: the direction is that in which it looks
    if (distance == zero)
        Copy(direction, look, 12);
    uint32_t directionX = Load32(direction);

    // Is it there? A script can send it straight to a point (+1568); that ends elsewhere. At a corner it may turn a little before the end
    uint32_t end = kArrived;
    if (Load8(actor + 1568) != 0)
        end = kGoing;
    else if (IsOnWay())
    {
        ctx.f1.f64 = distance;
        end = Call(ctx, base, actor_may_cut_corner, handle, direction);
    }
    Call(ctx, base, actor_update_berserk_and_weapon, handle);

    // It must go, but its body is in a state in which it can't walk: that has to end first
    if (end == kGoing && movement != 0)
    {
        const uint32_t body = Unit();
        if (!True(Call(ctx, base, unit_has_active_stimulus, body)) && IsOnWay())
        {
            const uint32_t state = BodyState(body);
            bool isDone = false;
            const auto TakeOff = [&] { Call(ctx, base, unit_begin_plain_task, Unit(), uint32_t(actions::kTakeoff)); };
            const auto TellAlertness = [&] { Call(ctx, base, actor_tell_unit_alertness, handle); };
            // It is behind cover: when the body is told how alert the character is, it comes out
            if (state == motor_states::kBunker || state == motor_states::kExternal)
            {
                TellAlertness();
                isDone = true;
            }
            // One with wings can't get to its goal on foot
            if (!isDone && !True(Call(ctx, base, target_kind_is_allowed, actor + 1724)) && Load8(actor + 825) == 0 && Can(kHasFlyingMode))
            {
                TakeOff();
                ClearBits(kGoes);
                isDone = true;
            }
            // It sits on a wall
            if (!isDone && Load16(step) == kWalkStep && state == motor_states::kPerch)
            {
                const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
                if (Can(kHasFlyingMode) || (general != 0 && (Load32(general) & kFlying) != 0))
                    TakeOff();
                else
                    TellAlertness();
            }
        }
    }

    // On the way to a place from which it wants to shoot: if the place and the enemy are far away, it runs there and doesn't look at the enemy
    const auto RunsToPlace = [&] {
        if (Load8(actor + 822) != 0 || !IsOnWay() || Load16(actor + 1724) != kFiringPosition)
            return false;
        const uint32_t bits = Load32(bitsAt);
        if ((bits & kKeepsFacing) == 0)
            return false;
        const double far = Real(kFar);
        // Once it runs, it does so until it no longer keeps facing the enemy or the enemy is near
        if ((bits & kRunsToPlace) == 0)
        {
            const uint32_t place = Call(ctx, base, firing_position_get, Load32(actor + 1728));
            Call(ctx, base, ai_point_distance_squared_to_position, place, actor + 856);
            double length = Single(std::sqrt(ctx.f1.f64));
            // Near in a straight line, but the way there may be long
            if (length < far)
            {
                Call(ctx, base, actor_path_get_length, handle, kNone);
                length = ctx.f1.f64;
            }
            if (length < far)
                return false;
        }
        if (const uint32_t enemy = Load32(actor + 1196); enemy != kNone && !(Real(TlsElement(ctx, kProps, enemy, kPropSize) + 52) > far))
            return false;
        Store8(actor + 1629, 0);  // not crouched
        Store32(bitsAt, (bits & ~kKeepsFacing) | kRunsToPlace);
        return true;
    };
    if (!RunsToPlace())
        ClearBits(kRunsToPlace);

    // With which set of movements it goes
    const uint32_t stance = Call(ctx, base, actor_get_stance, handle);
    // Somebody who wants to flee needs animations for that. If there are none with the weapon in its hand, it takes the one that its kind has
    // for this case (+84). If that isn't possible either, it goes as in a fight
    const auto CanFlee = [&] {
        const uint32_t itsUnit = Unit();
        if (!True(Call(ctx, base, object_get_attachment_pair, itsUnit, frame.Address(60), sway)) || Load32(frame.Address(60)) == names::kFlee)
            return true;
        if (True(Call(ctx, base, object_has_animation_or_for_fighting, itsUnit, names::kFlee, names::kCurrent, names::kCurrent, 0u)))
            return true;
        const uint32_t data = Data(ctx, Unit());
        const int32_t held = Byte(data + 602);
        if (held == -1)
            return false;
        const uint32_t weapon = Load32(data + uint32_t(held + 152) * 4);
        if (weapon == kNone)
            return false;
        const uint32_t retreat = Call(ctx, base, actor_get_retreat_properties, handle);
        if (retreat == 0 || Load32(retreat + 84) == kNone || Load32(Data(ctx, weapon)) == Load32(retreat + 84))
            return false;
        const uint32_t description = frame.Address(272);
        Store16(description + 340, 0);
        Store8(description + 347, 0);
        Call(ctx, base, object_description_begin, description, Load32(retreat + 84), Unit(), 0u);
        const uint32_t another = Call(ctx, base, object_new, description);
        return another != kNone && True(Call(ctx, base, unit_give_weapon, Unit(), another, 4u));
    };
    if (stance == names::kFlee && Load32(actor + 904) == kNone && !CanFlee())
        Store32(actor + 2596, Short(actor + 1150) > 0 ? kProtected : Load8(actor + 1148) != 0 ? names::kArmored : names::kCombat);
    else if (stance != kNone)
        Store32(actor + 2596, stance);

    // Only in a fight does it go sideways, and only if its kind does that at all
    const auto UpdateFacing = [&] {
        if (end == kGoing && (!IsFightingStance(Load32(actor + 2596)) || Can(kNoSideStep)))
            ClearBits(kKeepsFacing);
    };
    // Can it move at all?
    const auto Limit = [&]() -> uint32_t {
        // It is carried, or its kind never moves. Only somebody who sits in a vehicle without a gun of its own looks where it likes
        if (Load8(actor + 916) != 0)
        {
            ClearBits(kGoes);
            const bool hasGun = Load16(actor + 4) == characters::kMountedWeapon || Load32(actor + 912) != kNone;
            if (!hasGun && Load32(actor + 904) != kNone)
                ClearBits(kLooksAlongWay);
            else
                SetBits(kLooksAlongWay);
            return kCannotMove;
        }
        // Its whole body does something else at the moment. (A custom animation doesn't count: it can be left at any time)
        if (True(Call(ctx, base, actor_unit_is_busy, handle))
            && !True(Call(ctx, base, unit_does_action, Unit(), uint32_t(motor_tasks::kUnitCustomAnimationPlayAnimation))))
        {
            ClearBits(kGoes | kLooksAlongWay);
            UpdateFacing();
            return end;
        }
        if (Load8(ObjectEntry(ctx, Unit()) + 3) == 0 && Load8(Data(ctx, Unit()) + 1218) == kOnWall)
        {
            ClearBits(kGoes | kLooksAlongWay);
            return kCannotMove;
        }
        // It has no control over its body, for example because it was thrown
        if (Load8(actor + 896) != 0 && Load8(actor + 825) == 0)
            Store32(bitsAt, (Load32(bitsAt) & ~kGoes) | kLooksAlongWay);
        else if (Short(actor + 1408) > 0)
        {
            ClearBits(kGoes);
            return kCannotMove;
        }
        UpdateFacing();
        return end;
    };
    if (end != kArrived)
        end = Limit();
    // It was told to crouch: when it stands, and when it goes
    if (Load8(actor + 1404) != 0)
    {
        Store8(actor + 1628, 1);
        Store8(actor + 1629, 1);
    }
    if (Load8(actor + 1567) != 0)
        SetBits(kLooksElsewhere);

    // Flees in a zigzag, so that it is hard to hit: turns the direction to one side for half of the time, then to the other
    //   Out: for how many ticks it does that already, 0 = it goes straight on
    const auto Sway = [&]() -> uint32_t {
        const double least = Real(kLeastSway);
        if (Load8(actor + 1622) == 0 || !(distance > least))
            return 0;
        // {.., +60 how far it turns, +64 how many seconds for both sides}
        const uint32_t retreat = Call(ctx, base, actor_get_retreat_properties, handle);
        if (retreat == 0 || !(Real(retreat + 64) > zero) || !(Real(retreat + 60) > zero))
            return 0;
        Call(ctx, base, actor_update_own_location, handle);
        if (!True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
            return 0;
        const double seconds = Real(retreat + 64), widest = Real(retreat + 60), half = Real(kHalf);
        Store32(point, directionX);
        Copy(point + 4, direction + 4, 8);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(sway, uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(60), ToWhole(Single(ToReal(ticksPerSecond) * seconds + half)));
        const uint32_t swayTicks = Load32(frame.Address(60));
        // Less and less when it is nearly there
        double angle = widest;
        if (distance < Real(kFullSwayFrom))
            angle = Single(Single(Single(distance - least) * widest) * Real(kSwayGrowth));
        const int32_t whichHalf = int16_t(Divide(SignedShort(actor + 2308) << 1, Signed16(swayTicks)));
        if (whichHalf == 1)
            angle = -angle;
        else if (whichHalf > 1)
            Store16(actor + 2308, 0);  // from the beginning
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        const double cosine = ctx.f1.f64;
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        const double sine = ctx.f1.f64;
        ctx.f1.f64 = Single(sine);
        ctx.f2.f64 = Single(cosine);
        Call(ctx, base, vector3d_rotate_about_axis, point, kUpVector);
        // But not off the ground, or against a wall
        Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(actor + 932)), point, sway);
        ctx.f1.f64 = half;
        const uint32_t found = frame.Address(224);
        Call(ctx, base, ai_sector_path_test, actor + 920, Load32(actor + 936), Load32(kUsualPathSettings), sway, 0u, 0u, found);
        if (Load8(found) != 0)
            return 0;
        Copy(direction, point, 12);
        directionX = Load32(point);
        return Load16(actor + 2308) + 1;
    };
    if (end == kGoing && HasBits(kGoes))
    {
        // Full speed in this direction, or less when others are in front of it
        Store16(actor + 2308, Sway());
        const uint32_t speed = sway;  // the same place on the stack
        Store32(point, directionX);
        Copy(point + 4, direction + 4, 8);
        Copy(speed, kForwardVector, 12);
        ctx.f1.f64 = distance;
        Call(ctx, base, actor_get_speed_behind_others_on_foot, handle, hasOwnUp ? 1u : 0u, point, direction);
        const double share = ctx.f1.f64;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(speed + i, Single(Real(speed + i) * share));
        ClearBits(kBit4);
        Copy(forwardOut, point, 12);
        Copy(speedOut, speed, 12);
    }
    else
    {
        // It stands, and its body points where it looks
        ClearBits(kBit4);
        for (uint32_t i = 0; i < 3; ++i)
            Store32(forwardOut + i * 4, lookAtFirst[i]);
        Copy(speedOut, kZeroVector, 12);
    }

    // In a fight: it is nearly at a place where it will jump or climb. It already looks in the direction in which it will go then
    const auto LookBehindNextEdge = [&] {
        if (!IsFightingStance(Load32(actor + 2596)) || !IsOnWay())
            return;
        const int32_t count = Byte(actor + 1898);
        int32_t index = 0;
        while (index < count && Load16(actor + 1900 + uint32_t(index) * kStepSize) == kWalkStep)
            ++index;
        if (index >= count)
            return;
        const uint32_t edgeStep = actor + 1900 + uint32_t(index) * kStepSize, kind = Load16(edgeStep);
        if (kind != kJumpStep && kind != kWallStep && kind != kHoistStep)
            return;
        Call(ctx, base, actor_path_get_length, handle, uint32_t(index));
        if (!(ctx.f1.f64 < Real(kOne)) || Short(actor + 1512) >= 4)
            return;
        if (!True(Call(ctx, base, actor_path_step_vector_get, handle, uint32_t(index), point)))
            return;
        Call(ctx, base, vector3d_normalize, point);
        if (!(ctx.f1.f64 > zero))
            return;
        // Body and weapon in this direction, and the head to the place behind the edge
        wishes::LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, point);
        Copy(actor + 2068, point, 12);
        SetBits(kKeepsFacing);
        Call(ctx, base, ai_point_get_world_position, edgeStep + 12, point);
        Store16(actor + 1536, wishes::kAims);
        Store32(actor + 1540, wishes::kPlace);
        Copy(actor + 1544, point, 12);
    };
    LookBehindNextEdge();

    const double wayZ = Real(direction + 8), wayY = Real(direction + 4), wayX = Real(direction);
    // It stands still and turns in the direction of the way
    const auto TurnToWay = [&] {
        Store32(forwardOut, directionX);
        Copy(forwardOut + 4, direction + 4, 8);
        Copy(speedOut, kZeroVector, 12);
    };
    // A jump over an edge that somebody has marked in the level, or from a wall
    const auto DoJumpStep = [&](uint32_t edge) -> uint32_t {
        Call(ctx, base, actor_update_own_location, handle);
        const uint32_t kind = Load16(step);
        TurnToWay();
        const uint32_t bits = (Load32(bitsAt) & ~(kLooksAlongWay | kLooksElsewhere)) | kLooksElsewhere;
        Store32(bitsAt, bits);
        // It is already where the step leads to
        if (Load16(actor + 936) == Load16(step + 4) && Load16(actor + 938) == Load16(step + 6))
            return kArrived;
        const auto LooksThere = [&] {
            const double sideAndUp = Single(Real(look + 8) * wayZ + Single(Real(look + 4) * wayY));
            return Single(wayX * Real(look) + sideAndUp) > std::bit_cast<double>(Load64(kSimilar));
        };
        // It has to look there before it jumps. From a wall, those who like walls can jump in any direction
        bool begins;
        if (Can(kPrefersWalls) && kind == kWallStep)
            begins = true;
        else if ((bits & kGoes) == 0)
            begins = false;
        else
            begins = ((bits & kKeepsFacing) != 0 && kind != kWallStep) || LooksThere();
        if (kind == kJumpStep && edge != 0 && (Load32(edge + 12) & kBit0) != 0)
            begins = false;
        if (!begins)
        {
            ClearBits(kGoes);
            return end;
        }
        // The edge {.., +12 bits, +13 (byte) for which heights of a jump it is made, .., +16 and +18 (2 bytes each) its two sides}
        const uint32_t sides = edge != 0 ? Load32(edge + 16) : 0;
        const bool connects = edge != 0 && (Load32(edge + 12) & kIsTurned) == 0 && Signed16(sides) != uint32_t(int32_t(sides) >> 16);
        const uint32_t heights = edge != 0 ? uint32_t(int32_t(Load32(edge + 12) << 16) >> 24) : 0;
        if (True(Call(ctx, base, actor_jump_to_place, handle, step + 8, edge != 0 ? 1u : 0u, Signed8(heights), step + 12, Load32(step + 4),
            connects ? 0u : 1u)))
        {
            Copy(speedOut, kForwardVector, 12);
            return end;
        }
        if (connects)
        {
            Copy(speedOut, kZeroVector, 12);
            ClearBits(kGoes);
            return kCannotMove;
        }
        // No jump fits: ask for a leap in this direction, for up to 1.5 seconds. The end of this function sees to it
        Store8(actor + 1592, 1);
        Store8(actor + 1595, 1);
        Store32(actor + 1612, kNone);
        StoreFloat(actor + 1604, Real(kTurnFor));
        StoreFloat(actor + 1608, Real(kTurnFor));
        Copy(actor + 1596, direction, 8);
        return end;
    };
    // An edge that is too high for a jump: it pulls itself up with its hands
    const auto DoHoistStep = [&](uint32_t edge) -> uint32_t {
        if (!HasBits(kGoes) || edge == 0)
            return end;
        Call(ctx, base, actor_update_own_location, handle);
        TurnToWay();
        const uint32_t bits = (Load32(bitsAt) & ~(kLooksAlongWay | kLooksElsewhere)) | kLooksElsewhere;
        Store32(bitsAt, bits);
        // It must look there, and nobody else of its group may use this edge now
        const double looksThere = Single(Real(look + 4) * wayY + Single(wayX * Real(look)));
        if (!(looksThere > std::bit_cast<double>(Load64(kSimilar))) || True(Call(ctx, base, clump_uses_firing_point, handle, Load32(step + 8))))
        {
            Store32(bitsAt, bits & ~kGoes);
            return end;
        }
        // The edge {.., +8 (2 bytes) which of the directions points away from it, +10 (2 bytes) which place}
        const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(step + 8)));
        const uint32_t vectors = Load32(ground + 52), action = frame.Address(96);
        const uint32_t place = vectors + (Load32(edge + 8) & 0xFFFF) * 12, away = vectors + Load16(edge + 8) * 12u;
        SetToZero(action, 52);
        Store32(action, uint32_t(actions::kHoist));
        Copy(action + 4, place, 12);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(action + 16 + i, Single(Real(away + i) * Real(kMinusOne)));
        Store32(action + 28, Load32(step + 8));
        Store8(action + 32, 0);
        if (!True(Call(ctx, base, object_submit_action, Unit(), action)))
            return end;
        Call(ctx, base, actor_pending_pair_set, handle, Load32(step + 8), 1u);  // so that the others of the group know
        return kArrived;
    };
    // Is this step of the way more than walking?
    if (IsOnWay() && !IsReacting() && Load16(step) != kWalkStep)
    {
        const uint32_t kind = Load16(step);
        uint32_t edge = 0;
        if (True(Call(ctx, base, pathfinding_hint_reference_valid, step + 8)))
        {
            const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(step + 8)));
            edge = Load32(ground + 76) + SignedShort(step + 10) * kEdgeSize;
        }
        Store8(frame.Address(49), 1);
        if (kind == kJumpStep || kind == kWallStep)
            end = DoJumpStep(edge);
        else if (kind == kHoistStep)
            end = DoHoistStep(edge);
    }

    // Something is in its way (+1892): climb over it, leap over it, or go up on it
    const uint32_t obstacleAt = actor + 1892;
    const auto ObstacleSize = [&] { return Single(Real(movement + 4) * Real(kTwo) + Real(Data(ctx, Load32(obstacleAt)) + 44)); };
    const auto ForgetObstacle = [&] {
        Call(ctx, base, actor_remember_obstacle, handle, Load32(obstacleAt), 0u, 0u);
        Store32(obstacleAt, kNone);
        Store16(actor + 1896, 0);
    };
    //   Out: 1 when it leaps, or turns to the obstacle for that
    const auto LeapOver = [&] {
        const double ownZ = Real(actor + 864), ownY = Real(actor + 860);
        const uint32_t data = Data(ctx, Load32(obstacleAt));
        StoreFloat(point, Single(Real(data + 32) - Real(actor + 856)));
        StoreFloat(point + 4, Single(Real(data + 36) - ownY));
        StoreFloat(point + 8, Single(Real(data + 40) - ownZ));
        Call(ctx, base, vector3d_normalize, point);
        const double length = ctx.f1.f64;
        if (!(length > zero) || !(length < Single(Real(movement + 4) * Real(kTwo) + Real(data + 44))))
            return false;
        // How far away it is along the way. One that lies behind doesn't matter
        const double flat = Single(wayX * Real(point) + Single(Real(point + 4) * wayY));
        const double ahead = Single(Single(Real(point + 8) * wayZ + flat) * length);
        if (!(ahead > zero))
            return false;
        const double sideAndUp = Single(Real(look + 4) * wayY + Single(Real(look + 8) * wayZ));
        if (!(Single(wayX * Real(look) + sideAndUp) > Real(kNearlySame)))
        {
            TurnToWay();
            Store32(bitsAt, (Load32(bitsAt) & ~(kGoes | kLooksAlongWay | kLooksElsewhere)) | kLooksElsewhere);
            return true;
        }
        // How high the leap must be, as the obstacle's tag says: down, step, crouch, stand, storey or tower (1 to 6)
        const uint32_t definition = TagData(Load32(data));
        uint32_t height = 1;
        if (int32_t(Load32(definition + 160)) > 0)
            if (const int32_t leap = Short(Load32(definition + 164) + 14); leap > 2)
                height = uint32_t((leap > 6 ? 6 : leap) - 1);
        // To a place twice as far away
        const double far = Single(ahead * Real(kTwo)), x = Real(actor + 856), y = Real(actor + 860), z = Real(actor + 864);
        const uint32_t path = Load32(kUsualPathSettings), place = direction;  // {the place, +12 and +14 (2 bytes) nothing that it moves with}
        Store16(place + 12, kNone);
        Store16(place + 14, kNone);
        StoreFloat(point, Single(wayX * far + x));
        StoreFloat(point + 4, Single(wayY * far + y));
        StoreFloat(point + 8, Single(far * wayZ + z));
        Copy(place, point, 12);
        if (True(Call(ctx, base, actor_jump_to_place, handle, 0u, 1u, Signed8(ShiftBit(height)), place, path, 1u)))
            ForgetObstacle();
        return true;
    };
    const auto GoUpOnIt = [&] {
        ctx.f1.f64 = Real(movement + 4);
        const uint32_t marker = frame.Address(672);
        if (!True(Call(ctx, base, actor_find_mount_marker, handle, Load32(obstacleAt), 0u, marker, point)))
            return;
        const double x = Single(Real(point) - Real(actor + 856)), z = Single(Real(point + 8) - Real(actor + 864));
        const double y = Single(Real(point + 4) - Real(actor + 860));
        const double length = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
        if (length > zero && length < ObstacleSize() && True(Call(ctx, base, actor_jump_to_point, handle, point, 1u)))
            ForgetObstacle();
    };
    if (movement != 0 && Load32(obstacleAt) != kNone)
    {
        // (A step of the way that is more than walking comes first)
        bool isDone = Load8(frame.Address(49)) != 0;
        if (!IsReacting() && HasBits(kGoes))
            isDone = True(Call(ctx, base, actor_climb_on_way, handle, Load32(obstacleAt), actor + 1896, forwardOut, speedOut));
        if (!isDone && (Load16(actor + 1896) & kCanLeapOver) != 0 && !IsReacting() && HasBits(kGoes))
            isDone = LeapOver();
        if (!isDone && (Load32(movement + 28) & kMountHints) != 0 && (Load16(actor + 1896) & kCanMount) != 0 && !IsReacting() && HasBits(kGoes))
            GoUpOnIt();
    }

    // Some kinds hop now and then when they go, not more often than every three seconds
    const auto Now = [&] { return Load32(TlsSlot(ctx, kGameTime) + 12); };
    if (movement != 0 && Load8(actor + 1592) == 0 && HasBits(kGoes) && Load32(obstacleAt) == kNone && Short(actor + 770) >= 3
        && int32_t(Now() - Load32(actor + 2560)) > int32_t(SignedShort(TlsSlot(ctx, kGameTime) + 4) * 3))
    {
        // To the end of the way, if that is more than 4 away
        if (Can(kHopsToEnd) && Load8(actor + 1627) != 0)
        {
            Call(ctx, base, ai_point_get_world_position, actor + 1856, direction);
            const double x = Single(Real(actor + 856) - Real(direction)), z = Single(Real(actor + 864) - Real(direction + 8));
            const double y = Single(Real(actor + 860) - Real(direction + 4));
            if (Single(x * x + Single(z * z + Single(y * y))) > Real(kFarSquared))
                if (True(Call(ctx, base, actor_jump_to_point, handle, direction, 0u)))
                    Store32(actor + 2560, Now());
        }
        // To the end of the last step
        if (Can(kHopsToCover) && Load8(actor + 1592) == 0 && Load8(frame.Address(48)) != 0 && distance > Real(kTwo))
        {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(direction + i, Single(Real(actor + 856 + i) + Real(wayAhead + i)));
            Call(ctx, base, actor_jump_to_point, handle, direction, 0u);
            Store32(actor + 2560, Now());
        }
    }

    // Does it still have to leap somewhere (+1592)? Not in a vehicle, and not without control over its body
    if (Load8(actor + 896) != 0 || Load32(actor + 904) != kNone)
        ClearBits(kHasLeapDirection);
    else if (Load8(actor + 1592) != 0 && !True(Call(ctx, base, actor_unit_is_busy, handle)))
    {
        uint32_t leaps = 0;
        if (Load8(actor + 1593) != 0 || Load8(actor + 1594) != 0)
        {
            const uint32_t action = frame.Address(160), actionDirection = action + 8;
            SetToZero(action, 52);
            Store32(action, uint32_t(actions::kJump));
            Store8(action + 4, 1);
            Store8(action + 16, Load8(actor + 1594));
            // In the wanted direction, or where it looks (or, if that is straight up, along the x axis)
            if (Load8(actor + 1595) != 0)
                Store64(actionDirection, Load64(actor + 1596));
            else
            {
                Store64(actionDirection, Load64(look));
                Call(ctx, base, vector2d_normalize, actionDirection);
                if (ctx.f1.f64 == zero)
                    Store64(actionDirection, Load64(kForwardVector));
            }
            leaps = Call(ctx, base, object_submit_action, Unit(), action);
        }
        // It says something when it leaps. If its body doesn't do it, it presses the button for a usual jump
        if (True(leaps))
            Call(ctx, base, actor_say, handle, 49u, kNone);
        else
            Store32(actor + 2616, Load32(actor + 2616) | 2);
        // For its movement in the air: the direction, two times and +1612
        if (Load8(actor + 1595) != 0)
        {
            SetBits(kHasLeapDirection);
            Copy(actor + 2108, actor + 1596, 20);
        }
    }
    return end;
})

// Lets a unit's animations follow where it aims and looks: arms and head turn with it, the legs keep their direction. While the body does something
// with its arms, such as a blow or changing the magazine, they don't aim, and go back to aiming softly afterwards. Also goes on with the short
// animation of a hit, and lets the body lean when it gets faster or slower. unit_update_late calls it in every tick.
//   In:  r3 unit {.., +336 (2 bytes) where its animations are, .., +424 where it aims, .., +460 where it looks, .., +704 how much it leans, three
//        numbers, .., +1018 (2 bytes) where the angles are for its arms and head}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820DA688, unit_update_aim_animations, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum UnitBits : uint32_t { kHasNoAiming = 1 << 10, kIsSimpleCreature = 1 << 11, kAimsWhileOpening = 1 << 29 };  // of the unit's tag
    enum AimBits : uint32_t { kLeans = 1 << 1, kAims = 1 << 5, kLooks = 1 << 7 };                                   // of the angles at +1018
    constexpr uint32_t kIsNotAiming = 4, kIsNotLooking = 5;  // flags of an animation: while it plays, arms or head don't follow
    constexpr uint32_t kTenth = 0x82022DBC, kPerFrame = 0x8202AED4, kUnitsPerSecond = 0x820332B0;  // 0.1, 1/30 and 256
    constexpr uint32_t kLongChange = 0x8202AEE0, kShortChange = 0x82058684, kNeckMore = 0x82029244;  // 0.27 and 0.13 seconds, 45 degrees
    constexpr uint32_t kReload1 = 2, kFirstHit = 119, kSecondHit = 121, kThirdHit = 123;  // "reload_1", "melee_1sthit" ..
    constexpr uint32_t kMagazines = 1092, kMagazineSize = 24;
    const uint32_t unit = ctx.r3.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 416);
    Store32(home + 20, unit);
    Store32(frame.Address(36), 0);
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data));
    const auto UnitIs = [&](uint32_t bit) { return (Load32(definition + 248) & bit) != 0; };
    // Its animations {.., +116 which mixing board, .., +124 the tag with the animations, .., +136 to +144 the names of how it stands, with which
    // weapon, and what it does, .., +176 the entries of the board}
    const uint32_t animations = data + SignedShort(data + 336);
    // The angles {bits, .., +8 how far the arms can turn: to the right, to the left, down, up, .., +24 the same for the head}
    const uint32_t angles = data + SignedShort(data + 1018);
    const uint32_t matrix = frame.Address(96), aimedAt = frame.Address(16), lookedAt = frame.Address(24), local = frame.Address(40);
    const uint32_t number = frame.Address(0);  // a short number for the called functions
    Store32(frame.Address(8), angles);
    Call(ctx, base, animation_state_record_initialize, matrix);
    Store32(frame.Address(4), kMixingBoards);
    Store32(lookedAt, mixing_boards::kEntrySizes);
    Store32(frame.Address(32), kNeckMore);
    Store32(frame.Address(36), kBoardGoals);

    // An animation on top of the others, such as flinching after a hit: let it fade out in its last tenth of a second
    const uint32_t overlay = Overlay(animations, mixing_boards::kOverlay), overlayOn = Weight(animations, mixing_boards::kOverlayOn);
    if (IsPlaying(overlay))
    {
        Call(ctx, base, animation_channel_get_frames_remaining, overlay);
        const double tenth = Real(kTenth), secondsLeft = Single(ctx.f1.f64 * Real(kPerFrame));
        StoreFloat(aimedAt, tenth);
        StoreFloat(number, secondsLeft);
        const double seconds = secondsLeft < tenth ? Real(number) : Real(aimedAt);
        // The times of a weight are counted in 256 parts of a second. (The game makes this number when it is needed for the first time)
        if ((Load32(kTimeScaleGuard) & 1) == 0)
        {
            StoreFloat(kTimeScale, Real(kUnitsPerSecond));
            Store32(kTimeScaleGuard, Load32(kTimeScaleGuard) | 1);
        }
        const uint32_t time = ToWhole(Single(Real(kTimeScale) * seconds));
        Store64(aimedAt, uint64_t(int64_t(int32_t(time))));
        // It should be there fully in this time, unless it is already on its way to that and quicker
        if (Load8(overlayOn + 9) != kAll || Short(overlayOn + 6) > int16_t(time))
        {
            Store16(number, time);
            Call(ctx, base, animation_channel_record_update, overlayOn, uint32_t(kAll), 0u, number);
            Call(ctx, base, smooth_number_update, overlayOn);
        }
        // After a flinch, the animation that plays there always goes on; how strongly is a number of the seat
        const uint32_t seat = Call(ctx, base, unit_get_parent_seat_definition, unit);
        if (True(Call(ctx, base, biped_flinch_overlay_is_over, unit)) && seat != 0)
        {
            ctx.f1.f64 = Real(seat + 32);
            Call(ctx, base, animation_cursor_set_fraction, overlayOn);
        }
    }
    else
        SetWeightNow(overlayOn, kNothing, Load16(kBoardGoals + kNothing * 2));

    // What follows is worked out again in every tick. Simple creatures don't have it, and an animation from a script moves the whole body
    const uint32_t bitsBefore = Load16(angles);
    Store16(angles, bitsBefore & 0xFFFF & ~(kAims | kLooks));
    const auto End = [&] {
        Call(ctx, base, animation_state_record_clear, matrix);
        return matrix;
    };
    if (UnitIs(kIsSimpleCreature) || Load32(animations + 124) == kNone || Load32(animations + 144) == names::kUserAnimation)
        return End();
    const double zero = Real(kZero), one = Real(kOne);

    // It leans because it gets faster or slower, along each of the three directions: -1 is the first picture of a pose, 1 the last one
    if ((bitsBefore & kLeans) != 0)
        for (uint32_t axis = mixing_boards::kAccelX; axis <= mixing_boards::kAccelZ; ++axis)
        {
            const uint32_t pose = ValuePose(animations, axis);
            if (!IsPlaying(pose))
                continue;
            const double half = Real(kHalf), part = Single(Real(data + 704 + axis * 4) * half + half);
            const uint32_t animation = Load16(pose + 10) < 0x8000
                ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(pose)), Load32(pose + 8)) : 0;
            ctx.f1.f64 = part > zero ? (part < one ? part : one) : zero;
            Call(ctx, base, animation_part_frame, animation);
            Call(ctx, base, animation_state_set_frame, pose);
        }
    if (UnitIs(kHasNoAiming))
        return End();

    // How the body stands: a matrix {size, +4 forward, +16 left, +28 up, +40 place}
    const uint32_t aimOn = Weight(animations, mixing_boards::kAimOn), lookOn = Weight(animations, mixing_boards::kLookOn);
    const uint32_t useLookDown = Weight(animations, mixing_boards::kUseLookDown);
    Store64(aimedAt, Load64(kZeroVector));
    Call(ctx, base, object_get_world_matrix, unit, matrix);
    Call(ctx, base, matrix4x3_to_orientation, matrix, frame.Address(64));
    Call(ctx, base, object_parts_call_148, unit, 0u, 1u, frame.Address(64));
    Call(ctx, base, matrix4x3_from_orientation, matrix, frame.Address(64));
    const uint32_t weaponUp = AimPose(animations, mixing_boards::kAimWeaponUp), weaponDown = AimPose(animations, mixing_boards::kAimWeaponDown);
    double axes[3][3];
    for (uint32_t axis = 0; axis < 3; ++axis)
        for (uint32_t i = 0; i < 3; ++i)
            axes[axis][i] = Real(matrix + 4 + axis * 12 + i * 4);
    const auto& forward = axes[0]; const auto& left = axes[1]; const auto& up = axes[2];

    // A pose for all directions: its angles
    const auto SetPose = [&](uint32_t pose, double yaw, double pitch) {
        ctx.f1.f64 = yaw;
        Call(ctx, base, aim_yaw_set, pose);
        ctx.f1.f64 = pitch;
        Call(ctx, base, aim_pitch_set, pose);
    };
    // Does the body do something with its arms at the moment, for which they can't aim? Not in the last quarter of a second of that
    const double longChange = Real(kLongChange);
    const auto ArmsAreBusy = [&] {
        const uint32_t action = Overlay(animations, mixing_boards::kPrimary);
        if (!IsPlaying(action))
            return false;
        const auto GoesOn = [&] {
            Call(ctx, base, animation_channel_get_seconds_remaining, action);
            return ctx.f1.f64 > longChange;
        };
        // With one weapon: is a magazine being changed? {(2 bytes) state: 0 no, 1 to 3 it is}
        const bool isDual = Load32(animations + 136) == names::kDual;
        const auto Reloads = [&] {
            const uint32_t now = Data(ctx, unit);
            const int32_t held = Byte(now + 602);
            const uint32_t weapon = held != -1 ? Load32(now + uint32_t(held + 152) * 4) : kNone;
            if (weapon == kNone)
                return false;
            const uint32_t weaponData = Data(ctx, weapon);
            const int32_t count = int32_t(Load32(TagData(Load32(weaponData)) + kMagazines));
            for (int32_t i = 0; i < count; ++i)
                if (const int32_t state = Short(weaponData + 564 + Signed16(uint32_t(i)) * kMagazineSize); state != 0)
                    return state == 1 ? GoesOn() : state == 2 || state == 3;
            return false;
        };
        bool isBusy = !isDual && Reloads();
        // The names of what it does: a blow, a lunge, or another way to put a round in
        const uint32_t name = Load32(action + 4);
        const bool isBlow = name == names::kMelee || name == kFirstHit || name == kSecondHit || name == kThirdHit
            || name == names::kMeleeLunge || name == names::kMeleeLungeAirborne || (name >= names::kMeleeStrike1 && name <= names::kMeleeStrike4);
        if ((isBlow || (name == kReload1 && !isDual)) && GoesOn())
            isBusy = true;
        return isBusy;
    };

    // The arms: two poses, with the weapon up and down. Both get the angles between forward and where the unit aims (+424)
    double yaw = 0, pitch = 0;
    bool isBusy = false, isFree = false;
    if (IsPlaying(weaponUp) || IsPlaying(weaponDown))
    {
        Copy(local, data + 424, 12);
        const double x = Real(local), y = Real(local + 4), z = Real(local + 8);
        StoreFloat(local + 4, Single(left[2] * z + Single(left[0] * x + Single(left[1] * y))));
        StoreFloat(local, Single(forward[1] * y + Single(forward[0] * x + Single(forward[2] * z))));
        StoreFloat(local + 8, Single(up[2] * z + Single(up[0] * x + Single(up[1] * y))));
        Call(ctx, base, vector3d_to_angles, aimedAt, local);
        Store16(angles, Load16(angles) | kAims);
        yaw = Real(aimedAt);
        pitch = Real(aimedAt + 4);
        for (const uint32_t pose : { weaponDown, weaponUp })
            if (IsPlaying(pose))
            {
                for (uint32_t i = 0; i < 16; i += 4)
                    StoreFloat(angles + 8 + i, Real(pose + 36 + i));  // how far this pose can turn
                SetPose(pose, yaw, pitch);
            }
        isFree = !True(Call(ctx, base, object_animation_has_playback_flag, unit, kIsNotAiming));
        // Somebody who gets in or out, or a vehicle that opens or closes
        const uint32_t does = Load32(animations + 144);
        if (!UnitIs(kAimsWhileOpening) && (does == names::kOpening || does == names::kClosing)
            && !True(Call(ctx, base, animation_layers_move_on, animations)))
            isFree = false;
        isBusy = ArmsAreBusy();
        if (isBusy)
            isFree = false;
    }
    // If not, the arms go back quickly to what the other animation does; half of the way while they are busy
    const double shortChange = Real(kShortChange);
    ctx.f1.f64 = isFree ? longChange : shortChange;
    Call(ctx, base, smooth_number_set_goal, aimOn,
        uint32_t(isFree ? kAll : isBusy && Load8(aimOn + 9) != kNothing ? kHalfOfIt : kNothing), 6u);

    // The head: turns to where the unit looks (+460), but only as far as the arms can turn, and 45 degrees more
    const uint32_t look = AimPose(animations, mixing_boards::kLook), lookDown = AimPose(animations, mixing_boards::kLookWeaponDown);
    bool isLookFree = false;
    if (IsPlaying(look))
    {
        const double x = Real(data + 460), y = Real(data + 464), z = Real(data + 468);
        StoreFloat(local, Single(forward[2] * z + Single(forward[1] * y + Single(forward[0] * x))));
        StoreFloat(local + 4, Single(left[2] * z + Single(left[1] * y + Single(left[0] * x))));
        StoreFloat(local + 8, Single(up[2] * z + Single(up[1] * y + Single(up[0] * x))));
        Call(ctx, base, vector3d_to_angles, lookedAt, local);
        double lookYaw = Real(lookedAt), lookPitch = Real(lookedAt + 4);
        if (IsPlaying(weaponDown) || (Load8(data + 154) == 0 && IsPlaying(weaponUp)))
        {
            const double more = Real(kNeckMore);
            const auto Limit = [&](double angle, uint32_t limits) {
                const double least = Single(Real(limits) - more), most = Single(Real(limits + 4) + more);
                const double raised = angle > least ? angle : least;
                return raised < most ? raised : most;
            };
            lookYaw = Limit(lookYaw, angles + 8);
            lookPitch = Limit(lookPitch, angles + 16);
        }
        // The arms already turn the head a little; it only has to turn by the rest. How much do the arms count, from 0 to 1? (The original works
        // that out again for each comparison)
        const auto Share = [&](uint32_t weight) {
            Store16(number, weight);
            Call(ctx, base, short_to_real_scaled, number);
            return ctx.f1.f64;
        };
        const auto ArmsShare = [&] { return Share(Load16(aimOn)) > zero ? Share(Load16(aimOn)) : zero; };
        const double aimShare = ArmsShare() < one ? ArmsShare() : one;
        const auto TurnHead = [&](uint32_t pose) {
            if (IsPlaying(pose))
                SetPose(pose, -Single(yaw * aimShare - lookYaw), -Single(pitch * aimShare - lookPitch));
        };
        TurnHead(look);
        TurnHead(lookDown);
        Store16(angles, Load16(angles) | kLooks);
        // How far the head can turn: from the pose with the weapon up, or something between both, as far as the weapon is lowered
        if (!IsPlaying(lookDown))
        {
            SetWeightNow(useLookDown, kNothing, Load16(kBoardGoals + kNothing * 2));
            for (uint32_t i = 0; i < 16; i += 4)
                StoreFloat(angles + 24 + i, Real(look + 36 + i));
        }
        else
        {
            const uint32_t lowered = Load16(Weight(animations, mixing_boards::kWeaponDown));
            const double downShare = Share(lowered), upShare = Single(one - downShare);
            double limits[4];
            for (uint32_t i = 0; i < 4; ++i)
                limits[i] = Single(Real(look + 36 + i * 4) * upShare + Single(Real(lookDown + 36 + i * 4) * downShare));
            for (uint32_t i = 0; i < 4; ++i)
                StoreFloat(angles + 24 + i * 4, limits[i]);
            SetWeightNow(useLookDown, 0, lowered);
        }
        isLookFree = !True(Call(ctx, base, object_animation_has_playback_flag, unit, kIsNotLooking));
    }
    ctx.f1.f64 = isLookFree ? longChange : shortChange;
    Call(ctx, base, smooth_number_set_goal, lookOn, uint32_t(isLookFree ? kAll : kNothing), 5u);
    return End();
})

// The step of a weapon in each tick: its animation, how hot it is, the magazines, the triggers (what the holder's fingers do), and the barrels,
// which fire. A trigger doesn't fire by itself: it asks a barrel for a shot, and the barrel fires when it can.
//   In:  r3 the weapon (its data is described at WeaponStep above)
//   Out: r3 = 1 if it has something to do in the next tick, too. If not, the game can let it sleep
// (name unconfirmed)
H3_REPLACE_INT(820FE428, weapon_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weapon = ctx.r3.u32;
    GuestFrame frame(ctx, base, 320);
    WeaponStep step{ ctx, base, frame, weapon };
    // First the weapon as a whole
    step.Begin();
    step.Animate();
    step.SwitchOn();
    step.CoolDown();
    step.TakeHostNumbers();
    step.ReadTriggers();
    // Then its parts, one after the other. The weapon's file says how many it has of each
    const auto HowMany = [&](uint32_t where) { return int32_t(Load32(step.definition + where)); };
    for (int32_t i = 0; i < HowMany(1092); ++i)
        step.isActive |= uint8_t(Call(ctx, base, weapon_magazine_update, weapon, uint32_t(i)));
    for (int32_t i = 0; i < HowMany(1104); ++i)
        step.UpdateTrigger(uint32_t(i));
    for (int32_t i = 0; i < HowMany(1116); ++i)
        step.UpdateBarrel(uint32_t(i));
    return step.isActive;
})

// Prepares the loader for the data of a new level: takes all free memory, opens the level's files, and works out where everything goes that has to
// stay in memory. The rest of the memory is for pages, blocks of the files that are read when they are needed. Then the loader gets to know all
// pages and all resources (pictures, models, sounds ..), and takes over blocks of the level before that can stay.
//   In:  r3 the loader {.., +36 the level's table of tags, +40 which of them is the zone tag, .., +84 the map that is opened in the background,
//        .., +175256 how many resources, +175260 what is noted about each one, +175264 memory for the graphics chip's part of them, .., +175308
//        the memory for pages, .., +175360 the part that reads pages, .., +176288 a store that gives memory, with its areas, .., +176340 the
//        tables of pages, .., +176384 the kind of level before, .., +176908 the kept blocks, .., +570904 the kind of level, ..}; r4 the level's
//        table of tags {.., +12 the tags, 8 bytes each {.., +4 address}, +16 how many tags have a role of their own, +20 {kind, which tag}}; r5
//        which kind of level, 3 the main menu; r6 which tag is the zone tag; r7 the kinds of resources that the game knows {how many, a list of
//        them}, 64 bits; r8 a store for reading pages
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B05D8, level_data_loader_prepare_pieces, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPhysical = 0xA0000000;  // the same memory, seen with large pages
    constexpr uint32_t kStageSize = 20, kKindSize = 28, kKindNameSize = 16;
    constexpr uint32_t kResourceSize = 64, kPlaceSize = 24;                 // a resource in the level's file, and what is noted about it here
    constexpr uint32_t kLocations = 320, kLocationSize = 88;                // pages from other files, for as many as this
    constexpr uint32_t kPlay = 0x706C6179;                                  // "play", the kind of a tag
    constexpr uint32_t kMainMenu = 3;
    constexpr uint32_t kHasOptional = 1 << 1;                               // of a resource's bits (+32)
    using h3::native::Whole;
    const uint32_t loader = ctx.r3.u32, tagTable = ctx.r4.u32, fileKind = ctx.r5.u32, zoneTag = ctx.r6.u32, pieceStore = ctx.r8.u32;
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    const uint64_t knownKinds = ctx.r7.u64;
    GuestFrame frame(ctx, base, 368);
    Store64(home + 48, knownKinds);
    // Copies two numbers of 4 bytes to the frame, and gives them as one of 8 for a register
    const auto Pair = [&](uint32_t at, uint32_t from) {
        Store32(frame.Address(at + 4), Load32(from + 4));
        Store32(frame.Address(at), Load32(from));
        return Load64(frame.Address(at));
    };

    // The memory is given out in stages, one on top of the other. The level's data gets a new stage, with everything that is still free
    const uint32_t kindBeforeLast = Load32(loader + 176384), stage = Load32(kMemoryLevel) + 1, stageOffset = stage * kStageSize;
    Store32(frame.Address(96), kindBeforeLast);
    Copy(kMemoryBegins + stageOffset, kMemoryBegins + stageOffset - kStageSize, kStageSize);
    Store32(kMemoryLevel, stage);
    const uint32_t memoryBegin = Load32(kMemoryBegins + stageOffset) | kPhysical, memoryEnd = Load32(kMemoryEnds + stageOffset) | kPhysical;
    const uint32_t memorySize = memoryEnd - memoryBegin;
    Store32(frame.Address(32), memoryBegin);
    Store32(frame.Address(36), memorySize);
    Call(ctx, base, physical_memory_take_piece, 6u, 0u, memorySize, 10u);
    // Three areas {address, size}: +176308 the whole memory, +176300 the part that is still free, and +176292 the part that is taken by this
    // function. The free one is empty at first: the store below gets its memory from it
    const uint64_t memory = Load64(frame.Address(32));
    Store64(loader + 176308, memory);
    Store64(loader + 176292, memory);
    Store64(loader + 176300, memory);
    Store32(loader + 176300, Load32(loader + 176300) + memorySize);
    Store32(loader + 176304, Load32(loader + 176304) - memorySize);

    // Which level, and its files. The level's tag of the kind "zone" lists its resources: pictures, models, sounds and so on, which are only in
    // memory when they are needed
    const uint32_t kindBefore = Load32(loader + 570904);
    Store32(loader + 36, tagTable);
    Store32(loader + 570904, fileKind);
    Store32(loader + 40, zoneTag);
    Store32(loader + 176384, kindBefore);
    Call(ctx, base, loader_open_level_files, loader);
    const auto TagOf = [&](uint32_t table, uint32_t tag) { return Load32(Load32(table + 12) + Signed16(tag) * 8 + 4); };
    const uint32_t zone = TagOf(Load32(loader + 36), Load32(loader + 40));
    // No other map is being opened or open
    SetToZero(loader + 44, 32);
    for (const uint32_t at : { 76, 80, 84 })
        Store32(loader + at, kNone);
    Store8(loader + 88, 0);
    Store32(loader + 344, kNone);
    Store8(loader + 348, 0);
    Store8(loader + 607, 0);
    Store8(loader + 605, 1);
    Store8(loader + 604, 0);

    // The kinds of resources in this file: each has a long number as its name (16 bytes). The game knows some kinds and has a list of functions for
    // each one. Finds these lists
    const int32_t kinds = int32_t(Load32(zone + 4));
    const uint32_t knownCount = Load32(home + 48), known = Load32(home + 52);
    if (kinds > 0)
        Store32(frame.Address(176), 0);
    for (int32_t i = 0; i < kinds; ++i)
    {
        const uint32_t kind = Load32(zone + 8) + uint32_t(i) * kKindSize, name = frame.Address(192);
        Copy(frame.Address(160), kind, kKindNameSize);
        Copy(name, frame.Address(160), 20);
        uint32_t functions = 0;
        for (uint32_t k = 0; k < knownCount && functions == 0; ++k)
            if (const uint32_t one = Load32(known + k * 4); CompareBytes(name, one, kKindNameSize) == 0)
                functions = one;
        Store32(loader + 175192 + uint32_t(i) * 4, functions);
    }

    // How the resources lie in the files is told by the tag "play" if there is one, or else by the same block within the zone tag {codecs, ..,
    // +24 the pages in the files, +36 tables for pages that are read in parts, +48 which pages each resource has}. Each entry of the
    // block is {how many, address}
    uint32_t playTag = kNone;
    for (int32_t i = 0; i < int32_t(Load32(tagTable + 16)); ++i)
        if (const uint32_t entry = Load32(tagTable + 20) + uint32_t(i) * 8; Load32(entry) == kPlay)
            playTag = Load32(entry + 4);
    const uint32_t play = playTag != kNone ? TagOf(tagTable, playTag) : 0;
    const uint32_t layout = play != 0 ? play : zone + 28;
    const uint32_t store = loader + 176288;  // gives memory out of the free area
    const uint64_t codecs = Pair(32, layout), partTables = Pair(32, layout + 36);
    Call(ctx, base, pieces_reader_begin, loader + 570140, store, Whole{ codecs }, pieceStore, Whole{ partTables });
    const uint64_t pagesOfResources = Pair(32, layout + 48), pages = Pair(40, layout + 24), partTablesAgain = Pair(32, layout + 36);
    Store64(loader + 176356, pagesOfResources);
    Store64(loader + 176348, pages);
    Store64(loader + 176340, partTablesAgain);

    // Two more tables of pages, which are filled while the game runs: for those in files that several levels share, and for a map that the player
    // has downloaded
    const auto NewPageTable = [&](uint32_t most) {
        const uint32_t words = (most + 31) >> 5;  // one bit for each entry says whether it is in use
        const uint32_t table = CallMethod(ctx, base, store, 0, (most * (kLocationSize / 4) + words + 21) << 2, kNamePlaces);
        if (table == 0)
            return table;
        const uint32_t entries = table + 84;
        Call(ctx, base, data_fill_header, table, kNamePlaces, most, kLocationSize, 0u, store, entries + most * kLocationSize);
        const uint32_t bits = Load32(table + 72);
        Store32(table + 68, entries);
        Store32(table + 76, entries - table);
        Store16(table + 42, Load16(table + 42) & ~3u);
        Call(ctx, base, memory_fill, bits, 0u, words * 4);
        Store16(table + 42, Load16(table + 42) | 4u);  // it can be used
        return table;
    };
    const bool hasSharedFiles = Call(ctx, base, loader_get_last_shared_file, loader) != kNone;
    Store32(loader + 176364, NewPageTable(hasSharedFiles ? kLocations : 0));
    Store32(loader + 176368, NewPageTable(kLocations));
    // All pages: the ones of the level, and these two tables
    const uint32_t allPages = loader + 176372;
    Store32(allPages, loader + 176340);
    Store32(allPages + 4, loader + 176364);
    Store32(allPages + 8, loader + 176368);
    Call(ctx, base, main_idle);

    // What the game knows about each resource while it runs, three areas {address, size}: what the graphics chip uses of it, the block of numbers
    // that describes it, and a second one for the graphics chip
    const uint32_t placeBytes = Load32(zone + 88) * kPlaceSize;
    const uint32_t places = CallMethod(ctx, base, store, 0, placeBytes, kNameRuntimeData);
    Call(ctx, base, memory_fill, places, 0u, placeBytes);
    const uint32_t resources = Load32(zone + 88);
    Store32(loader + 175260, places);
    Store32(loader + 175256, resources);
    // The same for those who ask the loader. +570908 (byte): the game runs from the disc and has no hard disk to copy files to
    const uint32_t isDiscOnly = Load8(loader + 570908);
    Store32(loader + 175296, allPages);
    Store8(loader + 175292, isDiscOnly);
    Store32(loader + 175280, Load32(loader + 40));
    Store64(loader + 175284, Load64(loader + 175256));
    Store32(loader + 175276, Load32(loader + 36));
    Store32(loader + 175304, allPages);
    Call(ctx, base, main_idle);

    // How much memory do the first and the third area of all resources need? Each begins at a multiple of a power of two, and the block of
    // numbers lies there too if the graphics chip needs a copy of it (kHasOptional)
    const auto RoundUp = [](uint32_t used, uint32_t power) { return (ShiftBit(power) + used - 1) & ShiftLeft(kNone, power); };
    const auto Resource = [&](int32_t i) { return Load32(zone + 92) + uint32_t(i) * kResourceSize; };
    const auto IsOptional = [&](uint32_t resource) { return (Load16(resource + 32) & kHasOptional) != 0; };
    const uint32_t need = frame.Address(40);  // {the largest power of two, how many bytes}
    const int32_t count = int32_t(Load32(zone + 88));
    Store32(need, 0);
    Store32(need + 4, 0);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t resource = Resource(i);
        Call(ctx, base, resource_kinds_get_space, resource, need, 0u, 0u);
        if (!IsOptional(resource))
            continue;
        Call(ctx, base, resource_kinds_get_space, resource, need, 0u, 0u);
        const uint32_t power = Signed8(Load8(resource + 19)), size = Load32(resource + 24);
        if (Load32(need) <= power)
            Store32(need, power);
        Store32(need + 4, RoundUp(Load32(need + 4), Load32(need)) + size);
    }
    const uint32_t needed = Load32(need + 4), interopSize = count > 0 && needed != 0 ? ShiftBit(Load32(need)) + needed - 1 : 0;
    const uint32_t used = frame.Address(32);  // {address, size}, and then the same as `need`
    Store32(used, CallMethod(ctx, base, store, 0, interopSize, kNameInteropData));
    Store32(used + 4, interopSize);
    const uint64_t interopMemory = Load64(used);
    Store32(used, 0);
    Store32(used + 4, 0);
    Store64(loader + 175264, interopMemory);

    // The same again: now each resource gets its places in this memory
    const int32_t countNow = int32_t(Load32(zone + 88));
    for (int32_t i = 0; i < countNow; ++i)
    {
        const uint32_t resource = Resource(i), placeOffset = uint32_t(i) * kPlaceSize, area = frame.Address(72);
        const auto TakePlace = [&](uint32_t beginAt, uint32_t sizeAt, uint32_t pairAt, uint32_t which) {
            if (!True(Call(ctx, base, resource_kinds_get_space, resource, used, frame.Address(beginAt), frame.Address(sizeAt))))
                return;
            Store64(area, Load64(loader + 175264));
            Store32(frame.Address(pairAt + 4), Load32(frame.Address(sizeAt)));
            Store32(frame.Address(pairAt), Load32(area) + Load32(frame.Address(beginAt)));
            Store64(Load32(loader + 175260) + placeOffset + which, Load64(frame.Address(pairAt)));
        };
        TakePlace(64, 48, 88, 0);
        if (!IsOptional(resource))
            continue;
        TakePlace(40, 100, 80, 16);
        // And the copy of its block of numbers. All these blocks lie one after the other in the zone tag
        const uint32_t power = Signed8(Load8(resource + 19)), usedBefore = Load32(used + 4), size = Load32(resource + 24);
        if (Load32(used) <= power)
            Store32(used, power);
        Store64(area, Load64(loader + 175264));
        const uint32_t begin = RoundUp(usedBefore, power), end = RoundUp(usedBefore, Load32(used)) + size;
        Store32(frame.Address(56), Load32(area) + begin);
        Store32(used + 4, end);
        Store32(frame.Address(60), end - begin);
        Store64(Load32(loader + 175260) + placeOffset + 8, Load64(frame.Address(56)));
        const uint32_t copy = Load32(Load32(loader + 175260) + placeOffset + 8);
        Call(ctx, base, memory_copy, copy, Load32(resource + 20) + Load32(zone + 328), Load32(resource + 24));
    }

    // The part of the loader that brings pages into memory. It has to know all pages and all resources
    const uint32_t pageLoader = loader + 175360;
    const uint32_t tablesNow = loader + 176372;
    const uint32_t pageCount = Load32(Load32(Load32(tablesNow + 8)) + 32) + Load32(Load32(Load32(tablesNow + 4)) + 32)
        + Load32(Load32(tablesNow) + 8);
    Store32(frame.Address(20), store);  // the arguments that have no register any more
    Store32(frame.Address(28), loader + 12);
    Store32(frame.Address(4), loader + 4);
    Store32(frame.Address(12), loader + 8);
    Call(ctx, base, resource_loader_initialize, pageLoader, Load32(zone + 88), pageCount, 0u, loader, loader + 16, loader + 175272, loader + 175300);
    const uint32_t signal = loader + 176248;
    Call(ctx, base, signal_take_all_places, signal);
    Store32(signal + 12, loader + 175680);
    Call(ctx, base, signal_release_as_often_as_needed, signal);
    // Walks through all pages {functions, the tables, (byte), where it is}
    const uint32_t first = frame.Address(48), second = frame.Address(64), pageWalk = frame.Address(112), resourceWalk = frame.Address(128);
    const uint32_t isDiscOnlyNow = Load8(loader + 570908);
    Store32(pageWalk + 4, allPages);
    Store32(pageWalk + 12, 0);
    Store8(pageWalk + 8, isDiscOnlyNow);
    Store32(pageWalk, kPagesOfLevel);
    while (True(CallMethod(ctx, base, pageWalk, 0, first, second)))
        Call(ctx, base, resource_cache_add_entry, pageLoader, Load32(first), Load32(second));
    // And through all resources {functions, the zone tag, where it is, (byte)}
    const uint32_t isDiscOnlyStill = Load8(loader + 570908);
    Store32(resourceWalk + 4, zone);
    Store32(resourceWalk + 8, 0);
    Store8(resourceWalk + 12, isDiscOnlyStill);
    Store32(resourceWalk, kPiecesOfLevel);
    while (True(CallMethod(ctx, base, resourceWalk, 0, first)))
        Call(ctx, base, resource_cache_add_both_parts, pageLoader, Load32(first));

    // What will be needed soon: lists in the zone tag that say which resources a thing needs when it comes near. Five tables {how many, address}
    const uint32_t zoneNow = TagOf(Load32(loader + 36), Load32(loader + 40));
    const uint64_t groups = Pair(56, zoneNow + 500), atomsOfGroups = Pair(80, zoneNow + 488), atoms = Pair(88, zoneNow + 476);
    const uint64_t quanta = Pair(32, zoneNow + 464), keys = Pair(40, zoneNow + 512);
    Call(ctx, base, list_tables_begin_level, loader + 624, Whole{ keys }, Whole{ quanta }, Whole{ atoms }, Whole{ atomsOfGroups }, Whole{ groups });

    // What was taken for all this is fixed now. The rest of the memory is for pages {address, size}
    const uint32_t freeArea = frame.Address(72), allMemory = frame.Address(80), rest = frame.Address(56), pageMemory = loader + 175308;
    const uint32_t takenEnd = Load32(loader + 176304);
    Store32(loader + 176292, Load32(loader + 176300));
    Store32(loader + 176296, takenEnd);
    const uint32_t allSize = Load32(loader + 176312);
    Store32(loader + 570900, loader + 32);
    Store64(freeArea, Load64(loader + 176300));
    Store8(loader + 175340, 1);
    Store64(allMemory, Load64(loader + 176308));
    Store32(rest + 4, allSize - Load32(freeArea + 4));
    Store32(rest, Load32(allMemory));
    Store64(pageMemory, Load64(rest));
    // An empty area at its end, for blocks that are given back
    const uint32_t pageMemoryEnd = Load32(pageMemory + 4) + Load32(pageMemory);
    Store32(rest, pageMemoryEnd);
    Store32(rest + 4, Load32(pageMemory + 4) - pageMemoryEnd + Load32(pageMemory));
    Store64(loader + 175332, Load64(rest));
    // Is there room for all resources of the level at the same time?
    if (Load32(pageMemory + 4) >= Load32(zone + 336))
        Store8(loader + 176133, 1);

    // Blocks of the level before were kept, so that they needn't be read again
    if (Load8(loader + 570909) == 0)
        return loader + 176292;
    if (fileKind == kMainMenu)
    {
        // Back in the main menu, which opens a map in the background that may be played next: the one that was open when the player left the menu, or
        // else the one that was played. Both were noted {which kind, the path, 256 letters}
        const uint32_t note = loader + (Load32(frame.Address(96)) == kMainMenu ? 176388 : 176648);
        Call(ctx, base, loader_set_wanted_map, loader, Signed16(Load32(note)), note + 4);
        for (const uint32_t old : { loader + 176388, loader + 176648 })
        {
            Store32(old, kNone);
            Store8(old + 4, 0);
        }
        Call(ctx, base, sound_playback_load_parts, loader);
        Call(ctx, base, map_file_update_wanted, loader);
    }
    // Make room for the pages, sort the kept blocks by the file that they came from, and give them to the page loader
    constexpr uint32_t kKeptBlockSize = 24;
    const uint32_t kept = loader + 176908, keptMemory = loader + 570128;
    Call(ctx, base, kept_blocks_shrink_to, kept, 0u, Whole{ Load64(pageMemory) });
    const uint32_t keptCount = Load32(loader + 570124), keptEnd = kept + keptCount * kKeptBlockSize;
    Store8(frame.Address(52), 0);
    uint32_t result = Call(ctx, base, kept_blocks_sort_by_file, kept, keptEnd, uint32_t(int32_t(keptEnd - kept) / int32_t(kKeptBlockSize)));
    Store64(frame.Address(72), Load64(keptMemory));
    if (Load32(frame.Address(76)) != 0)
    {
        const uint32_t blockWalk = frame.Address(144);  // {functions, the loader, where it is}
        Store32(blockWalk + 4, loader);
        Store32(blockWalk + 8, 0);
        Store32(blockWalk, kReadKept);
        result = Call(ctx, base, stream_cache_fill, loader + 175368, blockWalk, loader + 175364);
    }
    Store32(loader + 570124, 0);
    Store32(keptMemory, 0);
    Store32(keptMemory + 4, 0);
    Store8(loader + 570909, 0);
    return result;
})

// Makes the shapes in a tag for physics ready for use, after its level was loaded. In the file they only have numbers; here each one gets the
// address of its functions, its kind, and the addresses of what belongs to it.
//   In:  r3 the tag
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821C0238, physics_model_prepare_shapes, {
    // The kinds of shapes, with the numbers that the physics uses
    enum Kind : uint32_t
    {
        kBall = 3, kTriangle = 5, kBox = 6, kPill = 7, kPolygon = 8, kMoved = 13, kManyBalls = 16, kTree = 27, kArea = 29
    };
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t tag = ctx.r3.u32, definition = TagData(tag);
    GuestFrame frame(ctx, base, 144);
    // The tag has a list for each kind of shape {how many, address}
    const auto Count = [&](uint32_t list) { return int32_t(Load32(definition + list)); };
    const auto Entry = [&](uint32_t list, int32_t i, uint32_t size) { return Load32(definition + list + 4) + uint32_t(i) * size; };
    // A shape that belongs to another one is written as {(2 bytes) which list, (2 bytes) which entry}
    const auto FindShape = [&](uint32_t reference) {
        Store32(frame.Address(0), Load32(reference));
        return Call(ctx, base, physics_model_get_shape, definition, uint32_t(Load16(frame.Address(0))), uint32_t(Load16(frame.Address(2))));
    };
    // How far the shape reaches over its edge. Tags of the first version have no number for that
    const auto SetSkin = [&](uint32_t entry) {
        if (Byte(definition + 24) < 1)
            StoreFloat(entry + 48, Single(Real(kShapeSkin) * Real(kUnitsPerMeter)));
    };
    uint32_t result = tag;

    // The bodies: which shape each one has
    constexpr uint32_t kBodies = 88, kBalls = 112, kManyBallsList = 124, kPills = 136, kBoxes = 148, kTriangles = 160, kPolygons = 172;
    constexpr uint32_t kCorners = 184, kPlanes = 196, kLists = 220, kChildren = 232, kTrees = 244, kAreas = 396;
    constexpr uint32_t kListSize = 80, kChildSize = 16, kCornersSize = 48, kPlaneSize = 16;
    for (int32_t i = 0; i < Count(kBodies); ++i)
    {
        const uint32_t body = Entry(kBodies, i, 176);
        result = FindShape(body + 88);
        Store32(body + 88, result);
    }
    // The simple shapes come after 32 bytes with their name and so on. A ball lies in a second shape that moves it
    for (int32_t i = 0; i < Count(kBalls); ++i)
    {
        const uint32_t ball = Entry(kBalls, i, 112);
        MakeShape(ball + 32, kBall, kBallFunctions, ball);
        result = Call(ctx, base, shape_wrap_single, ball + 64, 0u, 0u, ball + 32);
    }
    for (int32_t i = 0; i < Count(kManyBallsList); ++i)
        MakeShape(Entry(kManyBallsList, i, 192) + 32, kManyBalls, kManyBallsFunctions, 0);
    for (int32_t i = 0; i < Count(kPills); ++i)
    {
        const uint32_t pill = Entry(kPills, i, 96);
        MakeShape(pill + 32, kPill, kPillFunctions, pill);
    }
    // A box lies in a second shape too, which moves and turns it
    for (int32_t i = 0; i < Count(kBoxes); ++i)
    {
        const uint32_t box = Entry(kBoxes, i, 176), moved = box + 80;
        MakeShape(box + 32, kBox, kBoxFunctions, box);
        Store32(moved + 20, kHolderFunctions);
        Store32(moved + 24, box + 32);
        MakeShape(moved, kMoved, kMovedShapeFunctions, 0);
        // The original makes such a holder on the stack first, and ends it here
        Store32(frame.Address(4), box + 32);
        Store32(frame.Address(0), kHolderFunctions);
        result = Call(ctx, base, physics_holder_end, frame.Address(0));
        SetSkin(box);
    }
    for (int32_t i = 0; i < Count(kTriangles); ++i)
    {
        const uint32_t triangle = Entry(kTriangles, i, 128);
        MakeShape(triangle + 32, kTriangle, kTriangleFunctions, triangle);
        SetSkin(triangle);
    }
    // Bodies with many corners. The corners and planes of all of them lie in two lists, one body after the other
    uint32_t cornersBefore = 0, planesBefore = 0;
    for (int32_t i = 0; i < Count(kPolygons); ++i)
    {
        const uint32_t planes = Load32(definition + kPlanes + 4), corners = Load32(definition + kCorners + 4), polygon = Entry(kPolygons, i, 128);
        MakeShape(polygon + 32, kPolygon, kPolygonFunctions, polygon);
        Store32(polygon + 96, cornersBefore * kCornersSize + corners);
        Store32(polygon + 112, planesBefore * kPlaneSize + planes);
        cornersBefore += Load32(polygon + 100);
        planesBefore += Load32(polygon + 116);
        SetSkin(polygon);
        result = kPolygonFunctions;
    }
    // Lists of shapes. Their children lie in one list too
    uint32_t childrenBefore = 0;
    for (int32_t i = 0; i < Count(kLists); ++i)
    {
        const uint32_t list = Entry(kLists, i, kListSize), children = Load32(definition + kChildren + 4) + childrenBefore * kChildSize;
        Call(ctx, base, shape_list_begin, list);
        Store32(list, kListShapeFunctions);
        Store32(list + 16, kListFunctions);
        KeepShape(list, 0);
        Store32(list + 24, children);
        // The list itself says how many it has
        const uint32_t part = list + 16;
        for (int32_t k = 0; k < int32_t(result = CallMethod(ctx, base, part, 4)); ++k)
        {
            const uint32_t child = children + uint32_t(k) * kChildSize, shape = FindShape(child);
            Store32(child + 4, 0);
            Store32(child, shape);
        }
        childrenBefore += Load32(list + 28);
    }
    // Lists with a tree over them, so that the physics needn't look at each child. The tree is a small program in bytes; the programs of all
    // trees lie one after the other
    constexpr uint32_t kHasOldTrees = 1;  // bit of the tag: the programs don't fit the shapes any more
    uint32_t programOffset = 0;
    for (int32_t i = 0; i < Count(kTrees); ++i)
    {
        const uint32_t tree = Entry(kTrees, i, 32), lists = Load32(definition + kLists + 4);
        Store32(frame.Address(0), Load32(tree + 20));
        const uint32_t which = SignedShort(frame.Address(2));
        uint32_t program = 0;
        if ((Load32(definition) & kHasOldTrees) == 0)
        {
            // {.., +32 where its bytes are, +36 how many}, and from +48 the bytes
            program = Load32(definition + 268) + programOffset;
            const uint32_t bytes = Load32(program + 36);
            Store32(program + 32, program + 48);
            programOffset += (bytes + 63) & ~15u;
        }
        MakeShape(tree, kTree, kTreeShapeFunctions, 0);
        Store32(tree + 16, kHolderFunctions);
        Store32(tree + 20, which * kListSize + lists);
        Store32(tree + 24, program);
        result = kTreeShapeFunctions;
    }
    // Areas that only notice what is in them, such as the one of a gravity lift
    for (int32_t i = 0; i < Count(kAreas); ++i)
    {
        const uint32_t area = Entry(kAreas, i, 44), notices = area + 28, user = Load32(area + 36), shape = FindShape(area + 16);
        Call(ctx, base, shape_area_begin, area, shape, notices);
        Store32(area, kAreaShapeFunctions);
        KeepShape(area, 0);
        MakeShape(notices, kArea, kAreaFunctions, user);
        result = area;
    }
    // At the end each list works out how large it is
    for (int32_t i = 0; i < Count(kLists); ++i)
        result = Call(ctx, base, shape_list_measure, Entry(kLists, i, kListSize));
    return result;
})

// Looks after a changed map for games with flags or bombs: does each team that has something in it have a place where its flag stands
// and one where flags are brought? Where one is missing for one of the two kinds of maps (alike for both teams, or not), the place that
// the level itself has takes its role.
//   In:  r3 map: the changed map {.., +250 how many things the level has, +252 how many there are with the added ones, .., +304 the
//          things, 84 bytes each, .., +54084 which is the first for games}
//        r4 gameKind: which kind of game, as a bit's number in a thing's bits: 0 flags, 6 bombs, ..
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(821D3140, map_variant_give_flags_to_all_teams, {
    // The changed map, and one thing in it
    constexpr uint32_t kLevelCount = 250, kCount = 252, kThings = 304, kThingSize = 84, kFirst = 54084;
    constexpr uint32_t kGameKinds = 60, kSides = 62, kTeam = 63, kKind = 66;
    enum { kIsTakenAway = 0x20, kIsUsed = 0x3FF, kForAlikeMaps = 4, kForOtherMaps = 8 };
    enum { kFlagStand = 15, kFlagGoal = 17, kMostTeams = 10, kNoTeam = 8 };
    enum { kForBoth = 0, kOnlyAlike = 1, kOnlyOther = 2 };  // what the level says about one of its things
    const uint32_t map = ctx.r3.u32, gameKind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128);
    const int32_t first = int16_t(Load16(map + kFirst)), levelCount = int16_t(Load16(map + kLevelCount));
    const int32_t count = int16_t(Load16(map + kCount));
    const auto Thing = [&](int32_t number) { return map + kThings + uint32_t(number) * kThingSize; };
    const auto IsFor = [&](uint32_t thing, uint32_t kind) {
        return Load8(thing + kKind) == kind && (ShiftBit(gameKind) & Load16(thing + kGameKinds)) != 0;
    };

    // One bit for each team: those that have anything at all, and those that have a stand and a goal in each kind of map
    struct Teams
    {
        uint32_t alike = 0, other = 0;
    };
    uint32_t teams = 0;
    Teams withStand, withGoal;
    const auto Note = [&](Teams& of, uint32_t thing) {
        const uint32_t team = ShiftBit(Load8(thing + kTeam));
        if ((Load8(thing + kSides) & kForAlikeMaps) != 0)
            of.alike |= team;
        if ((Load8(thing + kSides) & kForOtherMaps) != 0)
            of.other |= team;
        return team;
    };
    // The things of the level itself. The level says which team they belong to; one that was taken away doesn't count.
    for (int32_t i = first; i < levelCount; ++i)
    {
        const uint32_t thing = Thing(i), settings = Call(ctx, base, map_variant_get_scenario_settings, map, uint32_t(i));
        for (const uint32_t kind : { uint32_t(kFlagStand), uint32_t(kFlagGoal) })
        {
            if (!IsFor(thing, kind))
                continue;
            if (settings != 0)
                teams |= ShiftBit(Load16(settings + 6));
            if ((Load16(thing) & kIsTakenAway) == 0)
                Note(kind == kFlagStand ? withStand : withGoal, thing);
        }
    }
    // The things that were added
    for (int32_t i = levelCount; i < count; ++i)
    {
        const uint32_t thing = Thing(i);
        if ((Load16(thing) & kIsUsed) == 0)
            continue;
        if (IsFor(thing, kFlagStand))
            teams |= Note(withStand, thing);
        if (IsFor(thing, kFlagGoal))
            teams |= Note(withGoal, thing);
    }

    // Takes the place that the level has for a team, if it is for both kinds of maps or for the wanted one. Is it for both?
    const auto TakeFromLevel = [&](uint32_t kind, uint32_t team, uint32_t wanted) {
        for (int32_t i = first; i < levelCount; ++i)
        {
            const uint32_t thing = Thing(i);
            if (!IsFor(thing, kind))
                continue;
            const uint32_t settings = Call(ctx, base, map_variant_get_scenario_settings, map, uint32_t(i));
            if (settings == 0 || Load16(settings + 6) != team)
                continue;
            const uint32_t use = Load32(settings);
            if (use != kForBoth && use != wanted)
                continue;
            Store16(thing, (Load16(thing) & 0xFFD6) | 9);  // it is there again, and its settings count
            Store8(thing + kTeam, team);
            uint32_t sides = Load8(thing + kSides) | kForAlikeMaps | kForOtherMaps;
            if (use == kOnlyOther)
                sides &= ~uint32_t(kForAlikeMaps);
            else if (use != kForBoth)
                sides &= ~uint32_t(kForOtherMaps);
            Store8(thing + kSides, sides);
            return use == kForBoth;
        }
        return false;
    };
    // The stands. With flags only the first team gets one here, with bombs all but the first.
    if ((withStand.alike & withStand.other & teams) != teams)
    {
        uint32_t complete = withStand.alike;
        for (uint32_t team = 0; team < kMostTeams; ++team)
        {
            const uint32_t bit = ShiftBit(team);
            if ((bit & teams) == 0 || (bit & withStand.other) != 0)
                continue;
            if (gameKind == 0 ? team != 0 : gameKind == 6 && team == 0)
                continue;
            if (TakeFromLevel(kFlagStand, team, kOnlyOther))
                complete |= bit;
        }
        for (uint32_t team = 0; team < kMostTeams; ++team)
        {
            if ((ShiftBit(team) & teams) != 0 && (ShiftBit(team) & complete) == 0)
                TakeFromLevel(kFlagStand, team, kOnlyAlike);
        }
    }
    // The goals: just the other way round
    if ((withGoal.alike & withGoal.other & teams) != teams)
    {
        uint32_t complete = withGoal.alike;
        for (uint32_t team = 0; team < kMostTeams; ++team)
        {
            const uint32_t bit = ShiftBit(team);
            if ((bit & teams) == 0 || (bit & withGoal.other) != 0 || team == kNoTeam)
                continue;
            if (gameKind == 0 ? team == 0 : gameKind == 6 && team != 0)
                continue;
            if (TakeFromLevel(kFlagGoal, team, kOnlyOther))
                complete |= bit;
        }
        for (uint32_t team = 0; team < kMostTeams; ++team)
        {
            if ((ShiftBit(team) & teams) != 0 && (ShiftBit(team) & complete) == 0 && team != kNoTeam)
                TakeFromLevel(kFlagGoal, team, kOnlyAlike);
        }
    }
    return ctx.r3.u32;  // a leftover
})

// Stores the changed map that the game just loads among the files that the game keeps by itself, unless the newest one of them is the
// same map.
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82228998, autosaved_map_write_if_changed, {
    constexpr uint32_t kWholeFile = 0xE1F0, kMapSize = 0xE1D8, kHeadSize = 248, kStoreSize = 4096, kMostFiles = 25, kKindMap = 10;
    constexpr uint32_t kEntrySize = 536, kEntryCheckSum = 280, kEntryTime = 528;  // of a stored file in the list
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 75984);
    // The file {.., +64 a copy of the map's head, .., +328 the map, .., +57828 its size}, and what is needed to write it
    const uint32_t file = frame.Address(18080), head = file + 64, map = file + 328;
    const uint32_t work = frame.Address(16), wasOpened = frame.Address(288), path = frame.Address(304);
    const uint32_t writer = frame.Address(560), store = frame.Address(576);  // {file, store, size, used}
    const uint32_t countAt = frame.Address(0), list = frame.Address(4672);
    Call(ctx, base, stored_map_file_make, file);
    const uint32_t forgeRuns = Call(ctx, base, forge_is_running);
    if (!True(forgeRuns))
    {
        Call(ctx, base, forge_map_copy_for_storing, TlsSlot(ctx, kGame) + 1184, map);
    }
    else
    {
        // In the forge only a map that was changed; one without a name gets that of the game
        if (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 59572) == 0)
            return forgeRuns;
        Call(ctx, base, forge_map_copy_for_storing, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, map);
        if (Call(ctx, base, ustrlen, map + 8) == 0)
            Call(ctx, base, saved_thing_set_name, map, TlsSlot(ctx, kGame) + 1192);
    }
    // Which of the files that are already there is the newest?
    Store32(countAt, 0);
    if (!True(Call(ctx, base, stored_files_list, 1u, list, 0u, kMostFiles, countAt, 0u)))
        return ctx.r3.u32;
    const int32_t count = int32_t(Load32(countAt));
    uint32_t newest = kNone;
    for (int32_t i = 0; i < count; ++i)
    {
        const auto Time = [&](uint32_t number) { return list + number * kEntrySize + kEntryTime; };
        if (newest == kNone || int32_t(Call(ctx, base, CompareFileTime, Time(newest), Time(uint32_t(i)))) < 0)
            newest = uint32_t(i);
    }
    if (newest != kNone)
    {
        Call(ctx, base, map_variant_make_check_sum, map);
        if (Load64(list + newest * kEntrySize + kEntryCheckSum) == ctx.r3.u64)
            return ctx.r3.u32;  // it is the same map
    }

    // Write a new one
    Store8(path, 0);
    Call(ctx, base, memory_copy, head, map, kHeadSize);
    for (int i = 0; i < 2; ++i)
    {
        Call(ctx, base, map_variant_make_check_sum, map);
        Store64(head, ctx.r3.u64);
    }
    Store32(file + 57828, kMapSize);
    Call(ctx, base, stored_file_make_new_path, kKindMap, path);
    Call(ctx, base, stored_work_open_file, work, path);
    Store32(writer + 12, 0);
    Store32(writer, work);
    Store32(writer + 4, store);
    Store32(writer + 8, kStoreSize);
    Call(ctx, base, file_writer_write, writer, file, kWholeFile);
    if (int32_t(Load32(writer + 12)) > 0)
    {
        Call(ctx, base, file_write, Load32(writer), Load32(writer + 8), Load32(writer + 4));
        Store32(writer + 12, 0);
    }
    if (Load8(wasOpened) != 0)
        Call(ctx, base, file_close, work);
    return ctx.r3.u32;
})
