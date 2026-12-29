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
// (H3Native/types/game_state_slots.h; the game cuts it off after 31 letters). Where it isn't, the function's name has the slot's number instead.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(821EC830, data_array_connect);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load32;

    // Where a slot is: r13 points at the thread's own record, and its first word at the list of slots
    uint32_t SlotAddress(const PPCContext& ctx, uint32_t slot) { return Load32(ctx.r13.u32) + slot; }

    // Repairs a data array (r3) and stores its address in a slot. Returns the slot's address, which is what the original leaves in r3
    uint32_t Connect(PPCContext& ctx, uint8_t* base, uint32_t slot)
    {
        return Call(ctx, base, data_array_connect, SlotAddress(ctx, slot), ctx.r3.u32);
    }

    // Stores an address (r3) in a slot. r3 stays as it is
    uint32_t Set(const PPCContext& ctx, uint32_t slot)
    {
        Store32(SlotAddress(ctx, slot), ctx.r3.u32);
        return ctx.r3.u32;
    }
}

// Data arrays: r3 is the array.
H3_REPLACE_INT(821D7550, game_state_connect_players, { return Connect(ctx, base, 96); })  // players
// breakable surface set broken ev
H3_REPLACE_INT(82229AF0, game_state_connect_breakable_surface_set_broken_events, { return Connect(ctx, base, 332); })
H3_REPLACE_INT(8222E638, game_state_connect_decal_system, { return Connect(ctx, base, 436); })  // decal_system
H3_REPLACE_INT(82230138, game_state_connect_tls_588, { return Connect(ctx, base, 588); })  // not known yet
H3_REPLACE_INT(82232CA0, game_state_connect_effect, { return Connect(ctx, base, 136); })  // effect
H3_REPLACE_INT(82232CB8, game_state_connect_effect_event, { return Connect(ctx, base, 200); })  // effect event
H3_REPLACE_INT(82232CD0, game_state_connect_effect_location, { return Connect(ctx, base, 236); })  // effect location
H3_REPLACE_INT(82232CE8, game_state_connect_effect_geometry_sample, { return Connect(ctx, base, 440); })  // effect geometry sample
H3_REPLACE_INT(8223D578, game_state_connect_screen_effect, { return Connect(ctx, base, 476); })  // screen_effect
H3_REPLACE_INT(82241C10, game_state_connect_recorded_animations, { return Connect(ctx, base, 580); })  // recorded animations
H3_REPLACE_INT(82263C48, game_state_connect_object_list_header, { return Connect(ctx, base, 460); })  // object list header
H3_REPLACE_INT(82263C60, game_state_connect_list_object_reference, { return Connect(ctx, base, 620); })  // list object reference
H3_REPLACE_INT(822B3798, game_state_connect_tls_520, { return Connect(ctx, base, 520); })  // not known yet
H3_REPLACE_INT(822B3E18, game_state_connect_particle_system, { return Connect(ctx, base, 340); })  // particle_system
H3_REPLACE_INT(822B4530, game_state_connect_contrail_system, { return Connect(ctx, base, 392); })  // contrail_system
H3_REPLACE_INT(822B4D10, game_state_connect_tls_496, { return Connect(ctx, base, 496); })  // not known yet
H3_REPLACE_INT(822B52F0, game_state_connect_tls_528, { return Connect(ctx, base, 528); })  // not known yet
H3_REPLACE_INT(822B5E50, game_state_connect_tls_596, { return Connect(ctx, base, 596); })  // not known yet
H3_REPLACE_INT(822B64A8, game_state_connect_tls_396, { return Connect(ctx, base, 396); })  // not known yet
H3_REPLACE_INT(822B6580, game_state_connect_light_volume_system, { return Connect(ctx, base, 400); })  // light_volume_system
H3_REPLACE_INT(822B6620, game_state_connect_tls_500, { return Connect(ctx, base, 500); })  // not known yet
H3_REPLACE_INT(822B66E8, game_state_connect_tls_532, { return Connect(ctx, base, 532); })  // not known yet
H3_REPLACE_INT(822B6AB8, game_state_connect_beam_system, { return Connect(ctx, base, 404); })  // beam_system
H3_REPLACE_INT(822B6FF8, game_state_connect_tls_504, { return Connect(ctx, base, 504); })  // not known yet
H3_REPLACE_INT(822B7278, game_state_connect_tls_536, { return Connect(ctx, base, 536); })  // not known yet
H3_REPLACE_INT(823004C0, game_state_connect_tls_428, { return Connect(ctx, base, 428); })  // not known yet
H3_REPLACE_INT(82317498, game_state_connect_object, { return Connect(ctx, base, 168); })  // object
// cluster collideable object refe
H3_REPLACE_INT(82317660, game_state_connect_cluster_collideable_object_reference, { return Connect(ctx, base, 12); })
// collideable object cluster refe
H3_REPLACE_INT(82317678, game_state_connect_collideable_object_cluster_reference, { return Connect(ctx, base, 16); })
// cluster noncollideable object r
H3_REPLACE_INT(823176A8, game_state_connect_cluster_noncollideable_object_reference, { return Connect(ctx, base, 24); })
// noncollideable object cluster r
H3_REPLACE_INT(823176C0, game_state_connect_noncollideable_object_cluster_reference, { return Connect(ctx, base, 28); })
H3_REPLACE_INT(82333328, game_state_connect_cluster_light_reference, { return Connect(ctx, base, 36); })  // cluster light reference
H3_REPLACE_INT(82333340, game_state_connect_light_cluster_reference, { return Connect(ctx, base, 40); })  // light cluster reference
H3_REPLACE_INT(82333358, game_state_connect_lights, { return Connect(ctx, base, 232); })  // lights
H3_REPLACE_INT(82335648, game_state_connect_widget, { return Connect(ctx, base, 352); })  // widget
H3_REPLACE_INT(82358398, game_state_connect_device_groups, { return Connect(ctx, base, 296); })  // device groups
H3_REPLACE_INT(823674A8, game_state_connect_antenna, { return Connect(ctx, base, 508); })  // antenna
H3_REPLACE_INT(823680F0, game_state_connect_cloth, { return Connect(ctx, base, 320); })  // cloth
H3_REPLACE_INT(8236A178, game_state_connect_leaf_system, { return Connect(ctx, base, 380); })  // leaf system
H3_REPLACE_INT(8236BEB8, game_state_connect_muffin, { return Connect(ctx, base, 512); })  // muffin
H3_REPLACE_INT(8244EB80, game_state_connect_cached_object_render_states, { return Connect(ctx, base, 272); })  // cached object render states
H3_REPLACE_INT(8245F250, game_state_connect_tls_420, { return Connect(ctx, base, 420); })  // not known yet
H3_REPLACE_INT(8245F2C8, game_state_connect_tls_464, { return Connect(ctx, base, 464); })  // not known yet
H3_REPLACE_INT(82460FE0, game_state_connect_contrail_gpu, { return Connect(ctx, base, 516); })  // c_contrail_gpu
H3_REPLACE_INT(82461058, game_state_connect_tls_544, { return Connect(ctx, base, 544); })  // not known yet
H3_REPLACE_INT(82463810, game_state_connect_light_volume_gpu, { return Connect(ctx, base, 484); })  // c_light_volume_gpu
H3_REPLACE_INT(82463828, game_state_connect_tls_564, { return Connect(ctx, base, 564); })  // not known yet
H3_REPLACE_INT(824645D0, game_state_connect_beam_gpu, { return Connect(ctx, base, 488); })  // c_beam_gpu
H3_REPLACE_INT(824645E8, game_state_connect_tls_568, { return Connect(ctx, base, 568); })  // not known yet
H3_REPLACE_INT(824712D0, game_state_connect_chud_widgets_680, { return Connect(ctx, base, 680); })  // chud widgets
H3_REPLACE_INT(824712E8, game_state_connect_chud_widgets_684, { return Connect(ctx, base, 684); })  // chud widgets
H3_REPLACE_INT(82471300, game_state_connect_chud_widgets_688, { return Connect(ctx, base, 688); })  // chud widgets
H3_REPLACE_INT(82471318, game_state_connect_chud_widgets_692, { return Connect(ctx, base, 692); })  // chud widgets

// Other tables: r3 is the address.
H3_REPLACE_INT(821A81A8, game_state_set_main_timing, { return Set(ctx, 312); })  // main_timing
H3_REPLACE_INT(821A8378, game_state_set_tls_208, { return Set(ctx, 208); })  // not known yet
H3_REPLACE_INT(821A8388, game_state_set_tls_472, { return Set(ctx, 472); })  // not known yet
H3_REPLACE_INT(821B65B0, game_state_set_structure_seam_globals, { return Set(ctx, 372); })  // s_structure_seam_globals
H3_REPLACE_INT(821B7088, game_state_set_tls_128, { return Set(ctx, 128); })  // not known yet
H3_REPLACE_INT(821BE878, game_state_set_visibility_active_portals, { return Set(ctx, 696); })  // visibility active portals
H3_REPLACE_INT(821D6EC8, game_state_set_game_time_globals, { return Set(ctx, 188); })  // game time globals
H3_REPLACE_INT(821D7568, game_state_set_players_globals, { return Set(ctx, 124); })  // players globals
H3_REPLACE_INT(821F71C8, game_state_set_player_mapping_globals, { return Set(ctx, 216); })  // player mapping globals
H3_REPLACE_INT(82200D68, game_state_set_director_globals, { return Set(ctx, 268); })  // director globals
H3_REPLACE_INT(82200D78, game_state_set_tls_604, { return Set(ctx, 604); })  // not known yet
H3_REPLACE_INT(82202A30, game_state_set_observer_globals, { return Set(ctx, 716); })  // observer globals
H3_REPLACE_INT(82202A40, game_state_set_observer_gamestate_globals, { return Set(ctx, 636); })  // observer gamestate globals
H3_REPLACE_INT(82205E70, game_state_set_tls_376, { return Set(ctx, 376); })  // not known yet
H3_REPLACE_INT(82205E80, game_state_set_game_engine_globals, { return Set(ctx, 100); })  // game engine globals
H3_REPLACE_INT(8220ED00, game_state_set_tls_608, { return Set(ctx, 608); })  // not known yet
H3_REPLACE_INT(82211D50, game_state_set_player_control_globals, { return Set(ctx, 120); })  // player control globals
H3_REPLACE_INT(82211D60, game_state_set_player_control_globals_deterministic, { return Set(ctx, 328); })  // player control globals deterministic
H3_REPLACE_INT(82217640, game_state_set_campaign_meta_game_globals, { return Set(ctx, 196); })  // campaign meta-game globals
H3_REPLACE_INT(82223158, game_state_set_game_allegiance_globals, { return Set(ctx, 276); })  // game allegiance globals
H3_REPLACE_INT(82223D50, game_state_set_player_training_globals, { return Set(ctx, 212); })  // player training globals
H3_REPLACE_INT(822261A8, game_state_set_physics_constants, { return Set(ctx, 228); })  // physics constants
H3_REPLACE_INT(82226898, game_state_set_soft_surface_globals, { return Set(ctx, 644); })  // soft surface globals
H3_REPLACE_INT(82229AE0, game_state_set_breakable_surface_globals, { return Set(ctx, 172); })  // breakable surface breakable_surface_globals
H3_REPLACE_INT(8222D2F8, game_state_set_decal_counts, { return Set(ctx, 424); })  // decal counts
H3_REPLACE_INT(8222E628, game_state_set_decal_messaging_queue, { return Set(ctx, 628); })  // decal messaging queue
H3_REPLACE_INT(82232D00, game_state_set_effect_lightprobes, { return Set(ctx, 592); })  // effect lightprobes
H3_REPLACE_INT(82232D20, game_state_set_effect_messaging_queue, { return Set(ctx, 612); })  // effect messaging queue
H3_REPLACE_INT(8223E3D0, game_state_set_player_effects, { return Set(ctx, 204); })  // player effects
H3_REPLACE_INT(8223F330, game_state_set_cinematic_globals, { return Set(ctx, 184); })  // cinematic globals
H3_REPLACE_INT(8223F340, game_state_set_cinematic_new_globals, { return Set(ctx, 156); })  // cinematic new globals
H3_REPLACE_INT(8223F350, game_state_set_cinematic_light_globals, { return Set(ctx, 704); })  // cinematic light globals
H3_REPLACE_INT(82290ED0, game_state_set_scripted_camera_globals, { return Set(ctx, 140); })  // scripted camera globals
H3_REPLACE_INT(82317478, game_state_set_object_messaging_queue, { return Set(ctx, 632); })  // object messaging queue
H3_REPLACE_INT(82317488, game_state_set_object_globals, { return Set(ctx, 176); })  // object globals
H3_REPLACE_INT(823174B0, game_state_set_object_name_list, { return Set(ctx, 560); })  // object name list
H3_REPLACE_INT(823174C0, game_state_set_object_render_data, { return Set(ctx, 712); })  // OBJ: Render Data
H3_REPLACE_INT(82317648, game_state_set_tls_20, { return Set(ctx, 20); })  // not known yet
H3_REPLACE_INT(82317690, game_state_set_tls_32, { return Set(ctx, 32); })  // not known yet
H3_REPLACE_INT(8232EBB0, game_state_set_object_early_movers, { return Set(ctx, 264); })  // object early movers
H3_REPLACE_INT(8232FE48, game_state_set_object_scripting, { return Set(ctx, 300); })  // object scripting
H3_REPLACE_INT(82333310, game_state_set_tls_44, { return Set(ctx, 44); })  // not known yet
H3_REPLACE_INT(82333370, game_state_set_nondet_light_data, { return Set(ctx, 736); })  // nondet_light_data
H3_REPLACE_INT(82333380, game_state_set_lights_globals, { return Set(ctx, 452); })  // lights globals
H3_REPLACE_INT(824470B0, game_state_set_tls_284, { return Set(ctx, 284); })  // not known yet
H3_REPLACE_INT(824470C0, game_state_set_hue_saturation_control, { return Set(ctx, 540); })  // hue saturation control
H3_REPLACE_INT(8244A490, game_state_set_dof_globals, { return Set(ctx, 356); })  // DOF globals
H3_REPLACE_INT(8244A9D8, game_state_set_interaction_ripples, { return Set(ctx, 480); })  // interaction ripples
H3_REPLACE_INT(8244D1F0, game_state_set_render_texture_globals, { return Set(ctx, 164); })  // render texture globals
H3_REPLACE_INT(8244D620, game_state_set_scripted_exposure_globals, { return Set(ctx, 224); })  // scripted exposure globals
H3_REPLACE_INT(8244DE80, game_state_set_render_game_globals, { return Set(ctx, 660); })  // render game globals
H3_REPLACE_INT(82467070, game_state_set_rasterizer, { return Set(ctx, 468); })  // rasterizer
H3_REPLACE_INT(82468EF0, game_state_set_render_object, { return Set(ctx, 740); })  // render object
H3_REPLACE_INT(82471330, game_state_set_tls_220, { return Set(ctx, 220); })  // not known yet
H3_REPLACE_INT(82471340, game_state_set_tls_348, { return Set(ctx, 348); })  // not known yet
H3_REPLACE_INT(824731D8, game_state_set_fp_weapons, { return Set(ctx, 728); })  // fp weapons
H3_REPLACE_INT(824731E8, game_state_set_fp_orientations, { return Set(ctx, 724); })  // fp orientations
H3_REPLACE_INT(82487820, game_state_set_chud, { return Set(ctx, 248); })  // chud
H3_REPLACE_INT(824F71C8, game_state_set_ai_globals, { return Set(ctx, 112); })  // ai globals

H3_REPLACE_INT(821BA860, game_state_set_havok_gamestate, { return Set(ctx, 624); })  // havok gamestate
H3_REPLACE_INT(821F6B90, game_state_set_random_math, { return Set(ctx, 700); })  // random math
H3_REPLACE_INT(821FAE40, game_state_set_sound_classes, { return Set(ctx, 552); })  // sound classes
H3_REPLACE_INT(821FBEC8, game_state_set_game_sound_globals, { return Set(ctx, 256); })  // game sound globals
H3_REPLACE_INT(821FBED8, game_state_set_game_sound_scripted_impulses, { return Set(ctx, 448); })  // game sound scripted impulses
H3_REPLACE_INT(82217060, game_state_set_rumble, { return Set(ctx, 412); })  // rumble
H3_REPLACE_INT(822263D8, game_state_set_kill_trigger_volume_state, { return Set(ctx, 556); })  // kill trigger volume state
H3_REPLACE_INT(82232D10, game_state_set_effect_counts, { return Set(ctx, 304); })  // effect counts
H3_REPLACE_INT(8223DC08, game_state_set_tls_720, { return Set(ctx, 720); })  // not known yet
H3_REPLACE_INT(8223E278, game_state_set_game_sound_player_effects_globals, { return Set(ctx, 616); })  // game sound player effects globals
H3_REPLACE_INT(82242A40, game_state_set_scenario_interpolator_globals, { return Set(ctx, 364); })  // scenario interpolator globals
H3_REPLACE_INT(822432F0, game_state_set_game_save_globals, { return Set(ctx, 280); })  // game save globals
H3_REPLACE_INT(82247FE0, game_state_set_tls_316, { return Set(ctx, 316); })  // not known yet
H3_REPLACE_INT(8224BA40, game_state_set_hs_runtime_globals, { return Set(ctx, 336); })  // hs runtime globals
H3_REPLACE_INT(823306D0, game_state_set_object_schedule_globals, { return Set(ctx, 432); })  // object schedule globals
H3_REPLACE_INT(82330BC8, game_state_set_object_placement_globals, { return Set(ctx, 656); })  // object placement globals
H3_REPLACE_INT(823362C8, game_state_set_damage_globals, { return Set(ctx, 344); })  // damage globals
H3_REPLACE_INT(82112D48, game_state_set_recycling_volumes, { return Set(ctx, 288); })  // recycling_volumes
H3_REPLACE_INT(824FAC20, game_state_set_ai_player_state_globals, { return Set(ctx, 388); })  // ai player state globals
H3_REPLACE_INT(824FD610, game_state_set_ai_reference_frame, { return Set(ctx, 524); })  // ai_reference_frame
H3_REPLACE_INT(8250D018, game_state_set_task_records, { return Set(ctx, 732); })  // task records
H3_REPLACE_INT(8251E388, game_state_set_vocalization_timers, { return Set(ctx, 600); })  // vocalization timers
H3_REPLACE_INT(82524598, game_state_set_swarm_spawner, { return Set(ctx, 444); })  // swarm_spawner
H3_REPLACE_INT(825245A8, game_state_set_spawner_globals, { return Set(ctx, 640); })  // spawner_globals
