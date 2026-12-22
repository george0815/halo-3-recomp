// Putting the parts of the game state in their places (docs/ROADMAP.md 6.2).
//
// Everything that changes during a game (players, objects, AI, timers...) is kept together in one large block of
// memory, the "game state", so that it can be saved and loaded in one go. The block is made of about 180 tables. The
// game finds each one through a "slot": a word in a small list that belongs to the thread (TLS, "thread local
// storage"). When the game state is set up or loaded, one tiny function per table stores the table's address in its
// slot. Those functions are here.
//
// There are two kinds. "connect" is for data arrays (see cseries/data_array.cpp), whose inner addresses have to
// be repaired first. "set" only stores the address. The number given to it is the slot's place in the list, in bytes.
// The comment behind each line says what the table holds: the game's own name for it when that is known
// (H3Native/types/game_state_slots.h). Where it isn't, the function's name has the slot's number instead.

#include "cseries/data_array.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // Where a slot is: r13 points at the thread's own record, and its first word at the list of slots.
    uint32_t TlsSlotAddress(const PPCContext& ctx, uint32_t slot)
    {
        return h3::native::objects::Load32(ctx.r13.u32) + slot;
    }

    // Repairs a data array (r3) and stores its address in a slot. Returns the slot's address, which is what the
    // original leaves in r3.
    std::optional<uint32_t> ConnectThunk(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t slot)
    {
        uint32_t address = TlsSlotAddress(ctx, slot);
        // Only for the replay check: also compare the slot with what the original leaves there
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, 4);
        h3::native::cseries::DataArrayConnect(stores, address, ctx.r3.u32);
        return address;
    }

    // Stores an address (r3) in a slot. r3 stays as it is.
    std::optional<uint32_t> SetterThunk(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t slot)
    {
        uint32_t address = TlsSlotAddress(ctx, slot);
        // Only for the replay check: also compare the slot with what the original leaves there
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, 4);
        stores.Store32(address, ctx.r3.u32);
        return ctx.r3.u32;
    }
}

// Data arrays: r3 is the array.
H3_REPLACE_STORES(821D7550, game_state_connect_players, { return ConnectThunk(ctx, stores, run, 96); })  // players
H3_REPLACE_STORES(82229AF0, game_state_connect_breakable_surface_set_broken_events, { return ConnectThunk(ctx, stores, run, 332); })  // breakable surface set broken ev
H3_REPLACE_STORES(8222E638, game_state_connect_decal_system, { return ConnectThunk(ctx, stores, run, 436); })  // decal_system
H3_REPLACE_STORES(82230138, game_state_connect_tls_588, { return ConnectThunk(ctx, stores, run, 588); })  // not known yet
H3_REPLACE_STORES(82232CA0, game_state_connect_effect, { return ConnectThunk(ctx, stores, run, 136); })  // effect
H3_REPLACE_STORES(82232CB8, game_state_connect_effect_event, { return ConnectThunk(ctx, stores, run, 200); })  // effect event
H3_REPLACE_STORES(82232CD0, game_state_connect_effect_location, { return ConnectThunk(ctx, stores, run, 236); })  // effect location
H3_REPLACE_STORES(82232CE8, game_state_connect_effect_geometry_sample, { return ConnectThunk(ctx, stores, run, 440); })  // effect geometry sample
H3_REPLACE_STORES(8223D578, game_state_connect_screen_effect, { return ConnectThunk(ctx, stores, run, 476); })  // screen_effect
H3_REPLACE_STORES(82241C10, game_state_connect_recorded_animations, { return ConnectThunk(ctx, stores, run, 580); })  // recorded animations
H3_REPLACE_STORES(82263C48, game_state_connect_object_list_header, { return ConnectThunk(ctx, stores, run, 460); })  // object list header
H3_REPLACE_STORES(82263C60, game_state_connect_list_object_reference, { return ConnectThunk(ctx, stores, run, 620); })  // list object reference
H3_REPLACE_STORES(822B3798, game_state_connect_tls_520, { return ConnectThunk(ctx, stores, run, 520); })  // not known yet
H3_REPLACE_STORES(822B3E18, game_state_connect_particle_system, { return ConnectThunk(ctx, stores, run, 340); })  // particle_system
H3_REPLACE_STORES(822B4530, game_state_connect_contrail_system, { return ConnectThunk(ctx, stores, run, 392); })  // contrail_system
H3_REPLACE_STORES(822B4D10, game_state_connect_tls_496, { return ConnectThunk(ctx, stores, run, 496); })  // not known yet
H3_REPLACE_STORES(822B52F0, game_state_connect_tls_528, { return ConnectThunk(ctx, stores, run, 528); })  // not known yet
H3_REPLACE_STORES(822B5E50, game_state_connect_tls_596, { return ConnectThunk(ctx, stores, run, 596); })  // not known yet
H3_REPLACE_STORES(822B64A8, game_state_connect_tls_396, { return ConnectThunk(ctx, stores, run, 396); })  // not known yet
H3_REPLACE_STORES(822B6580, game_state_connect_light_volume_system, { return ConnectThunk(ctx, stores, run, 400); })  // light_volume_system
H3_REPLACE_STORES(822B6620, game_state_connect_tls_500, { return ConnectThunk(ctx, stores, run, 500); })  // not known yet
H3_REPLACE_STORES(822B66E8, game_state_connect_tls_532, { return ConnectThunk(ctx, stores, run, 532); })  // not known yet
H3_REPLACE_STORES(822B6AB8, game_state_connect_beam_system, { return ConnectThunk(ctx, stores, run, 404); })  // beam_system
H3_REPLACE_STORES(822B6FF8, game_state_connect_tls_504, { return ConnectThunk(ctx, stores, run, 504); })  // not known yet
H3_REPLACE_STORES(822B7278, game_state_connect_tls_536, { return ConnectThunk(ctx, stores, run, 536); })  // not known yet
H3_REPLACE_STORES(823004C0, game_state_connect_tls_428, { return ConnectThunk(ctx, stores, run, 428); })  // not known yet
H3_REPLACE_STORES(82317498, game_state_connect_object, { return ConnectThunk(ctx, stores, run, 168); })  // object
H3_REPLACE_STORES(82317660, game_state_connect_cluster_collideable_object_reference, { return ConnectThunk(ctx, stores, run, 12); })  // cluster collideable object refe
H3_REPLACE_STORES(82317678, game_state_connect_collideable_object_cluster_reference, { return ConnectThunk(ctx, stores, run, 16); })  // collideable object cluster refe
H3_REPLACE_STORES(823176A8, game_state_connect_cluster_noncollideable_object_reference, { return ConnectThunk(ctx, stores, run, 24); })  // cluster noncollideable object r
H3_REPLACE_STORES(823176C0, game_state_connect_noncollideable_object_cluster_reference, { return ConnectThunk(ctx, stores, run, 28); })  // noncollideable object cluster r
H3_REPLACE_STORES(82333328, game_state_connect_cluster_light_reference, { return ConnectThunk(ctx, stores, run, 36); })  // cluster light reference
H3_REPLACE_STORES(82333340, game_state_connect_light_cluster_reference, { return ConnectThunk(ctx, stores, run, 40); })  // light cluster reference
H3_REPLACE_STORES(82333358, game_state_connect_lights, { return ConnectThunk(ctx, stores, run, 232); })  // lights
H3_REPLACE_STORES(82335648, game_state_connect_widget, { return ConnectThunk(ctx, stores, run, 352); })  // widget
H3_REPLACE_STORES(82358398, game_state_connect_device_groups, { return ConnectThunk(ctx, stores, run, 296); })  // device groups
H3_REPLACE_STORES(823674A8, game_state_connect_antenna, { return ConnectThunk(ctx, stores, run, 508); })  // antenna
H3_REPLACE_STORES(823680F0, game_state_connect_cloth, { return ConnectThunk(ctx, stores, run, 320); })  // cloth
H3_REPLACE_STORES(8236A178, game_state_connect_leaf_system, { return ConnectThunk(ctx, stores, run, 380); })  // leaf system
H3_REPLACE_STORES(8236BEB8, game_state_connect_muffin, { return ConnectThunk(ctx, stores, run, 512); })  // muffin
H3_REPLACE_STORES(8244EB80, game_state_connect_cached_object_render_states, { return ConnectThunk(ctx, stores, run, 272); })  // cached object render states
H3_REPLACE_STORES(8245F250, game_state_connect_tls_420, { return ConnectThunk(ctx, stores, run, 420); })  // not known yet
H3_REPLACE_STORES(8245F2C8, game_state_connect_tls_464, { return ConnectThunk(ctx, stores, run, 464); })  // not known yet
H3_REPLACE_STORES(82460FE0, game_state_connect_contrail_gpu, { return ConnectThunk(ctx, stores, run, 516); })  // c_contrail_gpu
H3_REPLACE_STORES(82461058, game_state_connect_tls_544, { return ConnectThunk(ctx, stores, run, 544); })  // not known yet
H3_REPLACE_STORES(82463810, game_state_connect_light_volume_gpu, { return ConnectThunk(ctx, stores, run, 484); })  // c_light_volume_gpu
H3_REPLACE_STORES(82463828, game_state_connect_tls_564, { return ConnectThunk(ctx, stores, run, 564); })  // not known yet
H3_REPLACE_STORES(824645D0, game_state_connect_beam_gpu, { return ConnectThunk(ctx, stores, run, 488); })  // c_beam_gpu
H3_REPLACE_STORES(824645E8, game_state_connect_tls_568, { return ConnectThunk(ctx, stores, run, 568); })  // not known yet
H3_REPLACE_STORES(824712D0, game_state_connect_chud_widgets_680, { return ConnectThunk(ctx, stores, run, 680); })  // chud widgets
H3_REPLACE_STORES(824712E8, game_state_connect_chud_widgets_684, { return ConnectThunk(ctx, stores, run, 684); })  // chud widgets
H3_REPLACE_STORES(82471300, game_state_connect_chud_widgets_688, { return ConnectThunk(ctx, stores, run, 688); })  // chud widgets
H3_REPLACE_STORES(82471318, game_state_connect_chud_widgets_692, { return ConnectThunk(ctx, stores, run, 692); })  // chud widgets

// Other tables: r3 is the address.
H3_REPLACE_STORES(821A81A8, game_state_set_main_timing, { return SetterThunk(ctx, stores, run, 312); })  // main_timing
H3_REPLACE_STORES(821A8378, game_state_set_tls_208, { return SetterThunk(ctx, stores, run, 208); })  // not known yet
H3_REPLACE_STORES(821A8388, game_state_set_tls_472, { return SetterThunk(ctx, stores, run, 472); })  // not known yet
H3_REPLACE_STORES(821B65B0, game_state_set_structure_seam_globals, { return SetterThunk(ctx, stores, run, 372); })  // s_structure_seam_globals
H3_REPLACE_STORES(821B7088, game_state_set_tls_128, { return SetterThunk(ctx, stores, run, 128); })  // not known yet
H3_REPLACE_STORES(821BE878, game_state_set_visibility_active_portals, { return SetterThunk(ctx, stores, run, 696); })  // visibility active portals
H3_REPLACE_STORES(821D6EC8, game_state_set_game_time_globals, { return SetterThunk(ctx, stores, run, 188); })  // game time globals
H3_REPLACE_STORES(821D7568, game_state_set_players_globals, { return SetterThunk(ctx, stores, run, 124); })  // players globals
H3_REPLACE_STORES(821F71C8, game_state_set_player_mapping_globals, { return SetterThunk(ctx, stores, run, 216); })  // player mapping globals
H3_REPLACE_STORES(82200D68, game_state_set_director_globals, { return SetterThunk(ctx, stores, run, 268); })  // director globals
H3_REPLACE_STORES(82200D78, game_state_set_tls_604, { return SetterThunk(ctx, stores, run, 604); })  // not known yet
H3_REPLACE_STORES(82202A30, game_state_set_observer_globals, { return SetterThunk(ctx, stores, run, 716); })  // observer globals
H3_REPLACE_STORES(82202A40, game_state_set_observer_gamestate_globals, { return SetterThunk(ctx, stores, run, 636); })  // observer gamestate globals
H3_REPLACE_STORES(82205E70, game_state_set_tls_376, { return SetterThunk(ctx, stores, run, 376); })  // not known yet
H3_REPLACE_STORES(82205E80, game_state_set_game_engine_globals, { return SetterThunk(ctx, stores, run, 100); })  // game engine globals
H3_REPLACE_STORES(8220ED00, game_state_set_tls_608, { return SetterThunk(ctx, stores, run, 608); })  // not known yet
H3_REPLACE_STORES(82211D50, game_state_set_player_control_globals, { return SetterThunk(ctx, stores, run, 120); })  // player control globals
H3_REPLACE_STORES(82211D60, game_state_set_player_control_globals_deterministic, { return SetterThunk(ctx, stores, run, 328); })  // player control globals deterministic
H3_REPLACE_STORES(82217640, game_state_set_campaign_meta_game_globals, { return SetterThunk(ctx, stores, run, 196); })  // campaign meta-game globals
H3_REPLACE_STORES(82223158, game_state_set_game_allegiance_globals, { return SetterThunk(ctx, stores, run, 276); })  // game allegiance globals
H3_REPLACE_STORES(82223D50, game_state_set_player_training_globals, { return SetterThunk(ctx, stores, run, 212); })  // player training globals
H3_REPLACE_STORES(822261A8, game_state_set_physics_constants, { return SetterThunk(ctx, stores, run, 228); })  // physics constants
H3_REPLACE_STORES(82226898, game_state_set_soft_surface_globals, { return SetterThunk(ctx, stores, run, 644); })  // soft surface globals
H3_REPLACE_STORES(82229AE0, game_state_set_breakable_surface_globals, { return SetterThunk(ctx, stores, run, 172); })  // breakable surface breakable_surface_globals
H3_REPLACE_STORES(8222D2F8, game_state_set_decal_counts, { return SetterThunk(ctx, stores, run, 424); })  // decal counts
H3_REPLACE_STORES(8222E628, game_state_set_decal_messaging_queue, { return SetterThunk(ctx, stores, run, 628); })  // decal messaging queue
H3_REPLACE_STORES(82232D00, game_state_set_effect_lightprobes, { return SetterThunk(ctx, stores, run, 592); })  // effect lightprobes
H3_REPLACE_STORES(82232D20, game_state_set_effect_messaging_queue, { return SetterThunk(ctx, stores, run, 612); })  // effect messaging queue
H3_REPLACE_STORES(8223E3D0, game_state_set_player_effects, { return SetterThunk(ctx, stores, run, 204); })  // player effects
H3_REPLACE_STORES(8223F330, game_state_set_cinematic_globals, { return SetterThunk(ctx, stores, run, 184); })  // cinematic globals
H3_REPLACE_STORES(8223F340, game_state_set_cinematic_new_globals, { return SetterThunk(ctx, stores, run, 156); })  // cinematic new globals
H3_REPLACE_STORES(8223F350, game_state_set_cinematic_light_globals, { return SetterThunk(ctx, stores, run, 704); })  // cinematic light globals
H3_REPLACE_STORES(82290ED0, game_state_set_scripted_camera_globals, { return SetterThunk(ctx, stores, run, 140); })  // scripted camera globals
H3_REPLACE_STORES(82317478, game_state_set_object_messaging_queue, { return SetterThunk(ctx, stores, run, 632); })  // object messaging queue
H3_REPLACE_STORES(82317488, game_state_set_object_globals, { return SetterThunk(ctx, stores, run, 176); })  // object globals
H3_REPLACE_STORES(823174B0, game_state_set_object_name_list, { return SetterThunk(ctx, stores, run, 560); })  // object name list
H3_REPLACE_STORES(823174C0, game_state_set_object_render_data, { return SetterThunk(ctx, stores, run, 712); })  // OBJ: Render Data
H3_REPLACE_STORES(82317648, game_state_set_tls_20, { return SetterThunk(ctx, stores, run, 20); })  // not known yet
H3_REPLACE_STORES(82317690, game_state_set_tls_32, { return SetterThunk(ctx, stores, run, 32); })  // not known yet
H3_REPLACE_STORES(8232EBB0, game_state_set_object_early_movers, { return SetterThunk(ctx, stores, run, 264); })  // object early movers
H3_REPLACE_STORES(8232FE48, game_state_set_object_scripting, { return SetterThunk(ctx, stores, run, 300); })  // object scripting
H3_REPLACE_STORES(82333310, game_state_set_tls_44, { return SetterThunk(ctx, stores, run, 44); })  // not known yet
H3_REPLACE_STORES(82333370, game_state_set_nondet_light_data, { return SetterThunk(ctx, stores, run, 736); })  // nondet_light_data
H3_REPLACE_STORES(82333380, game_state_set_lights_globals, { return SetterThunk(ctx, stores, run, 452); })  // lights globals
H3_REPLACE_STORES(824470B0, game_state_set_tls_284, { return SetterThunk(ctx, stores, run, 284); })  // not known yet
H3_REPLACE_STORES(824470C0, game_state_set_hue_saturation_control, { return SetterThunk(ctx, stores, run, 540); })  // hue saturation control
H3_REPLACE_STORES(8244A490, game_state_set_dof_globals, { return SetterThunk(ctx, stores, run, 356); })  // DOF globals
H3_REPLACE_STORES(8244A9D8, game_state_set_interaction_ripples, { return SetterThunk(ctx, stores, run, 480); })  // interaction ripples
H3_REPLACE_STORES(8244D1F0, game_state_set_render_texture_globals, { return SetterThunk(ctx, stores, run, 164); })  // render texture globals
H3_REPLACE_STORES(8244D620, game_state_set_scripted_exposure_globals, { return SetterThunk(ctx, stores, run, 224); })  // scripted exposure globals
H3_REPLACE_STORES(8244DE80, game_state_set_render_game_globals, { return SetterThunk(ctx, stores, run, 660); })  // render game globals
H3_REPLACE_STORES(82467070, game_state_set_rasterizer, { return SetterThunk(ctx, stores, run, 468); })  // rasterizer
H3_REPLACE_STORES(82468EF0, game_state_set_render_object, { return SetterThunk(ctx, stores, run, 740); })  // render object
H3_REPLACE_STORES(82471330, game_state_set_tls_220, { return SetterThunk(ctx, stores, run, 220); })  // not known yet
H3_REPLACE_STORES(82471340, game_state_set_tls_348, { return SetterThunk(ctx, stores, run, 348); })  // not known yet
H3_REPLACE_STORES(824731D8, game_state_set_fp_weapons, { return SetterThunk(ctx, stores, run, 728); })  // fp weapons
H3_REPLACE_STORES(824731E8, game_state_set_fp_orientations, { return SetterThunk(ctx, stores, run, 724); })  // fp orientations
H3_REPLACE_STORES(82487820, game_state_set_chud, { return SetterThunk(ctx, stores, run, 248); })  // chud
H3_REPLACE_STORES(824F71C8, game_state_set_ai_globals, { return SetterThunk(ctx, stores, run, 112); })  // ai globals

H3_REPLACE_STORES(821BA860, game_state_set_havok_gamestate, { return SetterThunk(ctx, stores, run, 624); })  // havok gamestate
H3_REPLACE_STORES(821F6B90, game_state_set_random_math, { return SetterThunk(ctx, stores, run, 700); })  // random math
H3_REPLACE_STORES(821FAE40, game_state_set_sound_classes, { return SetterThunk(ctx, stores, run, 552); })  // sound classes
H3_REPLACE_STORES(821FBEC8, game_state_set_game_sound_globals, { return SetterThunk(ctx, stores, run, 256); })  // game sound globals
H3_REPLACE_STORES(821FBED8, game_state_set_game_sound_scripted_impulses, { return SetterThunk(ctx, stores, run, 448); })  // game sound scripted impulses
H3_REPLACE_STORES(82217060, game_state_set_rumble, { return SetterThunk(ctx, stores, run, 412); })  // rumble
H3_REPLACE_STORES(822263D8, game_state_set_kill_trigger_volume_state, { return SetterThunk(ctx, stores, run, 556); })  // kill trigger volume state
H3_REPLACE_STORES(82232D10, game_state_set_effect_counts, { return SetterThunk(ctx, stores, run, 304); })  // effect counts
H3_REPLACE_STORES(8223DC08, game_state_set_tls_720, { return SetterThunk(ctx, stores, run, 720); })  // not known yet
H3_REPLACE_STORES(8223E278, game_state_set_game_sound_player_effects_globals, { return SetterThunk(ctx, stores, run, 616); })  // game sound player effects globals
H3_REPLACE_STORES(82242A40, game_state_set_scenario_interpolator_globals, { return SetterThunk(ctx, stores, run, 364); })  // scenario interpolator globals
H3_REPLACE_STORES(822432F0, game_state_set_game_save_globals, { return SetterThunk(ctx, stores, run, 280); })  // game save globals
H3_REPLACE_STORES(82247FE0, game_state_set_tls_316, { return SetterThunk(ctx, stores, run, 316); })  // not known yet
H3_REPLACE_STORES(8224BA40, game_state_set_hs_runtime_globals, { return SetterThunk(ctx, stores, run, 336); })  // hs runtime globals
H3_REPLACE_STORES(823306D0, game_state_set_object_schedule_globals, { return SetterThunk(ctx, stores, run, 432); })  // object schedule globals
H3_REPLACE_STORES(82330BC8, game_state_set_object_placement_globals, { return SetterThunk(ctx, stores, run, 656); })  // object placement globals
H3_REPLACE_STORES(823362C8, game_state_set_damage_globals, { return SetterThunk(ctx, stores, run, 344); })  // damage globals
H3_REPLACE_STORES(82112D48, game_state_set_recycling_volumes, { return SetterThunk(ctx, stores, run, 288); })  // recycling_volumes
H3_REPLACE_STORES(824FAC20, game_state_set_ai_player_state_globals, { return SetterThunk(ctx, stores, run, 388); })  // ai player state globals
H3_REPLACE_STORES(824FD610, game_state_set_ai_reference_frame, { return SetterThunk(ctx, stores, run, 524); })  // ai_reference_frame
H3_REPLACE_STORES(8250D018, game_state_set_task_records, { return SetterThunk(ctx, stores, run, 732); })  // task records
H3_REPLACE_STORES(8251E388, game_state_set_vocalization_timers, { return SetterThunk(ctx, stores, run, 600); })  // vocalization timers
H3_REPLACE_STORES(82524598, game_state_set_swarm_spawner, { return SetterThunk(ctx, stores, run, 444); })  // swarm_spawner
H3_REPLACE_STORES(825245A8, game_state_set_spawner_globals, { return SetterThunk(ctx, stores, run, 640); })  // spawner_globals
