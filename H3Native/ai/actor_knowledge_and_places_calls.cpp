// Larger functions from many places: what an AI character knows and does, collisions with the map, the controllers, light and
// sound of objects, and what is drawn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_tasks = h3::native::motor_tasks;

namespace
{
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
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

    constexpr uint32_t kScenario = 0x827CFF08;   // where the address of the current map's data is
    constexpr uint32_t kBodies = 0x828C425C;     // where the address of the physics' table of bodies is
    constexpr uint32_t kSessions = 0x82808560;   // what the network knows about the current game
    constexpr uint32_t kMinusOne = 0x82032938;
    constexpr uint32_t kSquads = 132;            // slot of the table of squads, 176 bytes each

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }

    // A number of seconds in ticks of the game, rounded
    int32_t Ticks(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4));
        return ppc::Fctiwz(Single(rate * Real(secondsAt) + Real(kHalf)));
    }

    // Writes the direction that is at a right angle to two others ("cross product"). All numbers are read before the first is
    // written, because `to` may be one of the two
    void StoreCross(uint32_t to, uint32_t a, uint32_t b)
    {
        const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
        StoreFloat(to, Single(ay * bz - Single(az * by)));
        StoreFloat(to + 4, Single(az * bx - Single(bz * ax)));
        StoreFloat(to + 8, Single(ax * by - Single(bx * ay)));
    }

    // x * x + y * y + z * z, added in the order of the original: every step is rounded, so the order matters
    double SquaredLength(double x, double y, double z)
    {
        return Single(y * y + Single(x * x + Single(z * z)));
    }

    // Counts up to a largest value and stays there
    uint32_t CountUpTo(uint32_t value, int32_t by, int32_t largest) { return uint32_t(std::min(int32_t(value) + by, largest)); }
}

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_82080618);  // game_can_use_flashlights
PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_820844F0);
PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_82089438);  // latched_value_get_byte
PPC_EXTERN_FUNC(sub_8208B0E8);  // signed_in_user_find
PPC_EXTERN_FUNC(sub_82099EA0);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_8209CE30);  // physics_body_part_get_velocity
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_8209E468);  // breakable_surface_set_get
PPC_EXTERN_FUNC(sub_8209E520);  // structure_bsp_get_breakable_surface_set_count
PPC_EXTERN_FUNC(sub_8209E5D0);
PPC_EXTERN_FUNC(sub_8209F098);  // ray_intersects_sphere
PPC_EXTERN_FUNC(sub_8209F170);
PPC_EXTERN_FUNC(sub_8209F390);
PPC_EXTERN_FUNC(sub_8209F668);  // object_get_collision_model_info
PPC_EXTERN_FUNC(sub_8209F7F8);  // collision_model_test_vector
PPC_EXTERN_FUNC(sub_8209FB10);  // matrix4x3_inverse_transform_point
PPC_EXTERN_FUNC(sub_8209FBF0);  // matrix4x3_inverse_transform_vector
PPC_EXTERN_FUNC(sub_820A1B48);  // object_get_orientation
PPC_EXTERN_FUNC(sub_820A7860);  // game_is_network_client
PPC_EXTERN_FUNC(sub_820A8730);
PPC_EXTERN_FUNC(sub_820A8828);
PPC_EXTERN_FUNC(sub_820A8988);  // object_changed
PPC_EXTERN_FUNC(sub_820A9460);  // ai_iterator_next
PPC_EXTERN_FUNC(sub_820AAE70);  // datum_new
PPC_EXTERN_FUNC(sub_820AC670);  // actor_clump_drop_dead_props
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
PPC_EXTERN_FUNC(sub_820AC818);  // timed_entries_expire
PPC_EXTERN_FUNC(sub_820AC8E0);
PPC_EXTERN_FUNC(sub_820ACE68);
PPC_EXTERN_FUNC(sub_820AE150);
PPC_EXTERN_FUNC(sub_820AE678);  // vector2d_normalize
PPC_EXTERN_FUNC(sub_820B0178);  // objective_task_reference_valid
PPC_EXTERN_FUNC(sub_820B33D8);
PPC_EXTERN_FUNC(sub_820B38F0);  // object_get_attachment_pair
PPC_EXTERN_FUNC(sub_820B4838);  // record_object_is_creature
PPC_EXTERN_FUNC(sub_820B50A0);  // actor_look_request_wins
PPC_EXTERN_FUNC(sub_820B5D30);  // unit_rider_in_seat
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820BA9B8);  // collision_plane_result_build
PPC_EXTERN_FUNC(sub_820BB210);  // vector2d_angle_between
PPC_EXTERN_FUNC(sub_820C1638);  // animation_channel_is_first
PPC_EXTERN_FUNC(sub_820C1DC8);  // object_get_material_type
PPC_EXTERN_FUNC(sub_820D61B0);  // data_iterator_next_with_flags
PPC_EXTERN_FUNC(sub_820D8188);  // object_any_slot_allows
PPC_EXTERN_FUNC(sub_820DB528);  // animation_state_initialize
PPC_EXTERN_FUNC(sub_820DB5A8);  // matrix4x3_to_orientation
PPC_EXTERN_FUNC(sub_820DB610);  // matrix3x3_to_quaternion
PPC_EXTERN_FUNC(sub_820E2C20);  // object_wake
PPC_EXTERN_FUNC(sub_820E2F78);  // object_set_fixed_in_physics
PPC_EXTERN_FUNC(sub_820E3258);
PPC_EXTERN_FUNC(sub_820E34F0);
PPC_EXTERN_FUNC(sub_820E3F98);
PPC_EXTERN_FUNC(sub_820E83C0);  // vector3d_clamp_length
PPC_EXTERN_FUNC(sub_820E8F68);
PPC_EXTERN_FUNC(sub_820EA4F8);  // function_evaluate
PPC_EXTERN_FUNC(sub_820EDF18);  // ceil
PPC_EXTERN_FUNC(sub_820F25A0);  // matrix4x3_inverse
PPC_EXTERN_FUNC(sub_82108098);
PPC_EXTERN_FUNC(sub_82119EA0);  // player_get_representation
PPC_EXTERN_FUNC(sub_8211A000);
PPC_EXTERN_FUNC(sub_8211AAC8);
PPC_EXTERN_FUNC(sub_8211BDE8);  // actor_collect_firing_points
PPC_EXTERN_FUNC(sub_8211C130);
PPC_EXTERN_FUNC(sub_82122200);  // animation_manager_start_named
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_8214CE50);  // device_set_color_write_mask_1
PPC_EXTERN_FUNC(sub_8214CE88);  // device_set_color_write_mask_2
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_8214E9B8);
PPC_EXTERN_FUNC(sub_821538E0);
PPC_EXTERN_FUNC(sub_82163258);
PPC_EXTERN_FUNC(sub_82167948);
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_82167CC8);
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168618);
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_8216D438);
PPC_EXTERN_FUNC(sub_8216DC58);
PPC_EXTERN_FUNC(sub_82179140);
PPC_EXTERN_FUNC(sub_8217A670);  // game_time_get_seconds
PPC_EXTERN_FUNC(sub_8217FD48);
PPC_EXTERN_FUNC(sub_821B1E38);
PPC_EXTERN_FUNC(sub_821B22F8);
PPC_EXTERN_FUNC(sub_821B3A50);
PPC_EXTERN_FUNC(sub_821B3B40);
PPC_EXTERN_FUNC(sub_821E1010);  // saved_film_read_block_header
PPC_EXTERN_FUNC(sub_821EC680);
PPC_EXTERN_FUNC(sub_821EE928);  // session_result_get
PPC_EXTERN_FUNC(sub_821F36D8);
PPC_EXTERN_FUNC(sub_821F56E0);  // map_file_find
PPC_EXTERN_FUNC(sub_821F5F50);  // controller_stick_apply_dead_zone
PPC_EXTERN_FUNC(sub_821FC710);
PPC_EXTERN_FUNC(sub_82211E28);  // game_counts
PPC_EXTERN_FUNC(sub_82223918);  // pair_link_copy
PPC_EXTERN_FUNC(sub_82242A50);
PPC_EXTERN_FUNC(sub_8227E590);
PPC_EXTERN_FUNC(sub_8228E078);  // weapon_animation_state_initialize
PPC_EXTERN_FUNC(sub_8228E1A8);
PPC_EXTERN_FUNC(sub_8228E7A8);  // animation_find
PPC_EXTERN_FUNC(sub_8228E8C0);  // animation_choose
PPC_EXTERN_FUNC(sub_8228EF18);  // animation_state_part_get
PPC_EXTERN_FUNC(sub_8228FF10);  // animation_start_by_name
PPC_EXTERN_FUNC(sub_822AC040);
PPC_EXTERN_FUNC(sub_822FA988);  // animation_channel_set_fraction
PPC_EXTERN_FUNC(sub_82300598);  // script_values_refresh
PPC_EXTERN_FUNC(sub_82300688);  // hud_cached_values_set_source
PPC_EXTERN_FUNC(sub_82318F30);
PPC_EXTERN_FUNC(sub_823195B0);
PPC_EXTERN_FUNC(sub_8231A950);
PPC_EXTERN_FUNC(sub_8231ABC8);
PPC_EXTERN_FUNC(sub_8231AE90);
PPC_EXTERN_FUNC(sub_8231E4D0);
PPC_EXTERN_FUNC(sub_8231F860);
PPC_EXTERN_FUNC(sub_8231FFB8);
PPC_EXTERN_FUNC(sub_823272C8);  // unit_update_held_flags
PPC_EXTERN_FUNC(sub_8232DAE0);
PPC_EXTERN_FUNC(sub_8232DB50);  // unit_fade_restart
PPC_EXTERN_FUNC(sub_8232E920);
PPC_EXTERN_FUNC(sub_82333E30);
PPC_EXTERN_FUNC(sub_8233E620);
PPC_EXTERN_FUNC(sub_82347590);
PPC_EXTERN_FUNC(sub_82347670);
PPC_EXTERN_FUNC(sub_823497F8);  // animation_state_pair_clear_stopped
PPC_EXTERN_FUNC(sub_823508A0);  // unit_sound_stop
PPC_EXTERN_FUNC(sub_8236D600);
PPC_EXTERN_FUNC(sub_8236DAA0);  // basis_from_forward_and_up
PPC_EXTERN_FUNC(sub_8236DC20);  // biped_get_walk_way
PPC_EXTERN_FUNC(sub_82392C60);  // creature_begin_leap
PPC_EXTERN_FUNC(sub_823A9FD8);
PPC_EXTERN_FUNC(sub_823BD140);
PPC_EXTERN_FUNC(sub_823BD380);
PPC_EXTERN_FUNC(sub_823BF3D8);  // simulation_queue_add_update
PPC_EXTERN_FUNC(sub_823C9F90);  // bit_vector16_first_set
PPC_EXTERN_FUNC(sub_823C9FE0);  // bit_vector16_next_set
PPC_EXTERN_FUNC(sub_823D2188);
PPC_EXTERN_FUNC(sub_823D8F98);
PPC_EXTERN_FUNC(sub_823DCDC0);
PPC_EXTERN_FUNC(sub_82448910);
PPC_EXTERN_FUNC(sub_82459200);
PPC_EXTERN_FUNC(sub_82465B08);  // beam_set_constants
PPC_EXTERN_FUNC(sub_82465C48);
PPC_EXTERN_FUNC(sub_82465F48);  // shader_send_function_colors
PPC_EXTERN_FUNC(sub_82474178);
PPC_EXTERN_FUNC(sub_82474C60);
PPC_EXTERN_FUNC(sub_82477980);
PPC_EXTERN_FUNC(sub_82483698);
PPC_EXTERN_FUNC(sub_824F8F38);  // unit_get_controlled
PPC_EXTERN_FUNC(sub_824FAD58);  // user_record_find
PPC_EXTERN_FUNC(sub_824FD748);
PPC_EXTERN_FUNC(sub_825001C8);
PPC_EXTERN_FUNC(sub_82500580);  // actor_set_team
PPC_EXTERN_FUNC(sub_82501138);
PPC_EXTERN_FUNC(sub_82502128);
PPC_EXTERN_FUNC(sub_825044D8);
PPC_EXTERN_FUNC(sub_82514898);
PPC_EXTERN_FUNC(sub_8251AEF8);  // object_variable_get
PPC_EXTERN_FUNC(sub_82524D80);
PPC_EXTERN_FUNC(sub_8254D910);
PPC_EXTERN_FUNC(sub_8254DC60);
PPC_EXTERN_FUNC(sub_825537B8);  // actor_find_prop_of
PPC_EXTERN_FUNC(sub_825543D8);  // actor_clump_update
PPC_EXTERN_FUNC(sub_825544A8);  // actor_clumps_update
PPC_EXTERN_FUNC(sub_82554FE0);  // actor_clump_release
PPC_EXTERN_FUNC(sub_82555AA0);
PPC_EXTERN_FUNC(sub_82556788);
PPC_EXTERN_FUNC(sub_82556C08);
PPC_EXTERN_FUNC(sub_82561BB8);
PPC_EXTERN_FUNC(sub_825621A0);  // actor_path_place_initialize
PPC_EXTERN_FUNC(sub_82564E60);
PPC_EXTERN_FUNC(sub_8256E590);  // squad_spawn_characters_add
PPC_EXTERN_FUNC(sub_82575E38);
PPC_EXTERN_FUNC(sub_825761C8);
PPC_EXTERN_FUNC(sub_82576E08);
PPC_EXTERN_FUNC(sub_82582698);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_8258F280);  // strncmp
PPC_EXTERN_FUNC(sub_825A3DF0);
PPC_EXTERN_FUNC(sub_825A8160);

// Looks through the players' entries of a network game: on which side of the connection the one with this number is, and which
// others belong to the same list.
//   In:  r3 the number to look for; r4 where to put the lowest tick that any of them has reached, or 0; r5 where to put one bit
//        for each player of the entries that were found, or 0
//   Out: r3 the lowest state of the entries, 1 if one of ours is still on its way; 0 without a network game
// (name unconfirmed)
H3_REPLACE_INT(823B4F60, session_views_summary, {
    constexpr uint32_t kState = 424440;     // of the game: 4 to 9 while there is a network game
    constexpr uint32_t kEntrySize = 280;
    const uint32_t wanted = ctx.r3.u32, lowestTo = ctx.r4.u32, playersTo = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t gameAt = frame.Address(0);
    Store32(gameAt, 0);
    // Is there a network game? Notes its address
    const auto HasGame = [&] {
        if (!True(Call(ctx, base, sub_820844F0, gameAt)))
            return false;
        const uint32_t state = Load32(Load32(gameAt) + kState);
        return state >= 4 && state < 10;
    };
    int32_t state = 0, lowest = 0;
    uint32_t all = 0, waiting = 0;  // one bit for each entry
    if (HasGame())
    {
        const uint32_t entries = Load32(gameAt) + 32;
        state = 4;
        lowest = 100;
        // Go through the entries that are in use
        for (uint32_t i = Call(ctx, base, sub_823C9F90, entries); i != kNone; i = Call(ctx, base, sub_823C9FE0, entries, i))
        {
            const uint32_t entry = entries + i * kEntrySize;
            int32_t entryState = int32_t(Load32(entry + 192)), tick = int32_t(Load32(entry + 196));
            if (Load32(entry + 188) != wanted)
            {
                // It speaks of another game: as if it hadn't begun
                entryState = 0;
                tick = 0;
            }
            else if (entryState == 1)
            {
                state = 1;
                lowest = 0;
                waiting |= ShiftBit(i);
                continue;
            }
            if (Load32(entry + 188) != wanted || entryState == 0 || entryState == 2)
            {
                lowest = std::min(lowest, tick);
                all |= ShiftBit(i);
                if (state == 1)
                    continue;
            }
            state = std::min(state, entryState);
        }
    }
    if (lowestTo != 0)
        Store32(lowestTo, uint32_t(lowest));
    if (playersTo != 0)
    {
        // Each entry has up to four players
        uint32_t players = 0;
        const uint32_t which = waiting != 0 ? waiting : all;
        if (HasGame())
        {
            uint32_t entry = Load32(gameAt) + 32;
            for (int32_t left = int32_t(which); left != 0; left >>= 1, entry += kEntrySize)
            {
                if ((left & 1) == 0)
                    continue;
                for (uint32_t i = 300; i <= 312; i += 4)
                    if (Load32(entry + i) != kNone)
                        players |= ShiftBit(Load32(entry + i));
            }
        }
        Store32(playersTo, players);
    }
    return uint32_t(state);
})

// Has the graphics chip move the parts of one beam (a laser, a bolt of lightning): prepares the shader's numbers, and then runs it for as many parts as the
// beam's length needs.
//   In:  r3 the beam {.., +4 its place}; r4 values that were calculated for the last thing that was drawn, to use them again
//   Out: r3 is a leftover, which nobody uses
// A test against the original shows differences in the commands for the graphics chip: numbers that the shader doesn't use are whatever
// was on the stack
// (name unconfirmed)
H3_REPLACE_INT(82464D48, beam_update_on_chip, {
    constexpr uint32_t kBeams = 536, kSystems = 504, kEffects = 404;
    constexpr int32_t kFewestParts = 2, kMostParts = 128;
    constexpr uint32_t kShader = 0x827BF698, kShaderKind = 0x827BF860, kIsMeasured = 0x828C484A;
    const uint32_t beam = ctx.r3.u32, values = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = TlsElement(ctx, kBeams, Load32(beam + 4), 52);
    // How many parts
    ctx.f1.f64 = Single(Real(place + 36) * Real(place + 28));
    Call(ctx, base, sub_820EDF18);
    const uint32_t parts = uint32_t(std::clamp(ppc::Fctiwz(Single(ctx.f1.f64)), kFewestParts, kMostParts));
    // The values that depend on the effect, on the part of the effect, and on this beam: only what changed is calculated again
    const uint32_t effect = TlsElement(ctx, kEffects, Load32(TlsElement(ctx, kSystems, Load32(place + 16), 48) + 8), 44);
    Call(ctx, base, sub_82300688, values, effect);
    const uint32_t system = TlsElement(ctx, kSystems, Load32(place + 16), 48);
    if (Load32(values + 4) != system)
    {
        Store32(values + 4, system);
        Call(ctx, base, sub_82300598, values, 0u);
    }
    if (Load32(values + 8) != place)
    {
        const uint32_t known = Load32(values + 60);
        Store32(values + 8, place);
        Store32(values + 60, known & ~0x60u);
        Call(ctx, base, sub_82300598, values, 96u);
    }
    // Tell the graphics chip, and let it work
    Call(ctx, base, sub_8214D8E0, kShader, Load32(kShader + 4) + 72, Load32(kShaderKind));
    Call(ctx, base, sub_82465B08, beam, kShader);
    Call(ctx, base, sub_82465C48, beam, kShader, values, parts);
    Call(ctx, base, sub_82465F48, beam, kShader);
    // One step for each part
    const uint32_t result = Call(ctx, base, sub_8214E9B8, 0u, 0u, parts);
    return Load8(kIsMeasured) != 0 ? Call(ctx, base, sub_825A3DF0, Load32(kDevice)) : result;
})

// Gives what an AI character has decided (where it moves, where it looks, what it fires) to its body, in the same form as a
// player's controller; or notes it for the vehicle's or the network's side.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82504CD0, actor_send_controls, {
    constexpr uint32_t kDebug = 124, kSize = 124, kPlayerSize = 144;
    constexpr uint32_t kWantsToFire = 0x10000;
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor), data = Data(ctx, Load32(self + 20));
    // A body that a player has isn't the AI's, except for tests
    if (Load32(data + 380) != kNone && Load8(TlsSlot(ctx, kDebug) + 4) == 0)
        return actor;
    GuestFrame frame(ctx, base, 160);
    const uint32_t controls = frame.Address(0);
    // Start with "nothing is pressed", and fill in what the character wants
    Call(ctx, base, sub_820A8730, controls);
    Store32(controls, Load32(self + 2596));
    Store16(controls + 4, Load16(self + 2612));
    const uint32_t buttons = Load32(self + 2616);
    Store32(controls + 16, (Load32(self + 1720) & 2) != 0 ? buttons | kWantsToFire : buttons & ~kWantsToFire);
    Copy(controls + 20, self + 2620, 12);  // where to go
    Copy(controls + 32, self + 2632, 8);
    // Four directions: of the body, the weapon, the eyes, and up
    Copy(controls + 40, self + 2640, 48);
    // It was just made: wake its body and its weapons up
    if (Load8(self + 8) != 0)
    {
        Call(ctx, base, sub_823272C8, Load32(self + 20), 1u);
        Store8(self + 8, 0);
    }
    const uint32_t remote = Load32(data + 368);
    if (remote == kNone)
        return Call(ctx, base, sub_820A8828, Load32(self + 20), controls);
    // Somebody else decides over this body: only note it, if this console takes part in that
    if (Load8(kSessions + 3) != 0)
        return ctx.r3.u32;
    const uint32_t game = Load32(kSessions + 20), role = Load32(game + 8);
    if (role == 0 || role == 4 || role == 6 || role == 8)
        return ctx.r3.u32;
    const uint32_t entry = game + remote * kPlayerSize + 2708;
    if (Load32(entry) == kNone)
        return ctx.r3.u32;
    const uint32_t result = Call(ctx, base, sub_8258E090, entry + 20, controls, kSize);
    Store32(entry + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
    return result;
})

// Finds the way for a character: as long as places can be left out it looks on, and then decides whether it needs a new place on
// its way.
//   In:  r3 what it knows about itself {.., +112 how large it is}; r4 the search {+24 passed on, +30 (short) the result, +32
//        (short) the best place, +43 failed, +48 places of 56 bytes}; r6 a list of circles, 20 bytes each; r10 where it is now;
//        r5 and the others are passed on
//   Out: r3 1 if there is a result
// (name unconfirmed)
H3_REPLACE_INT(82577480, path_find_next_place, {
    constexpr uint32_t kNoPlace = 0xFFFF;
    const uint32_t self = ctx.r3.u32, search = ctx.r4.u32, third = ctx.r5.u32, circles = ctx.r6.u32, fifth = ctx.r8.u32,
                   sixth = ctx.r9.u32, position = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t stack1 = Load32(stack + 84), stack2 = Load8(stack + 103), mayStop = Load8(stack + 111), stack4 = Load8(stack + 119),
                   half = Load16(stack + 94);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    Store8(frame.Address(31), stack4);
    Store8(frame.Address(23), mayStop);
    Store8(frame.Address(15), stack2);
    Store16(frame.Address(6), half);
    // Search step by step
    if (True(Call(ctx, base, sub_825761C8, search, circles, third, circles, fifth, sixth, position, stack1)))
        while (True(Call(ctx, base, sub_82576E08, search, mayStop)))
        {
        }
    const auto Result = [&] { return Load16(search + 30) != kNoPlace ? 1u : 0u; };
    // It found the goal
    if (Load16(search + 30) != kNoPlace)
    {
        Store8(search + 43, 1);
        return Result();
    }
    // Otherwise the best place so far will do
    const uint32_t best = Load16(search + 32);
    if (best == kNoPlace)
        return Result();
    if (mayStop == 0)
    {
        Store16(search + 30, best);
        return Result();
    }
    // The place: {+0 where, .., +16 a direction, .., +24 how far along it, .., +30 (short) its circle}
    const uint32_t place = search + uint32_t(int16_t(best)) * 56 + 48;
    const double size = Real(self + 112);
    bool isNeeded = size > Real(kZero) && Real(place + 24) < size;
    if (!isNeeded && Load16(place + 30) == kNoPlace)
        isNeeded = true;
    if (!isNeeded)
    {
        // Is it more than half inside of the circle?
        const uint32_t circle = circles + uint32_t(Short(place + 30)) * 20 + 12;
        const double radius = Real(circle + 16), x = Single(Real(position) - Real(circle + 8)), y = Single(Real(position + 4) - Real(circle + 12));
        if (Real(place + 24) < radius)
        {
            const double inside = Single(radius - Single(std::sqrt(Single(x * x + Single(y * y)))));
            isNeeded = inside < Single(radius * Real(kHalf));
        }
    }
    if (!isNeeded)
        return Result();
    // Go along the direction of the best place, and add the end as a new one
    const double distance = Real(place + 24);
    const uint32_t end = frame.Address(32);
    StoreFloat(end, Single(Real(place + 16) * distance + Real(place)));
    StoreFloat(end + 4, Single(Real(place + 20) * distance + Real(place + 4)));
    Store32(end + 8, Load32(place + 8));
    Store16(frame.Address(6), best);
    ctx.f1.f64 = distance;
    Store16(search + 30, Call(ctx, base, sub_82575E38, search, end, Load32(search + 24), kNone, 0u, 0u, kNone));
    return Result();
})

// Describes how a way must be that an AI character can go: how much room it needs, whether it may jump, and where the way begins.
//   In:  r3 actor; r4 where to put it (76 bytes)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820CD3D8, actor_get_path_settings, {
    constexpr uint32_t kDefaultFacing = 0x8272FAFC, kSlowly = 0x82024264;
    const uint32_t actor = ctx.r3.u32, to = ctx.r4.u32, self = Actor(ctx, actor);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t movement = Call(ctx, base, sub_820AE150, Load32(self + 92));
    double radius = Real(movement + 4), jumping = Real(kZero);
    uint32_t mover = Load32(self + 20);  // the body, or what it sits in
    const auto IsCreature = [&] { return True(Call(ctx, base, sub_820B4838, self)); };
    if (Load8(self + 899) != 0 || IsCreature())
    {
        if (!IsCreature())
            mover = Load32(self + 904);
        // A vehicle may need more room
        const uint32_t vehicle = Call(ctx, base, sub_820B6668, actor, Load32(Data(ctx, mover)));
        if (vehicle != 0 && Real(vehicle + 36) > Real(kZero))
            radius = Real(vehicle + 36);
    }
    // It can jump. How much that counts for the way depends on how alert it is (5 or 1)
    if (Short(movement + 26) < 7)
        jumping = Real(Short(self + 770) < 3 ? kSlowly : kOne);
    // Fill in the description
    Call(ctx, base, sub_8258E5C0, to, 0u, 76u);
    StoreFloat(to, radius);
    Store32(to + 4, mover);
    StoreFloat(to + 64, jumping);
    Store8(to + 69, Load8(self + 1436));
    Store32(to + 8, kNone);
    if (Load8(self + 825) != 0)
    {
        // From where it is
        Store8(to + 68, 1);
        Copy(to + 12, self + 856, 12);
        Store32(to + 24, kNone);
        Store32(to + 28, Load32(kDefaultFacing));
    }
    else
    {
        // From the place on the ground that was found for it
        Call(ctx, base, sub_820B33D8, actor);
        Store8(to + 68, 1);
        Copy(to + 12, self + 920, 16);
        Store16(to + 28, Load16(self + 936));
        Store16(to + 30, Load16(self + 938));
    }
    const uint32_t isCreature = Call(ctx, base, sub_820B4838, self);
    Store8(to + 73, isCreature);
    Store8(to + 74, Load32(self + 904) != kNone ? 1 : 0);
    return isCreature;
})

// Changes how a player looks to the others, by the rules of a multiplayer game (its "appearance traits"): takes those that are valid, and makes the
// body as hard to see as they say.
//   In:  r3 player; r4 four bytes {active camouflage, waypoint, aura, color}, 0 = leave it as it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82267708, player_set_appearance_traits, {
    constexpr uint32_t kPlayerChanged = 16, kCamouflageChanged = 0x8000000, kIsClient = 4;
    constexpr uint32_t kThird = 0x8205888C, kTwoThirds = 0x82058890, kSeconds = 0x8202A1A4;
    constexpr uint32_t kLargest[4] = { 4, 3, 4, 13 };
    const uint32_t player = ctx.r3.u32, settings = ctx.r4.u32, self = TlsElement(ctx, kPlayers, player, 880);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    bool isChanged = false;
    bool newCamouflage = false;
    // Take what is different and allowed
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t value = Load8(settings + i);
        if (value == Load8(self + 740 + i))
            continue;
        if (value != 0 && value <= kLargest[i])
            Store8(self + 740 + i, value);
        isChanged = true;
        if (i == 0)
            newCamouflage = Load8(TlsSlot(ctx, kGame) + 20) != kIsClient;
    }
    // Tell the other consoles
    if (isChanged)
        Call(ctx, base, sub_823A9FD8, uint32_t(int32_t(int16_t(player))), kPlayerChanged);
    const uint32_t body = Load32(self + 40);
    if (!newCamouflage || body == kNone)
        return ctx.r3.u32;
    // How invisible it is now: a third (2), two thirds (3) or completely (4). 0 and 1 end it
    const uint32_t kind = Load8(settings);
    StoreFloat(Data(ctx, body) + 860, Real(kind == 2 ? kThird : kind == 3 ? kTwoThirds : kOne));
    Call(ctx, base, sub_820A8988, body, kCamouflageChanged);
    ctx.f1.f64 = Real(kSeconds);
    // It takes four seconds to become visible, or to vanish
    if (kind < 2 || kind > 4)
        return Call(ctx, base, sub_8232DB50, Load32(self + 40));
    ctx.r5.u64 = 0;
    return Call(ctx, base, sub_8232DAE0, Load32(self + 40));
})

// Moves a creature by the physics in this tick, and notes whether it is in the air: only when it has left the ground (or has landed) for a while does
// that change, so that small bumps don't count.
//   In:  r3 the creature
//   Out: r3 always -1: it goes on with what it does
// (name unconfirmed)
H3_REPLACE_INT(82392D50, motor_creature_ground_choose_next, {
    constexpr uint32_t kInAir = 0x20, kMostTicks = 254;
    constexpr uint32_t kSeconds = 0x8202B10C, kSlowFactor = 0x820242D8;  // 0.15 s, or twice that
    const uint32_t creature = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t state = frame.Address(0), data = Data(ctx, creature);
    const uint32_t hasMoved = Call(ctx, base, sub_82108098, creature, state);
    if (Load32(data + 160) == kNone)
        return kNone;  // no body
    const uint32_t definition = TagData(Load32(data)), own = data + uint32_t(Short(data + 358)), bits = data + 364;
    const uint32_t hasLeapt = Call(ctx, base, sub_82392C60, creature);
    if (!True(hasMoved))
        return kNone;
    const bool isOffGround = (Load32(state + 4) & 1) != 0;
    // Were it that many ticks long enough?
    const auto IsLongEnough = [&](uint32_t ticks) {
        const double needed = Single(Real((Load32(definition + 272) >> 3 & 1) != 0 ? kSlowFactor : kOne) * Real(kSeconds));
        return Single(Real(TlsSlot(ctx, kGameTime) + 8) * Float(ticks)) > needed;
    };
    // In the air: back on the ground after a while. On the ground: a leap counts at once, everything else after a while
    if ((Load16(bits) & kInAir) != 0)
    {
        if (!isOffGround && IsLongEnough(Load8(own + 9)))
            Store16(bits, Load16(bits) & ~kInAir);
    }
    else if (True(hasLeapt))
        Store16(bits, Load16(bits) | kInAir);
    else if (!isOffGround)
        Store8(own + 10, 0);
    else
    {
        const uint32_t ticks = CountUpTo(Load8(own + 10), 1, kMostTicks);
        Store8(own + 10, ticks);
        if (IsLongEnough(ticks))
            Store16(bits, Load16(bits) | kInAir);
    }
    // Count how long it has been in the air
    if ((Load16(bits) & kInAir) != 0)
    {
        Store8(own + 9, CountUpTo(Load8(own + 9), 1, kMostTicks));
        Store8(own + 10, 0);
    }
    else
        Store8(own + 9, 0);
    return kNone;
})

// Something flies towards an AI character, or lies near it (a grenade, a vehicle that drives by): it looks there, and shouts if
// that belongs to an enemy or to its target.
//   In:  r3 actor; r4 what it knows about the other thing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82562B10, actor_look_at_danger, {
    constexpr uint32_t kVehicle = 3, kLookAtDanger = 3, kMoreDistance = 0x82022850;
    constexpr uint32_t kLivingTypes = 4099;  // bits of the types of object that can be somebody's
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, known = TlsElement(ctx, kProps, prop, 60), self = Actor(ctx, actor);
    const uint32_t entry = ObjectEntry(ctx, Load32(known + 16)), data = Load32(entry + 12), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // From how far is it dangerous?
    double distance;
    if (Load8(entry + 3) == kVehicle)
    {
        distance = Real(definition + 440);
        if (Load32(definition + 500) != 0
            && !True(Call(ctx, base, sub_8209C9F8, uint32_t(Short(self + 32)), uint32_t(Byte(Data(ctx, Load32(known + 16)) + 200)))))
            return ctx.r3.u32;  // of a friend
    }
    else
        distance = Real(definition + 264);
    if (!(distance > Real(kZero)) || !(Real(known + 52) < Single(distance + Real(kMoreDistance))))
        return ctx.r3.u32;
    ctx.f1.f64 = Real(known + 52);
    ctx.r6.u64 = kLookAtDanger;
    if (!True(Call(ctx, base, sub_820B50A0, actor, Load32(known + 16))))
        return ctx.r3.u32;  // something else is more important
    // Look at it from now on
    const uint32_t look = self + 1220;
    Call(ctx, base, sub_8258E5C0, look, 0u, 88u);
    Store16(look, kLookAtDanger);
    Store16(look + 2, 0);
    Store32(look + 8, Load32(known + 16));
    Store32(look + 16, prop);
    StoreFloat(look + 20, distance);
    // Whose is it?
    uint32_t owner = kNone;
    if (const uint32_t user = Load32(data + 196); user != kNone)
        if (const uint32_t userData = Call(ctx, base, sub_820AC748, user, kNone);
            userData != 0 && (ShiftBit(uint32_t(Byte(userData + 154))) & kLivingTypes) != 0)
        {
            owner = user;
            if (Load32(self + 20) != kNone && owner == Load32(self + 20))
                Store16(look + 2, 2);  // its own
            else if (!True(Call(ctx, base, sub_8209C9F8, uint32_t(Short(self + 32)), Load32(userData + 376))))
                Store16(look + 2, 1);  // a friend's
        }
    // And say something about it
    Store32(look + 12, owner);
    return Call(ctx, base, sub_82514898, actor, Load32(known + 16));
})

// Measures how good the connection is while this console is the host of a network game: begins with the game, and works out the result when it is over.
// The last eight results are kept.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820903A8, network_quality_measure_update, {
    constexpr uint32_t kState = 0x8280A2C0;  // {+0 allowed, .., +4 what counts the packets, .., +16 ready, +17 runs, +18 was stopped, .., +20 since}
    constexpr uint32_t kClock = 0x828C447C;  // {+0 a fixed time is used, +4 that}
    constexpr uint32_t kIsReady = 63520, kLastTime = 138772;
    constexpr uint32_t kHost = 5;  // which kind of game: over the network, and this console decides
    GuestFrame frame(ctx, base, 16);
    bool mustRun = false;
    if (Load8(kState + 16) != 0 && True(Call(ctx, base, sub_82080618)) && Load8(TlsSlot(ctx, kGame) + 20) == kHost)
        mustRun = !True(Call(ctx, base, sub_820807A0));  // not while a film is shown
    // Is it a real game, or the main menu (3)? Without a game it stays as it was
    const uint32_t game = TlsSlot(ctx, kGame), wasStopped = Load8(kState + 18);
    const bool hasGame = game != 0 && Load8(game + kIsReady) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    const bool isStopped = hasGame ? Load32(game + 16) != 3 : wasStopped != 0;
    const uint32_t counters = Load32(kState + 4);
    if (isStopped != (wasStopped != 0))
    {
        Store8(kState + 18, isStopped ? 1 : 0);
        Store32(counters + kLastTime, kNone);
    }
    // Begin or end, if that is different from how it is now
    const bool runs = Load8(kState + 17) != 0;
    if (!mustRun)
        return runs ? Call(ctx, base, sub_823DCDC0, counters) : counters;
    if (runs || Load8(kState) == 0)
        return counters;
    Call(ctx, base, sub_823D8F98, counters);
    Store8(kState + 17, 1);
    const uint32_t now = Load8(kClock) != 0 ? Load32(kClock + 4) : Call(ctx, base, sub_82080608);
    Store32(kState + 20, now);
    return now;
})

// Tests whether a line hits one piece of the map that was placed there as a copy ("instanced geometry").
//   In:  r3 {+0 number of the part of the map, +4 its data, +8 the pieces' shapes, .., +16 what is switched off}; r4 which piece;
//        r5 what to look for, in bits; r6 passed on; r7, r8 where the line begins, and how far it goes; r9 the hit
//   Out: r3 1 if it was hit
// (name unconfirmed)
H3_REPLACE_INT(820B0D20, collision_test_instance_piece, {
    constexpr uint32_t kDefaultMaterial = 0x827832DC, kHitsInstance = 3;
    const uint32_t map = ctx.r3.u32, which = ctx.r4.u32, wanted = ctx.r5.u32, bits = ctx.r6.u32, from = ctx.r7.u32, way = ctx.r8.u32,
                   hit = ctx.r9.u32;
    const uint32_t piece = Load32(Load32(map + 4) + 436) + which * 120;
    const uint32_t shape = Load32(Load32(map + 8) + 16) + uint32_t(Short(piece + 52)) * 184;
    // Pieces that are only seen can't be hit; others only by some lines
    const uint32_t pieceBits = Load16(piece + 54);
    if ((pieceBits & 2) != 0 || ((wanted >> 10 & 1) != 0 && (pieceBits & 4) != 0) || int32_t(Load32(shape + 80)) <= 0)
        return 0;
    if (const uint32_t off = Load32(map + 16); (wanted >> 6 & 1) != 0 && off != 0)
        if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(off + 84)) || Load16(Load32(off + 88) + which * 4) == 0xFFFF)
            return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1216);
    const uint32_t ownFrom = frame.Address(16), ownWay = frame.Address(32), found = frame.Address(48);
    // First the sphere around it: that is quick
    ctx.f1.f64 = Real(piece + 76);
    if (!True(Call(ctx, base, sub_8209F098, from, way, piece + 64)))
        return 0;
    // The line as seen from the piece
    Call(ctx, base, sub_8209FB10, piece, from, ownFrom);
    Call(ctx, base, sub_8209FBF0, piece, way, ownWay);
    // Some lines use a simpler shape, if there is one
    uint32_t surfaces = shape + 20;
    if ((wanted >> 4 & 1) != 0 && Load32(shape + 116) != 0)
        surfaces = Load32(shape + 120);
    const uint32_t part = Load32(map);
    const uint32_t broken = Call(ctx, base, sub_8209E468, part, which);  // panes of glass that are gone
    const uint32_t panes = uint32_t(int32_t(int16_t(Call(ctx, base, sub_8209E520, part, which))));
    // Only what is closer than the last hit counts
    ctx.f1.f64 = Real(hit + 4);
    Store32(frame.Address(4), found);
    if (!True(Call(ctx, base, sub_8209E5D0, bits, surfaces, 0u, panes, broken, ownFrom, ownWay)))
        return 0;
    // Describe the hit
    const int32_t material = Short(found + 22);
    Store32(hit + 28, surfaces);
    Store32(hit, kHitsInstance);
    const uint32_t name = material == -1 ? kDefaultMaterial : Load32(Load32(map + 4) + 40) + uint32_t(material) * 24 + 16;
    Store16(hit + 32, Load16(name));
    Store32(hit + 52, kNone);
    Store32(hit + 56, which);
    Store32(hit + 60, kNone);
    Store32(hit + 72, Load32(map));
    Call(ctx, base, sub_820BA9B8, hit, found, piece);
    return 1;
})

// Works out how a character walks as seen from its body: forwards, backwards or sideways. Then turns the body so that this fits, and changes the speed
// that is wanted (which is counted from the body) to match.
//   In:  r3 the character; r4 (byte) 1 if up and down count, too; r5 (short) in which way it walked before (0 forwards, 1 backwards, 2 and 3
//        sideways), which is changed; r6 the same for the direction in the world; r7 where to put 1 if it changed between along and across
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820E6440, biped_update_walk_side, {
    constexpr uint32_t kOpposites = 0x82029354;  // for each of the four ways, the opposite one
    constexpr uint32_t kAlmostSame = 0x8202215C;
    const uint32_t character = ctx.r3.u32, useUp = ctx.r4.u32, sideAt = ctx.r5.u32, direction = ctx.r6.u32, turnedTo = ctx.r7.u32;
    const uint32_t data = Data(ctx, character), speed = data + 496;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t newSide = frame.Address(0), way = frame.Address(8), faces = frame.Address(24), aims = frame.Address(48);
    Store8(turnedTo, 0);
    Store16(newSide, Load16(sideAt));
    // Which way does it want to go, and where does it aim?
    Call(ctx, base, sub_8236DC20, character, useUp, faces, aims, way);
    uint32_t side;
    if (!(ppc::Abs(Real(speed)) > Real(kZero)) && !(ppc::Abs(Real(speed + 4)) > Real(kZero)) && !(ppc::Abs(Real(speed + 8)) > Real(kZero)))
        side = kNone;  // it stands still
    else if ((Load32(data + 392) & 0x10000) == 0)
        side = 0;
    else
    {
        // Choose, turn the body, and count the speed from there: so far forwards, and so far to the left
        const uint32_t state = data + 400;
        Call(ctx, base, sub_8236D600, character, way, aims, faces, useUp, state, newSide);
        Call(ctx, base, sub_8236DAA0, state, data + 96, True(useUp) ? data + 108 : 0u, aims);
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        const double sideways = Single(z * Real(aims + 8) + Single(y * Real(aims + 4) + Single(Real(aims) * x)));
        const double forwards = Single(Real(aims + 12) * x + Single(Real(aims + 16) * y + Single(Real(aims + 20) * z)));
        StoreFloat(speed + 8, Real(kZero));
        StoreFloat(speed, sideways);
        StoreFloat(speed + 4, forwards);
        ctx.f1.f64 = Real(kOne);
        Call(ctx, base, sub_820E83C0, speed);  // no longer than 1
        side = Load16(newSide);
        if (Load32(data + 380) == kNone && !True(Call(ctx, base, sub_820D8188, character, 0u)))
        {
            // An AI character that goes on in nearly the same direction, but changes from walking forwards or backwards to sideways: tell that
            const double same = Single(Real(direction) * x + Single(Real(direction + 4) * y + Single(Real(direction + 8) * z)));
            const int32_t before = Short(sideAt), now = int16_t(side);
            if (same > Real(kAlmostSame) && before != -1 && before != now && before != Short(kOpposites + uint32_t(now) * 2))
                Store8(turnedTo, 1);
        }
    }
    Copy(direction, way, 12);
    Store16(sideAt, side);
    return ctx.r3.u32;
})

// Collects the places from which an AI character could fight: its own one that a script has set, the ones of its orders, and the
// ones of its squad.
//   In:  r3 actor; r4 the list (up to 512 of 136 bytes); r6 the state of the search, or 0
//   Out: r3 how many
// (name unconfirmed)
H3_REPLACE_INT(8211BBC8, actor_find_firing_places, {
    constexpr uint32_t kScriptPlace = 0x8272D278, kMost = 512;
    const uint32_t actor = ctx.r3.u32, list = ctx.r4.u32, search = ctx.r6.u32, self = Actor(ctx, actor);
    GuestFrame frame(ctx, base, 80);
    const uint32_t countAt = frame.Address(0);
    uint32_t count = 0;
    Store16(countAt, 0);
    // The place where it is now
    if (search != 0 && Load8(search + 1938) != 0 && True(Call(ctx, base, sub_825621A0, actor, Load32(kScriptPlace), list, search)))
    {
        Store8(list + 98, Short(self + 1448) == 3 ? 1 : 0);
        Store8(list + 99, Load8(self + 1445));
        const int32_t kind = Short(search + 2012);
        Store8(list + 100, kind == 2 || kind == 3 ? 1 : 0);
        count = 1;
        Store16(countAt, count);
    }
    // The places of a squad
    const auto AddSquadPlaces = [&] {
        Call(ctx, base, sub_82561BB8, actor, list, countAt, kMost, search);
        return uint32_t(Load16(countAt));
    };
    bool addSquad = false;
    // Has it been told which places to use? Then only those count
    if (Load32(self + 1452) != kNone)
    {
        if (Load32(self + 1360) != kNone)
            return AddSquadPlaces();
        addSquad = search == 0 || Load8(search + 22) == 0;
    }
    // The places of its orders
    if (const uint32_t orders = Load32(self + 48); orders != kNone)
    {
        Call(ctx, base, sub_8211BDE8, actor, orders, list, countAt, kMost, search);
        count = Load16(countAt);
    }
    if (!addSquad)
        return count;
    // If its orders name an area that has places of its own, those are enough
    if (search != 0 && Load16(search) == 4 && Load32(self + 48) != kNone && int16_t(count) > 0)
    {
        const uint32_t squad = TlsElement(ctx, kSquads, Load32(self + 48), 176);
        if (True(Call(ctx, base, sub_820B0178, squad)))
        {
            const uint32_t objective = Load32(Load32(kScenario) + 1824) + uint32_t(Short(squad + 96)) * 20;
            const uint32_t task = Load32(objective + 12) + uint32_t(Short(squad + 98)) * 204;
            if (Load16(task + 8) != 0 && Load32(squad + 132) != kNone && Load8(self + 34) == 0)
                return count;
        }
    }
    return AddSquadPlaces();
})

// Puts an object somewhere else at once.
//   In:  r3 object; r4 where, or 0 = as it was; r5, r6 its forward and up direction, or 0; r7 where to put it into the map, or 0;
//        r8 (byte) 1 to update what is attached to it; r9 (byte) 1 to tell the physics, with r10 (byte); on the stack: (byte) 1 if
//        the map must not be changed
//   Out: r3 0 if the place was refused because it is outside of the world
// (name unconfirmed)
H3_REPLACE_INT(82318860, object_set_place, {
    constexpr uint32_t kSmallest = 0x820330B4, kLargestPlace = 0x8203364C;  // the world goes from -32768 to 32768
    constexpr uint32_t kPlaceChanged = 2, kDirectionChanged = 4;
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, updateAttached = ctx.r8.u32,
                   tellPhysics = ctx.r9.u32, physicsBits = ctx.r10.u32, leaveMap = Load8(ctx.r1.u32 + 87);
    uint32_t mapPlace = ctx.r7.u32;
    const uint32_t data = Data(ctx, object);
    const bool isInMap = (Load32(data + 4) >> 8 & 1) != 0 && leaveMap == 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    if (isInMap)
        Call(ctx, base, sub_8231ABC8, object, 0u);  // take it out as long as it is moved
    uint32_t isAllowed = 1;
    if (place != 0)
    {
        // What is attached to another object has a place relative to that, which may be anything
        if (Load32(data + 16) == kNone)
            for (uint32_t i = 0; i < 12; i += 4)
                if (Real(place + i) < Real(kSmallest) || Real(place + i) > Real(kLargestPlace))
                    isAllowed = 0;
        if (isAllowed != 0)
        {
            Copy(data + 84, place, 12);
            Call(ctx, base, sub_820A8988, object, kPlaceChanged);
        }
    }
    // How it is turned
    if (forward != 0)
    {
        Copy(data + 96, forward, 12);
        Copy(data + 108, up, 12);
        Call(ctx, base, sub_820A8988, object, kDirectionChanged);
    }
    // Its body in the physics, and everything that hangs on it, must follow
    if (True(tellPhysics))
        Call(ctx, base, sub_820E34F0, object, place == 0 ? 1u : 0u, physicsBits, 0u);
    if (True(updateAttached))
        Call(ctx, base, sub_820E3258, object);
    if (isInMap)
    {
        // Back into the map. The physics may know better where that is
        const uint32_t found = frame.Address(0);
        if (True(physicsBits) && mapPlace == 0 && True(Call(ctx, base, sub_8231FFB8, object, found)))
            mapPlace = found;
        Call(ctx, base, sub_8231A950, object, 0u, mapPlace);
        if ((Load32(data + 4) >> 9 & 1) != 0)
            Call(ctx, base, sub_820E3F98, object);
    }
    return isAllowed;
})

// Lets a vehicle do tricks on its back wheels: when its driver moves the stick, the vehicle is pushed down a little first, and then upwards. The flag
// for that is called "enable wheelie-popping hack" in the tag.
//   In:  r3 the vehicle
//   Out: r3 1 if it was pushed
// (name unconfirmed)
H3_REPLACE_INT(8238F7C0, vehicle_pop_wheelie, {
    constexpr uint32_t kDeadZone = 0x8273A1C4;                        // -0.0001
    constexpr uint32_t kDownFactor = 0x8202A248, kUpFactor = 0x82032900;  // 35, 20
    constexpr uint32_t kMost = 0x820242D4;                            // 3; the least is -1
    constexpr uint32_t kCalmDown = 0x820265BC, kCalmDownFast = 0x82033BC0;  // 0.9, 0.25
    const uint32_t vehicle = ctx.r3.u32, data = Data(ctx, vehicle), pushAt = data + 1892;
    if ((Load32(TagData(Load32(data)) + 780) >> 12 & 1) == 0 || Load32(data + 160) == kNone)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // How fast the driver's stick has moved
    double change = Real(kZero);
    if (const uint32_t driver = Load32(data + 664); driver != kNone)
    {
        const double before = Real(data + 1888), now = Real(Data(ctx, driver) + 528);
        StoreFloat(data + 1888, now);
        change = ppc::Neg(Single(Single(now - before) * Real(TlsSlot(ctx, kGameTime) + 8)));
    }
    // Adds to the push, which stays between -1 and 3
    const auto Add = [&](uint32_t factor) {
        const double push = Single(change * Real(factor) + Real(pushAt));
        StoreFloat(pushAt, push);
        const double least = Real(kMinusOne), most = Real(kMost);
        StoreFloat(pushAt, !(push > least) ? least : !(push < most) ? most : push);
    };
    // Down first, and upwards only after that. When the stick rests, the push fades away
    if (Load8(data + 1099) != 0)
        StoreFloat(pushAt, Single(Real(pushAt) * Real(kCalmDownFast)));
    else if (change > Real(kAlmostNothing))
    {
        if (Real(pushAt) < Real(kDeadZone))
            Add(kDownFactor);
    }
    else if (change < Real(kDeadZone))
        Add(kUpFactor);
    else
        StoreFloat(pushAt, Single(Real(pushAt) * Real(kCalmDown)));
    const double push = Real(pushAt);
    if (ppc::Abs(push) < Real(kAlmostNothing))
        return 0;
    // Add it to the body's speed, along its own up direction
    const uint32_t body = Element(Load32(kBodies), Load32(data + 160), 144), speed = frame.Address(0);
    if (int32_t(Load32(body + 36)) <= 0)
        return 1;
    Call(ctx, base, sub_8209CE30, body, 0u, speed);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speed + i, Single(push * Real(data + 108 + i) + Real(speed + i)));
    Call(ctx, base, sub_820E8F68, body, 0u, speed);
    return 1;
})

// Gets everything ready to add up the light: puts what was drawn about the surfaces (their colors, their directions) back into
// the graphics chip's own small memory, where the chip needs it, and then begins with the pictures in which all light is added up.
//   In:  r3 the settings {.., +668, +672 how bright}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244CE98, render_begin_light_pass, {
    constexpr uint32_t kShader = shaders::kRestoreLdrHdrDepth, kAllColors = 15;
    constexpr uint32_t kBlendOn = 0x8281DAB8, kAlwaysCorrect = 0x8273762C, kCorrect = 0x828C4344, kUsualCurve = 0x8273A170;
    constexpr uint32_t kPictures[3] = { surfaces::kAccumLDR, surfaces::kAccumHDR, surfaces::kDepthStencilFill };  // which ones are read: the same three that are drawn into
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    if (True(Call(ctx, base, sub_8216D438, kShader, vertex_types::kScreen, 0u, entry_points::kDefault)))
    {
        // Where to draw: into three pictures at the same time
        Call(ctx, base, sub_8214C8A8, 0u, surfaces::kDepthStencilFill);
        Call(ctx, base, sub_8214C8A8, 1u, surfaces::kAccumLDR);
        Call(ctx, base, sub_8214C8A8, 2u, surfaces::kAccumHDR);
        Call(ctx, base, sub_8214C8A8, 3u, surfaces::kNone);
        Call(ctx, base, sub_82168618, surfaces::kNone);
        // All four colors of each, without mixing with what is there
        Call(ctx, base, sub_8214CE18, Load32(kDevice), kAllColors);
        Call(ctx, base, sub_8214CE50, Load32(kDevice), kAllColors);
        Call(ctx, base, sub_8214CE88, Load32(kDevice), kAllColors);
        if (Load32(kBlendOn) != 0)
        {
            Store32(kBlendOn, 0);
            Call(ctx, base, sub_82168B98, Load32(kDevice), 0u);
        }
        Call(ctx, base, sub_8216DC58);
        Call(ctx, base, sub_82168258, 2u);
        // What to read
        for (uint32_t i = 0; i < 3; ++i)
        {
            Call(ctx, base, sub_8217FD48, i, kPictures[i]);
            Call(ctx, base, sub_82167BE0, i, 1u, 1u, 1u);
            Call(ctx, base, sub_82167CC8, i, 1u);
        }
        // Draw over the whole picture
        Call(ctx, base, sub_82459200);
        // And back to one picture
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t nothing = frame.Address(i * 4);
            Store32(nothing, kNone);
            Call(ctx, base, sub_82167948, i, nothing);
        }
        for (uint32_t i = 0; i < 4; ++i)
            Call(ctx, base, sub_8214C8A8, i, surfaces::kNone);
        Call(ctx, base, sub_82168618, surfaces::kDepthStencilMultisample);
        Call(ctx, base, sub_825A8160, Load32(kDevice), 1u);
    }
    Call(ctx, base, sub_82448910);
    // Begin with the light
    ctx.f1.f64 = Real(settings + 668);
    ctx.f2.f64 = Real(settings + 672);
    ctx.f3.f64 = Real(kUsualCurve);
    ctx.r5.u64 = Load8(kAlwaysCorrect) != 0 || Load8(kCorrect) != 0 ? 1 : 0;
    ctx.r7.u64 = 0;
    Call(ctx, base, sub_82179140);
    return Call(ctx, base, sub_82168258, 0u);
})

// Somebody was hurt: the one who did it is remembered, enemies count how much they annoy each other, and the AI is told.
//   In:  r3 who was hurt; r4 the object that did it; r5 (short) the kind of damage; r6, r8 passed on; f1 how much; r9 (byte) 1 if the
//        AI must not notice
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824F9DC0, ai_note_damage, {
    constexpr uint32_t kAi = 112, kCollision = 9, kFall = 1, kMoreAnger = 0x8203385C;
    constexpr uint32_t kIsPart = 1u << 26;  // in an object's bits
    const uint32_t victim = ctx.r3.u32, causer = ctx.r4.u32, kind = ctx.r5.u32, sixth = ctx.r6.u32, eighth = ctx.r8.u32, isSecret = ctx.r9.u32;
    const double amount = ctx.f1.f64;
    if (Load8(TlsSlot(ctx, kAi) + 1) == 0 || amount < Real(kZero))
        return victim;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // Who was it? For a thing: the one who controls it
    const uint32_t attacker = Call(ctx, base, sub_824F8F38, causer, int16_t(kind) != kCollision ? 1u : 0u);
    const uint32_t attackerData = attacker == kNone ? 0 : Data(ctx, attacker), data = Data(ctx, victim);
    if (attackerData != 0)
    {
        // An AI character did it: it cares more about this one from now on
        if (const uint32_t actor = Load32(attackerData + 364); actor != kNone)
            if (const uint32_t prop = Call(ctx, base, sub_825537B8, actor, victim); prop != kNone)
                if (const uint32_t tracking = Load32(TlsElement(ctx, kProps, prop, 60) + 20); tracking != kNone)
                    if (const uint32_t anger = TlsElement(ctx, kTrackings, tracking, 256); anger != 0)
                        StoreFloat(anger + 180, Single(Real(anger + 180) + Real(kMoreAnger)));
        // A player who hurts an enemy: remember when that was, and which vehicle or thing it was
        if (Load32(attackerData + 380) != kNone && Load16(data + 582) != 0xFFFF
            && !True(Call(ctx, base, sub_8209C9F8, Load32(attackerData + 376), Load32(data + 376))))
        {
            if (const uint32_t record = Call(ctx, base, sub_824FAD58, Load32(attackerData + 380)); record != 0)
            {
                Store32(record + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
                uint32_t carrier = Load32(data + 16);
                while (carrier != kNone && (Load32(Data(ctx, carrier) + 4) & kIsPart) != 0)
                    carrier = Load32(Data(ctx, carrier) + 16);
                Store32(record + 20, carrier);
            }
        }
    }
    const uint32_t actor = Load32(data + 364);
    if (actor == kNone)
        return actor;
    uint32_t result = actor;
    // The one that was hurt notices it, but not when it only fell
    if (!True(isSecret) && int16_t(kind) != kFall)
    {
        ctx.f1.f64 = amount;
        ctx.r8.u64 = eighth;
        result = Call(ctx, base, sub_82502128, actor, kind, sixth, attacker);
    }
    // What the two teams think of each other changes, too
    return attackerData != 0 ? Call(ctx, base, sub_82223918, Load32(attackerData + 376), Load32(data + 376)) : result;
})

// An AI character says something about a player who has looked at it, or aimed at it, for a while: first a question, and a lot
// later it gets angry.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824FB468, actor_comment_on_stare, {
    constexpr uint32_t kStares = 388, kPlayersOnConsole = 4;
    constexpr uint32_t kFirstRemark = 85, kSecondRemark = 86;
    const uint32_t actor = ctx.r3.u32, self = Actor(ctx, actor), countAt = self + 1412;
    const int32_t which = Short(self + 1414), rate = Short(TlsSlot(ctx, kGameTime) + 4);
    const uint32_t stare = TlsSlot(ctx, kStares) + uint32_t(which) * 44;  // {+0 the player, .., +12 (short) for how long}
    if (Load8(self + 1410) == 0 || which < 0 || which >= int32_t(kPlayersOnConsole) || Short(self + 770) >= 8
        || int32_t(Load16(stare + 12)) <= rate * 3)
    {
        Store16(countAt, 0);
        return actor;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // After how many ticks. Some kinds of characters have times of their own; a kind may be based on another one
    int16_t first = int16_t(rate * 3), second = int16_t(rate * 15);
    for (uint32_t tag = Load32(self + 92); tag != kNone;)
    {
        const uint32_t definition = TagData(tag);
        if (int32_t(Load32(definition + 312)) > 0)
        {
            if (const uint32_t times = Load32(definition + 316); times != 0)
            {
                first = int16_t(ppc::Fctiwz(Single(Real(times + 4) * Float(rate) + Real(kHalf))));
                second = int16_t(ppc::Fctiwz(Single(Real(times + 8) * Float(rate) + Real(kHalf))));
            }
            break;
        }
        tag = Load32(definition + 16);
    }
    // Count for how long it has been stared at, and speak at two moments
    const int16_t count = int16_t(Load16(countAt) + 1);
    Store16(countAt, uint32_t(count));
    const uint32_t player = Load32(stare);
    if (player == kNone || (count != first && count != second))
        return actor;
    return Call(ctx, base, sub_82564E60, actor, count == first ? kFirstRemark : kSecondRemark,
                Load32(TlsElement(ctx, kPlayers, player, 880) + 40), 0u);
})

// Makes a new group of AI characters that fight together. If there is no room, the oldest group is given up.
//   In:  r3 where; r4 (short) its team; r5 (byte) 1 if it is for a player
//   Out: r3 the group, -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(82554DC0, actor_clump_new, {
    constexpr uint32_t kAi = 112;
    constexpr uint32_t kPlayerSize = 0x82032900, kUsualSize = 0x82026480;  // 20 or 8
    constexpr uint32_t kFar = 0x82033B90, kClose = 0x82022838, kSeven = 0x820397E8;
    const uint32_t place = ctx.r3.u32, team = ctx.r4.u32, isForPlayer = ctx.r5.u32, table = TlsSlot(ctx, kActorSquads);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Take a free entry of the table
    uint32_t clump = Call(ctx, base, sub_820AAE70, table);
    if (clump == kNone)
    {
        // Which one was not used for the longest time?
        const uint32_t search = frame.Address(4), ai = TlsSlot(ctx, kAi);
        uint32_t oldest = kNone;
        int32_t oldestTime = 0x7FFFFFFF;
        // (only while the AI is switched on)
        if (Load8(ai + 1) != 0)
        {
            BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
            while (Load8(ai + 1) != 0)
            {
                // Go through all groups: +40 is when it was last used
                const uint32_t entry = Call(ctx, base, sub_82084740, search);
                if (entry == 0)
                    break;
                if (int32_t(Load32(entry + 40)) < oldestTime)
                {
                    oldestTime = int32_t(Load32(entry + 40));
                    oldest = Load32(search + 4);
                }
            }
        }
        // Give the oldest one up. Then there is room for the new one
        if (oldest == kNone)
            return clump;
        Call(ctx, base, sub_82554FE0, oldest);
        clump = Call(ctx, base, sub_820AAE70, TlsSlot(ctx, kActorSquads));
        if (clump == kNone)
            return clump;
    }
    // Nobody is in it, and it knows nothing
    const uint32_t self = TlsElement(ctx, kActorSquads, clump, 264), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    Copy(self + 4, place, 12);
    Store16(self + 16, 0);
    Store16(self + 18, team);
    StoreFloat(self + 20, Real(kZero));
    StoreFloat(self + 24, Real(True(isForPlayer) ? kPlayerSize : kUsualSize));
    Store32(self + 28, kNone);
    Store32(self + 32, kNone);
    Store8(self + 36, 1);
    Store8(self + 37, isForPlayer);
    Store16(self + 38, 0);
    Store32(self + 40, now);
    StoreFloat(self + 44, Real(kClose));
    StoreFloat(self + 48, Real(kSeven));
    StoreFloat(self + 52, Real(kOne));
    for (const uint32_t at : { 58u, 60u, 62u, 82u })
        Store16(self + at, 0);
    Store32(self + 64, now);
    StoreFloat(self + 68, Real(kFar));
    Store32(self + 72, kNone);
    Store32(self + 76, kNone);
    Store8(self + 80, 0);
    Store8(self + 81, 0);
    Store32(self + 84, 1);
    Store32(self + 100, kNone);
    // The things that it has noticed lately, with the time when each is forgotten
    for (uint32_t note = self + 104; note < self + 264; note += 16)
    {
        Store16(note, 0xFFFF);
        Store16(note + 2, 0xFFFF);
        Store32(note + 4, 0);
        Store32(note + 8, kNone);
        Store32(note + 12, 0);
    }
    return clump;
})

// Tests whether a line hits an object, or one of the objects that are attached to it, or the next ones in the same list.
//   In:  r3 object; r5 what to look for, in 64 bits; r6 passed on; r7, r8 where the line begins and how far it goes; r9, r10 and the
//        first on the stack: objects to leave out; the second on the stack: the hit {+0 what, +4 how far, ..}, only closer ones
//        count
//   Out: r3 1 if something was hit
// (name unconfirmed)
H3_REPLACE_INT(8209F170, collision_test_object_list, {
    constexpr uint32_t kHitsObject = 4;
    const uint64_t wanted = ctx.r5.u64;
    const uint32_t bits = ctx.r6.u32, from = ctx.r7.u32, way = ctx.r8.u32, not1 = ctx.r9.u32, not2 = ctx.r10.u32;
    const uint32_t not3 = Load32(ctx.r1.u32 + 84), hit = Load32(ctx.r1.u32 + 92);
    const uint32_t upper = uint32_t(wanted >> 32);
    // Two bits of the question: stop at the first hit, whichever it is; and leave out what is attached
    const bool anyIsEnough = (upper >> 16 & 1) != 0, leaveAttached = (upper >> 5 & 1) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1264);
    const uint32_t materialAt = frame.Address(16), model = frame.Address(32), found = frame.Address(64);
    uint32_t object = ctx.r3.u32, result = 0;
    do
    {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
        const auto IsHit = [&] {
            // Does it count at all? Then the sphere around it, and only then its true shape
            if (!True(Call(ctx, base, sub_8209F390, object, entry, data, Whole{ wanted }, not1, not2, not3)))
                return false;
            ctx.f1.f64 = Real(data + 60);
            if (!True(Call(ctx, base, sub_8209F098, from, way, data + 48)))
                return false;
            if (!True(Call(ctx, base, sub_8209F668, model, object)))
                return false;
            if (!True(Call(ctx, base, sub_8209F7F8, model, bits, from, way, found)))
                return false;
            return Real(hit + 4) > Real(found + 8);  // closer than the last one
        };
        if (IsHit())
        {
            // Which part of the shape: {region, variant, .., ..} in four bytes
            const uint32_t part = Load32(found), node = Load16(found + 4), surface = Load16(found + 30);
            const uint32_t region = Load32(Load32(model + 8) + 36) + (part >> 24) * 16;
            const uint32_t variant = Load32(region + 8) + (part >> 16 & 0xFF) * 40;
            Store32(hit, kHitsObject);
            Store32(hit + 28, Load32(variant + 8) + (part >> 8 & 0xFF) * 100 + 4);
            // Write the hit down: what kind it is, its material, the object, and which part of it
            const uint32_t material = Call(ctx, base, sub_820C1DC8, materialAt, Load32(model), uint32_t(int32_t(int16_t(surface))));
            Store16(hit + 32, Load16(material));
            Store32(hit + 52, kNone);
            Store32(hit + 56, kNone);
            Store32(hit + 60, object);
            Store16(hit + 64, Load16(found + 6));
            Store16(hit + 66, node);
            Store32(hit + 68, part);
            Store32(hit + 72, kNone);
            // The place and direction of the hit, from the part's own axes to those of the level
            Call(ctx, base, sub_820BA9B8, hit, found + 8, Load32(model + 16) + uint32_t(int32_t(int16_t(node))) * 52);
            result = 1;
            if (anyIsEnough)
                return result;
        }
        // What is attached to it
        if (const uint32_t attached = Load32(data + 12); !leaveAttached && attached != kNone)
        {
            // The same function once more, for the first attached one. It goes through the rest of that list itself
            Store32(frame.Address(12), hit);
            Store32(frame.Address(4), not3);
            if (True(Call(ctx, base, sub_8209F170, attached, 0u, Whole{ wanted }, bits, from, way, not1, not2)))
            {
                result = 1;
                if (anyIsEnough)
                    return result;
            }
        }
        // The next one in the list
        object = Load32(data + 8);
    } while (object != kNone);
    return result;
})

// Makes three directions at right angles to each other from one, and a second one that shows roughly where up is.
//   In:  r3 the direction; r4 roughly up; r5, r6, r7 where to put forward, up and left
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8210AE98, vectors_from_direction_and_up, {
    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0), for a direction that has no length
    const uint32_t direction = ctx.r3.u32, roughlyUp = ctx.r4.u32, forward = ctx.r5.u32, up = ctx.r6.u32, left = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const auto Normalize = [&](uint32_t vector) {
        Call(ctx, base, sub_8209B308, vector);
        return ctx.f1.f64;
    };
    // Forward is given
    Copy(forward, direction, 12);
    if (Normalize(forward) == Real(kZero))
        Copy(forward, kForward, 12);
    // Left stands on forward and up
    StoreCross(left, forward, roughlyUp);
    if (Normalize(left) == Real(kZero))
    {
        // Both are the same direction. Use another one: usually up; if that is the same too, forward
        const uint32_t other = frame.Address(0);
        const double x = Real(forward), y = Real(forward + 4), z = Real(forward + 8), zero = Real(kZero), minus = Real(kMinusOne);
        const auto IsSmall = [&](double value) { return ppc::Abs(value) < Real(kAlmostNothing); };
        const bool isVertical = IsSmall(x) && IsSmall(y) && (IsSmall(Single(z - Real(kOne))) || IsSmall(Single(z - minus)));
        if (isVertical)
        {
            StoreFloat(other + 4, Single(x * zero - Single(z * zero)));
            StoreFloat(other, Single(z * minus - Single(y * zero)));
            StoreFloat(other + 8, Single(ppc::Fnmsub(x, minus, Single(y * zero))));
        }
        else
        {
            StoreFloat(other + 8, Single(y * zero - Single(x * zero)));
            StoreFloat(other, Single(Single(z * zero) - y));
            StoreFloat(other + 4, Single(x - Single(z * zero)));
        }
        Normalize(other);
        StoreCross(left, forward, other);
        Normalize(left);
    }
    // And the true up stands on both
    StoreCross(up, left, forward);
    return Call(ctx, base, sub_8209B308, up);
})

// Adds the places of one area of the map from which an AI character could fight, starting with one of them.
//   In:  r3 actor; r4 area; r5 which group of its places; r6 the list; r7 where the number of entries is (a short); r9 the state of
//        the search, or 0; r10 (short) how good they are; on the stack: bits
//   Out: r3 how many entries the list has now
// (name unconfirmed)
H3_REPLACE_INT(8211BF10, actor_add_area_places, {
    constexpr uint32_t kUsedParts = 0x828A1ECE;  // which parts of the map exist now: one bit for each
    constexpr int32_t kMost = 512;
    const uint32_t actor = ctx.r3.u32, area = ctx.r4.u32, group = ctx.r5.u32, list = ctx.r6.u32, countAt = ctx.r7.u32, search = ctx.r9.u32,
                   quality = ctx.r10.u32, bits = Load16(ctx.r1.u32 + 86), self = Actor(ctx, actor);
    if (area == kNone || group == kNone)
        return Load16(countAt);
    const uint32_t zone = Load32(Load32(kScenario) + 924) + (area & 0xFFFF) * 64;
    // Is the part of the map loaded in which this area lies?
    if ((ShiftBit(uint32_t(Short(zone + 36))) & uint32_t(Short(kUsedParts))) == 0)
        return Load16(countAt);
    // Some are only for those who sit in a vehicle, all others only for those who don't
    const uint32_t places = Load32(zone + 56) + group * 108;
    if ((Load32(self + 904) != kNone ? 1u : 0u) != (Load32(places + 32) & 1))
        return Load16(countAt);
    GuestFrame frame(ctx, base, 128);
    for (int32_t i = Short(places + 56); Short(countAt) < kMost && i < Short(places + 56) + Short(places + 58); i = int16_t(i + 1))
    {
        const uint32_t place = uint32_t(i) << 16 | (area & 0xFFFF);
        // Can it go there at all? Then fill in a new entry with what is known about the place
        if (!True(Call(ctx, base, sub_8211C130, actor, self, place, search)))
            continue;
        if (!True(Call(ctx, base, sub_825621A0, actor, place, list + uint32_t(Short(countAt)) * 136, search)))
            continue;
        const uint32_t entry = list + uint32_t(Short(countAt)) * 136;
        // Note what is special about this place
        if (int16_t(quality) == 1)
            Store8(entry + 99, 1);
        else if (int16_t(quality) == 2)
            Store8(entry + 100, 1);
        Store16(countAt, uint32_t(Short(countAt) + 1));
        Store8(entry + 98, bits & 1);
        Store8(entry + 96, Load16(Load32(entry) + 16) >> 5 & 1);
        Store8(entry + 97, (~uint32_t(Load16(Load32(entry) + 16)) >> 6) & 1);
    }
    // For one that flies: note the area's flight ways, too
    if (search != 0 && Load8(search + 89) != 0)
        Call(ctx, base, sub_8256E590, search + 2014, uint32_t(int32_t(int16_t(area))), uint32_t(int32_t(int16_t(group))));
    return Load16(countAt);
})

// Moves the numbers that scripts change slowly over time ("interpolators") on by one step. One can drive another.
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212A188, script_interpolators_step, {
    constexpr uint32_t kValues = 364;
    constexpr uint32_t kRuns = 1, kHasCurve = 2, kIsSet = 4;
    const double passed = ctx.f1.f64;
    const uint32_t scenario = Load32(kScenario);
    // In the map: which ones there are, 36 bytes each. What they are now: 32 bytes each
    const auto Count = [&] { return int32_t(Load32(scenario + 1664)); };
    const auto Definition = [&](int32_t i) { return Load32(scenario + 1668) + uint32_t(i) * 36; };
    if (TlsSlot(ctx, kValues) == 0 || scenario == 0 || Count() <= 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    Call(ctx, base, sub_8217A670);
    const double now = ctx.f1.f64;
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t definition = Definition(i);
        const uint32_t value = TlsSlot(ctx, kValues) + uint32_t(i) * 32 + 4;  // {now, from, to, last time, start, end, .., +28 bits}
        const uint32_t bits = Load8(value + 28);
        if ((bits & kRuns) != 0)
        {
            const double start = Real(value + 16), end = Real(value + 20);
            double result = Real(kZero);
            if (end > start)
            {
                // How much of the time is over, from 0 to 1
                const double part = Single(Single(now - start) / Single(end - start));
                ctx.f1.f64 = part < Real(kZero) ? Real(kZero) : part;
                if ((bits & kHasCurve) != 0)
                    Call(ctx, base, sub_82242A50);
                else
                    ctx.f1.f64 = ClampToUnit(ctx.f1.f64);
                const double share = ctx.f1.f64;
                result = Single(Single(Real(kOne) - share) * Real(value + 4) + Single(Real(value + 8) * share));
            }
            // Note the value, and when that was
            StoreFloat(value + 12, now);
            StoreFloat(value, result);
        }
        const uint32_t known = Load8(value + 28);
        Store8(value + 28, Load8(Load32(definition + 24)) == 3 ? known | kIsSet : known & ~kIsSet);
    }
    if (Count() <= 0)
        return ctx.r3.u32;
    // Those that are driven by another one move as fast as that says
    const uint32_t values = TlsSlot(ctx, kValues);
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t value = values + uint32_t(i) * 32 + 4;
        if ((Load8(value + 28) & kRuns) == 0)
            continue;
        const int32_t driver = Short(Definition(i) + 32);
        if (driver < 0 || driver >= Count() || Load16(Definition(driver) + 32) != 0xFFFF || Load16(Definition(driver) + 34) != 0xFFFF)
            continue;
        StoreFloat(value + 24, Single(Real(values + uint32_t(driver) * 32 + 4) * passed + Real(value + 24)));
    }
    return values;
})

// Gives something that the physics' threads share back to the list of free ones, unless that has been done already.
//   In:  r3 it {.., +61 bits}
//   Out: r3 0, or an error number if it isn't allowed to
// (name unconfirmed)
H3_REPLACE_INT(8213ED28, shared_item_give_back, {
    constexpr uint32_t kOwner = 0x827CEC48;  // where the address of what holds the list is
    constexpr uint32_t kIsFixed = 1, kIsFree = 0x40, kNotAllowed = 0x8000FFFF;
    const uint32_t item = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t result = 0;
    TakeSharedLock(ctx, base);
    const uint32_t bits = Load8(item + 61);
    if ((bits & kIsFixed) != 0)
        result = kNotAllowed;
    else if ((bits & kIsFree) == 0)
    {
        TakeSharedLock(ctx, base);
        Store8(item + 61, Load8(item + 61) | kIsFree);
        GiveSharedLockBack(ctx, base, 0);
        const uint32_t list = Load32(kOwner) + 68;  // {first, last, where in an item its two links are}
        TakeSharedLock(ctx, base);
        // Between the list's head and the one that was next to it
        const uint32_t link = Load32(list + 8) + item;
        Store32(link, list);
        Store32(link + 4, Load32(list + 4));
        Store32(list + 4, link);
        Store32(Load32(link + 4), link);
        GiveSharedLockBack(ctx, base, 0);
    }
    GiveSharedLockBack(ctx, base, 0);
    return result;
})

// The value of a line through several points at one time. The last two points that are not later are used.
//   In:  r3 {+0 how many points, +4 the points: {time, value}, .., +12 a function that changes the time}, or 0; f1 the time;
//        f2 what goes into the function, f3 its factor; r7 where to put the value
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821872A8, point_curve_evaluate, {
    const uint32_t curve = ctx.r3.u32, to = ctx.r7.u32;
    const double time = ctx.f1.f64, input = ctx.f2.f64, factor = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    StoreFloat(to, Real(kZero));
    if (curve == 0)
        return curve;
    // The function makes the place on the curve out of the number that came in
    ctx.f1.f64 = input;
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, sub_820EA4F8, curve + 12);
    const double at = Single(ctx.f1.f64 * factor);
    // Go back from the last pair of points as long as it begins too late
    const auto Point = [&](int32_t i) { return Load32(curve + 4) + uint32_t(i) * 8; };
    int32_t i = int32_t(Load32(curve)) - 2;
    while (i > 0 && Float(Load32(Point(i))) > time)
        --i;
    // How far between the two, from 0 to 1
    const uint32_t point = Point(i), start = Load32(point), length = Load32(point + 8) - start;
    const double share = ClampToUnit(Single(Single(at - Float(start)) / Float(length)));
    const double from = Real(point + 4), next = Real(point + 12);
    StoreFloat(to, Single(Single(next - from) * share + from));
    return ctx.r3.u32;
})

// Makes the things that belong to an object from the start: what it holds, what is fixed to it.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231F088, object_create_children, {
    constexpr uint32_t kIdentities = 176, kChild = 5, kIsFromParent = 8;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    const int32_t variant = Byte(data + 186);  // which look: that also decides what it has with it
    if (variant == -1)
        return object;
    const uint32_t look = Load32(TagData(Load32(TagData(Load32(data)) + 64)) + 104) + uint32_t(variant) * 56;
    GuestFrame frame(ctx, base, 544);
    const uint32_t place = frame.Address(0), request = frame.Address(16);
    for (int32_t i = 0; i < int32_t(Load32(look + 32)); ++i)
    {
        // {name of the marker on the object, name of the one on the child, +8 its look, .., +24 which kind}
        const uint32_t child = Load32(look + 36) + uint32_t(i) * 28, kind = Load32(child + 24);
        if (kind == kNone)
            continue;
        // In a game over the network another console may make it
        if (Load32(TlsSlot(ctx, kGame) + 16) == 2 && True(Call(ctx, base, sub_820A7860))
            && Call(ctx, base, sub_823D2188, kind, object, 0u) != kNone)
            continue;
        const uint32_t outermost = Call(ctx, base, sub_82099EA0, object);
        const uint32_t outermostData = Data(ctx, outermost), definition = TagData(kind);
        Store16(request + 340, 0);
        Store8(request + 347, 0);
        // Describe the new object
        Copy(place, Data(ctx, object) + 192, 12);
        Call(ctx, base, sub_82318F30, request, Load32(child + 24), object, place);
        // Every object gets a number of its own
        const uint32_t identities = TlsSlot(ctx, kIdentities);
        Store32(request + 12, Load32(child + 8));
        Store32(identities + 24, Load32(identities + 24) + 1);
        Store8(request + 10, Load16(definition));
        Store8(request + 11, kChild);
        Store16(request + 8, 0xFFFF);
        Store32(request + 4, Load32(identities + 24));
        Call(ctx, base, sub_8209A080, object, request + 28);
        const uint32_t bits = Load32(request + 24);
        Store32(request + 24, (Load32(outermostData + 172) >> 9 & 1) != 0 ? bits | kIsFromParent : bits & ~kIsFromParent);
        // Make it, and hang it on the marker
        const uint32_t made = Call(ctx, base, sub_823195B0, request);
        if (made == kNone)
            continue;
        const uint32_t madeData = Data(ctx, made);
        Call(ctx, base, sub_8231AE90, object, Load32(child), made, Load32(child + 4));
        Store8(madeData + 215, uint32_t(i));  // which one of the look's children it is
    }
    return ctx.r3.u32;
})

// Starts the lights, effects and sounds that belong to an object from the start.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231F558, object_create_attachments, {
    constexpr uint32_t kLights = 232, kMachine = 13;
    constexpr uint32_t kLightTag = 0x6C696768, kSoundTag = 0x6C736E64, kEffectTag = 0x65666665, kLensTag = 0x6C656E73;  // "ligh" and so on
    constexpr uint32_t kHasLights = 16, kHasSounds = 32;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    uint32_t result = object;
    uint32_t note = data + uint32_t(Short(data + 324));  // for each: {which sort, .., +4 which one}
    for (int32_t i = 0; i < int32_t(Load32(definition + 188)); ++i, note += 8)
    {
        const uint32_t attachment = Load32(definition + 192) + uint32_t(i) * 32, tag = Load32(attachment + 12);  // {sort of tag, .., tag, ..}
        uint32_t sort = kNone;
        result = kNone;
        if (tag != kNone)
            switch (Load32(attachment))
            {
            case kLightTag: sort = 0; break;
            case kSoundTag: sort = 1; break;
            case kEffectTag: sort = 2; break;
            case kLensTag: sort = 3; break;
            }
        // A light: take a free entry, and fill it in with full strength
        if (sort == 0)
        {
            const uint32_t marker = Load16(attachment + 20), color = Load32(attachment + 24);
            const uint32_t light = Call(ctx, base, sub_820AAE70, TlsSlot(ctx, kLights));
            result = light;
            if (light != kNone)
            {
                const uint32_t self = TlsElement(ctx, kLights, light, 228);
                StoreFloat(self + 200, Real(kOne));
                Store32(self + 4, tag);
                StoreFloat(self + 196, Real(kOne));
                Store32(self + 16, kNone);
                Store32(self + 8, kNone);
                Store32(self + 68, object);
                Store16(self + 76, uint32_t(i));
                Store32(self + 72, color);
                Store16(self + 78, marker);
                Store32(self + 80, kNone);
                Store16(self + 84, 0xFFFF);
                Store16(self + 2, 1);
                Store32(self + 12, kNone);
                Call(ctx, base, sub_82333E30, light);
                Store32(self + 224, kNone);
                Store32(data + 4, Load32(data + 4) | kHasLights);
            }
        }
        // A sound that goes on and on
        else if (sort == 1)
        {
            result = Call(ctx, base, sub_821FC710, object, tag, uint32_t(i), Load32(attachment + 24));
            if (result != kNone)
                Store32(data + 4, Load32(data + 4) | kHasSounds);
        }
        // Note what was made, so that it can be ended together with the object
        Store8(note, sort);
        Store32(note + 4, result);
    }
    // Effects come and go with the state of the object
    if (Load8(ObjectEntry(ctx, object) + 3) != kMachine)
        result = Call(ctx, base, sub_8231F860, object);
    return result;
})

// Reads one controller: for how long each button has been held, and where the two sticks are.
//   In:  r3 which controller; r4 how many milliseconds have passed; r5 where to put it {+0 the two triggers, +2 from which point on
//        they count as pressed, +4 for how many frames, +6 the same for 14 buttons, +20 for how many milliseconds: triggers, +24
//        buttons, +52 left stick, +56 right one}
//   Out: r3 1 if there is a controller
// (name unconfirmed)
H3_REPLACE_INT(820803E0, controller_read, {
    constexpr uint32_t kButtonBits = 0x8203929C;  // which bit of the console's word each button is
    constexpr uint32_t kButtons = 14, kTriggers = 2;
    constexpr int32_t kMostFrames = 255, kMostTime = 0xFFFF;
    const uint32_t passed = ctx.r4.u32, to = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // The console's form: {number, buttons, left and right trigger, the sticks' four values}
    const uint32_t state = frame.Address(0);
    if (Call(ctx, base, sub_82582698, ctx.r3.u32, state) != 0)
    {
        Call(ctx, base, sub_8258E5C0, to, 0u, 60u);
        return 0;
    }
    const uint32_t buttons = Load16(state + 4), left = Load8(state + 6), right = Load8(state + 7);
    // Counts frames and milliseconds as long as something is held
    const auto Count = [&](uint32_t frames, uint32_t time, bool isHeld) {
        Store8(frames, isHeld ? CountUpTo(Load8(frames), 1, kMostFrames) : 0);
        Store16(time, isHeld ? CountUpTo(Load16(time), int32_t(passed), kMostTime) : 0);
    };
    for (uint32_t i = 0; i < kTriggers; ++i)
    {
        const uint32_t value = i == 0 ? left : right, limitAt = to + 2 + i;
        Store8(to + i, value);
        const bool isHeld = value > Load8(limitAt);
        Count(to + 4 + i, to + 20 + i * 2, isHeld);
        // The limit follows the finger: a trigger that is let go a little counts as released, and one that is pressed again from
        // there as pressed
        if (isHeld)
        {
            const uint32_t limit = value < 32 ? 0 : value - 32;
            if (limit > Load8(limitAt))
                Store8(limitAt, limit);
        }
        else
        {
            const uint32_t limit = value > 191 ? 255 : value + 64;
            if (limit < Load8(limitAt))
                Store8(limitAt, limit);
        }
    }
    for (uint32_t i = 0; i < kButtons; ++i)
        Count(to + 6 + i, to + 24 + i * 2, int32_t(Load32(kButtonBits + i * 4) & buttons) > 0);
    // The two sticks
    Call(ctx, base, sub_821F5F50, 1u, to + 52, uint32_t(Load16(state + 8)), uint32_t(Load16(state + 10)));
    Call(ctx, base, sub_821F5F50, 0u, to + 56, uint32_t(Load16(state + 12)), uint32_t(Load16(state + 14)));
    return 1;
})

// Opens the data of another map in the background, if another one is wanted than the one that is open or being opened.
//   In:  r3 the state {.., +76 the one that is being opened, +80 the one that is open, +84 which map it is and +88 its name, .., +344
//        which one is wanted and +348 its name, .., +607 done}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B3828, map_file_update_wanted, {
    constexpr uint32_t kIsReady = 175464, kPartner = 175368, kFiles = 176336, kLastFile = 0x829DB9B4;
    constexpr uint32_t kNameSize = 256, kMapSize = 260, kPlaces = 15, kOwnPlace = 4;
    const uint32_t self = ctx.r3.u32, openMap = self + 84, wantedMap = self + 344, openName = self + 88, wantedName = self + 348;
    if (Load8(wantedName) == 0)
        return self;
    GuestFrame frame(ctx, base, 64);
    const auto IsBusy = [&] {
        Store8(self + kIsReady, 0);
        return True(Call(ctx, base, sub_822AC040, self + kPartner));
    };
    if (Call(ctx, base, sub_8258F280, openName, wantedName, kNameSize) == 0)
    {
        // The same name: only the number may be another one
        if (Load32(openMap) == Load32(wantedMap) || !IsBusy())
            return ctx.r3.u32;
        const uint32_t result = Call(ctx, base, sub_8258E090, openMap, wantedMap, kMapSize);
        Store8(wantedName, 0);
        Store8(self + 607, 1);
        return result;
    }
    // Something else is still being read: stop that
    if (IsBusy())
        Call(ctx, base, sub_821B3A50, self);
    if (Load32(self + 76) != kNone || Load8(self + 607) != 0)
        return ctx.r3.u32;
    // Close the old one
    if (const uint32_t file = Load32(self + 80); file != kNone)
    {
        const uint32_t files = Load32(self + kFiles);
        if ((Load16(Element(files, file, 28) + 2) & 1) != 0)
            Store32(kLastFile, kNone);
        Call(ctx, base, sub_82085528, files, file);
        Store32(self + 80, kNone);
        Store8(openName, 0);
    }
    if (Load32(self + 80) != kNone || !True(Call(ctx, base, sub_821F36D8, wantedName)))
        return ctx.r3.u32;
    // Is there an entry for the new one? If it belongs to one of the fixed places, it can get one
    uint32_t file = Call(ctx, base, sub_821B22F8, self, wantedName);
    if (file == kNone)
    {
        const uint32_t place = Call(ctx, base, sub_821F56E0, wantedName);
        if (place != kNone && place < kPlaces)
        {
            file = Call(ctx, base, sub_821EC680, Load32(self + kFiles), kOwnPlace);
            Call(ctx, base, sub_821B1E38, self, file, wantedName, 0u, 1u);
        }
        if (file != kNone)
            Store32(self + 80, file);
    }
    // Begin to read, and note which one it is
    Call(ctx, base, sub_821B3B40, self, file, wantedName);
    const uint32_t result = Call(ctx, base, sub_8258E090, openMap, wantedMap, kMapSize);
    Store8(wantedName, 0);
    return result;
})

// While the game is being tested: some combinations of buttons on any controller switch two displays on and off.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82215130, debug_buttons_update, {
    constexpr uint32_t kDisplays = 120;  // {.., +1416 allowed, +1417 the first one, +1418 the second one}
    constexpr uint32_t kInputs = 0x829E7570, kUsers = 4, kSound = 5;
    GuestFrame frame(ctx, base, 64);
    // Not in a real game, or not allowed: nothing to do
    if (!True(Call(ctx, base, sub_82211E28)) || Load8(TlsSlot(ctx, kDisplays) + 1416) == 0)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < kUsers; ++i)
    {
        const uint32_t user = Call(ctx, base, sub_8208B0E8, i);
        const uint32_t input = kInputs + user * 256;
        if (user >= kUsers || input == 0)
            continue;
        // Each action has a button: notes which action asks for it, and gives the button's entry
        const auto Ask = [&](uint32_t buttonAt, uint32_t action) {
            Store8(input + Load8(input + buttonAt) * 12 + 8, action);
            return input + Load8(input + buttonAt) * 12;  // {.., +2 is held, +3 bit 0 = taken, .., +8 who asks, +9 who has it}
        };
        const auto Toggle = [&](uint32_t display) {
            const uint32_t at = TlsSlot(ctx, kDisplays) + display;
            Store8(at, Load8(at) == 0 ? 1 : 0);
            Call(ctx, base, sub_82483698, kSound, kNone);
        };
        // Two buttons must be held
        const uint32_t first = Ask(205, 13);
        // (the first must be free, or already have been given to this action)
        const bool isOurs = Byte(first + 9) == -1 || Byte(first + 9) == Byte(first + 8);
        if ((Load8(first + 3) & 1) != 0 || !isOurs || Load8(first + 2) == 0)
            continue;
        if (!True(Call(ctx, base, sub_82089438, Ask(206, 14))))
            continue;
        // And one of two others was just pressed
        if ((Call(ctx, base, sub_82089438, Ask(214, 22)) & 0xFF) == 1)
            Toggle(1417);
        if ((Call(ctx, base, sub_82089438, Ask(215, 23)) & 0xFF) == 1)
            Toggle(1418);
    }
    return ctx.r3.u32;
})

// Calculates where each bone of an object is relative to the one that it hangs on, from where they are in the world. This is what
// an animation needs to go on from there.
//   In:  r3 object; r4 one bit for each bone that is wanted, or 0 = all; r5 the skeleton {.., +52 its bones, 96 bytes each: {.., +4
//        (short) the parent}}; r6 how many bones; r7 where to put them, 32 bytes each {rotation, +16 place, +28 size}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82320360, object_bones_to_local, {
    const uint32_t object = ctx.r3.u32, wanted = ctx.r4.u32, skeleton = ctx.r5.u32, to = ctx.r7.u32;
    const int32_t count = int32_t(ctx.r6.u32);
    // Where the object keeps its bones: +316 says how far behind its start, 52 bytes for each bone
    const uint32_t data = Data(ctx, object), bones = data + uint32_t(Short(data + 316)), parent = Load32(data + 16);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t local = frame.Address(16), inverse = frame.Address(80);
    // The first bone is relative to the object, and that may be fixed to a bone of another one
    uint32_t parentBone = 0, parentMirrored = 0;
    if (parent != kNone)
    {
        const uint32_t parentData = Data(ctx, parent);
        parentBone = parentData + uint32_t(Byte(data + 20) * 52 + Short(parentData + 316));
        parentMirrored = Load32(parentData + 4) >> 10 & 1;
    }
    // The object's own place in the world, from its place (+84) and its two directions (+96, +108), its size (+144), and
    // whether it is mirrored. The function wants the last ones in these registers
    Store32(frame.Address(4), local);
    ctx.f1.f64 = Real(data + 144);
    ctx.r8.u64 = Load32(data + 4) >> 10 & 1;
    ctx.r9.u64 = parentBone;
    ctx.r10.u64 = parentMirrored;
    Call(ctx, base, sub_8231E4D0, object, data + 84, data + 96, data + 108);
    // Turned around, that leads from the world back to the object
    Call(ctx, base, sub_820F25A0, local, inverse);
    // The first bone, if it is wanted: seen from the object
    if (wanted == 0 || (Load32(wanted) & 1) != 0)
    {
        Call(ctx, base, sub_8209D1A0, inverse, bones, local);
        Call(ctx, base, sub_820DB5A8, local, to);
    }
    // All other bones: each is seen from the one that it hangs on
    for (int32_t i = 1; i < count; ++i)
    {
        // The bits of the wanted ones are in words of 32
        if (wanted != 0 && (Load32(wanted + uint32_t(i >> 5) * 4) & ShiftBit(uint32_t(i) & 31)) == 0)
            continue;
        // Turn the parent's place around, and see the bone from there
        const uint32_t above = uint32_t(Short(Load32(skeleton + 52) + uint32_t(i) * 96 + 4)), out = to + uint32_t(i) * 32;
        Call(ctx, base, sub_820F25A0, bones + above * 52, inverse);
        Call(ctx, base, sub_8209D1A0, inverse, bones + uint32_t(i) * 52, local);
        // With a list of wanted bones, one function writes all: rotation, place and size
        if (wanted != 0)
        {
            Call(ctx, base, sub_820DB5A8, local, out);
            continue;
        }
        // Without one, the same is done in three steps: the rotation, the size, and the place
        Call(ctx, base, sub_820DB610, local + 4, out);
        StoreFloat(out + 28, Real(local));
        Copy(out + 16, local + 40, 12);
    }
    return ctx.r3.u32;
})

// A character that stands on something steep begins to slide or to turn: decides to which side, and whether it still does.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8238B5D8, biped_update_turn_side, {
    constexpr uint32_t kStanding = 12, kDone = 4;
    constexpr uint32_t kSmallestAngle = 0x82058608;  // 20 degrees
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), own = data + uint32_t(Short(data + 358)), sideAt = own + 10;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t up = frame.Address(8), place = frame.Address(24), forward = frame.Address(40);
    Call(ctx, base, sub_8209A080, object, place);
    Call(ctx, base, sub_820A1B48, object, forward, up);
    const double zero = Real(kZero);
    if (ppc::Abs(Real(data + 504)) > zero || Load8(sideAt) == kDone)
    {
        // It moves up or down, or it was done before
        Store8(sideAt, kDone);
        const uint32_t now = Data(ctx, object), animation = now + uint32_t(Short(now + 354));
        if (animation == 0)
            return ctx.r3.u32;
        if (!True(Call(ctx, base, sub_820C1638, animation)) && Load32(animation) != kNone && Load32(animation + 8) != kNone
            && Load8(animation + 26) != 0)
            return ctx.r3.u32;  // the animation still runs
        if (Load8(data + 1218) == 5)
            return ctx.r3.u32;
        return Call(ctx, base, sub_82347670, object, place);
    }
    if (Load8(data + 1218) != kDone)
        Call(ctx, base, sub_82347590, object, place, 0u);
    const uint32_t kind = up, angle = up;  // the same place on the stack is used for different things
    if (!True(Call(ctx, base, sub_820B38F0, object, place, kind)) || Load32(kind) != kStanding)
        return ctx.r3.u32;
    const int32_t side = Byte(sideAt);
    if (side != 1 && side != 2)
        return ctx.r3.u32;
    // The angle between where it wants to look and where it stands, seen from above
    Store64(place, Load64(data + 412));
    Store64(angle, Load64(forward));
    Call(ctx, base, sub_820AE678, place);
    if (!(ctx.f1.f64 > zero))
        return ctx.r3.u32;
    Call(ctx, base, sub_820AE678, angle);
    if (!(ctx.f1.f64 > zero))
        return ctx.r3.u32;
    Call(ctx, base, sub_820BB210, angle, place);
    const bool isLeft = ctx.f1.f64 > zero;
    if (isLeft != (side == 1) && ppc::Abs(ctx.f1.f64) > Real(kSmallestAngle))
        Store8(sideAt, isLeft ? 1 : 2);
    return ctx.r3.u32;
})

// Gives a body to an AI character, and puts that into a squad.
//   In:  r3 the body; r4 the kind of character; r5 squad and which of its places, or -1; r6 (byte) 1 if it begins awake
//   Out: r3 the AI character, -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(824FDF70, actor_create_for_unit, {
    constexpr uint32_t kAi = 112, kBodiesOfAi = 8;
    constexpr uint32_t kUsualTeams = 0x82024268;  // for each kind of character
    const uint32_t unit = ctx.r3.u32, kind = ctx.r4.u32, isAwake = ctx.r6.u32;
    uint32_t place = ctx.r5.u32;
    if (unit == kNone || kind == kNone)
        return kNone;
    const uint32_t squad = place != kNone ? TlsElement(ctx, kSquads, place, 176) : 0;
    GuestFrame frame(ctx, base, 64);
    // Make the character, and let it control the body
    const uint32_t actor = Call(ctx, base, sub_824FD748, kind);
    if (actor == kNone)
        return kNone;
    const uint32_t self = Actor(ctx, actor);
    Call(ctx, base, sub_825001C8, actor, unit);
    if (place == kNone)
        Call(ctx, base, sub_8254DC60, actor);
    else
    {
        // The upper half of a handle is a check number; it may be missing
        if ((place & 0xFFFF0000) == 0)
            place |= uint32_t(Load16(squad)) << 16;
        Call(ctx, base, sub_8254D910, actor, uint32_t(int32_t(int16_t(place))), 0u);
    }
    // Its team: of the squad, else of the body, else the usual one of its kind
    const uint32_t data = Data(ctx, unit);
    uint32_t team = 0;
    if (place != kNone)
        if (const uint32_t description = Load32(Load32(kScenario) + 912) + (place & 0xFFFF) * 64; description != 0)
            team = Load16(description + 36);
    if (team == 0 && data != 0 && Load32(data + 376) != kNone && Load32(data + 376) != 0)
        team = uint32_t(int32_t(int16_t(Load32(data + 376))));
    else if (team == 0)
        team = Load16(kUsualTeams + uint32_t(Short(self + 4)) * 2);
    Call(ctx, base, sub_82500580, actor, team);
    if (squad != 0 && Load8(squad + 122) == 0 && Load16(self + 32) != 0)
        Store8(squad + 122, Load16(self + 32));
    // How awake it is: 0 fully, 3 not at all
    Store16(self + 768, True(isAwake) ? 0 : 3);
    Call(ctx, base, sub_825044D8, actor);
    if (Load8(self + 880) != 0xFF)
        return actor;
    // It got no place among those that think now. That is only allowed for the few bodies that the AI was told to use
    const uint32_t ai = TlsSlot(ctx, kAi);
    for (uint32_t i = 0; i < kBodiesOfAi; ++i)
        if (Load32(ai + 1020 + i * 16) == unit)
            return actor;
    if (Load32(self + 24) != kNone)
        Call(ctx, base, sub_82524D80, actor);
    Call(ctx, base, sub_82501138, actor, 0u);
    return kNone;
})

// Whom does an AI character in a vehicle turn to: the player who has looked at it for two seconds, or else the nearest friend that
// could still get in.
//   In:  r3 actor
//   Out: r3 the object, -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(8253FC58, actor_find_passenger, {
    constexpr uint32_t kStares = 388, kMostSeats = 64, kTwoSeconds = 0x820242D8;
    const uint32_t self = Actor(ctx, ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 864);
    const int32_t stare = Short(self + 1420);
    if (stare != -1 && int32_t(Short(self + 1422)) > Ticks(ctx, kTwoSeconds))
        if (const uint32_t player = Load32(TlsSlot(ctx, kStares) + uint32_t(stare) * 44); player != kNone)
        {
            const uint32_t playerData = TlsElement(ctx, kPlayers, player, 880);
            if (Load32(TlsSlot(ctx, kGame) + 16) != 1
                || !True(Call(ctx, base, sub_8209C9F8, uint32_t(Short(self + 32)), Load32(playerData + 312))))
                return Load32(playerData + 40);
        }
    // All seats of its vehicle: {the vehicle, (short) which seat, +8 what is known about the seat}
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    Store16(countAt, 0);
    Call(ctx, base, sub_8232E920, Load32(self + 904), seats, countAt, kMostSeats, 0u);
    uint32_t best = kNone;
    double nearest = Real(kLargest);
    const int32_t count = Short(countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = seats + uint32_t(i) * 12;
        if ((Load32(Load32(entry + 8)) >> 11 & 1) != 0)
            continue;  // not for passengers
        const uint32_t vehicle = Load32(entry), seat = Load16(entry + 4);
        // Who wants to sit there?
        const uint32_t other = Call(ctx, base, sub_8251AEF8, vehicle, uint32_t(int32_t(int16_t(seat))), uint32_t(Short(self + 32)));
        if (other == kNone || Call(ctx, base, sub_820B5D30, vehicle, seat) != kNone)
            continue;
        const uint32_t otherSelf = Actor(ctx, other);
        if (Short(otherSelf + 1376) < 3)
            continue;
        // How far away is that character?
        const double x = Single(Real(self + 856) - Real(otherSelf + 856)), z = Single(Real(self + 864) - Real(otherSelf + 864)),
                     y = Single(Real(self + 860) - Real(otherSelf + 860));
        if (const double distance = SquaredLength(x, y, z); distance < nearest)
        {
            best = Load32(otherSelf + 20);
            nearest = distance;
        }
    }
    return best;
})

// Plays a recorded film: takes as many ticks out of the file as are needed now, and hands each to the game as if it had come over
// the network.
//   In:  r3 how many ticks at most; r4 where to put how many were read
//   Out: r3 0 if the film is over, or can't be read
// (name unconfirmed)
H3_REPLACE_INT(823A0128, saved_film_read_ticks, {
    constexpr uint32_t kFilm = 0x8294E3B0, kFilmPlayers = kFilm + 65616, kFilmTeam = kFilm + 65612;
    constexpr uint32_t kUpdateSize = 5288, kMostUpdates = 30, kQuarterSecond = 0x82033BC0;
    const int32_t most = int32_t(ctx.r3.u32);
    const uint32_t countTo = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5392);
    const uint32_t waitingAt = frame.Address(0), blockAt = frame.Address(8), about = frame.Address(16), update = frame.Address(32);
    // Keep a quarter of a second ready, at the speed that the film is played with
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const double ticks = Single(Float(Short(time + 4)) * Real(time + 16));
    int32_t wanted = ppc::Fctiwz(Single(ticks * Real(kQuarterSecond) + Real(kHalf)));
    const auto Waiting = [&] {
        Call(ctx, base, sub_823BD380, Load32(kSessions + 20), 0u, waitingAt);
        return int32_t(Load32(waitingAt));
    };
    if (Waiting() == 0)
        wanted = std::max(wanted, 1);
    wanted = std::min(wanted, most);
    uint32_t count = 0;
    bool isGood = true;
    while (isGood && count < kMostUpdates && Waiting() < wanted)
    {
        const uint32_t players = Call(ctx, base, sub_821EE928, kFilmPlayers);
        if (!True(Call(ctx, base, sub_821E1010, blockAt)) || Load32(blockAt) != 0)
        {
            isGood = false;  // the end of the file, or something else than a tick
            break;
        }
        // Read the tick, and note who the players are
        Call(ctx, base, sub_8258E5C0, update, 0u, kUpdateSize);
        Store64(about, 0);
        Store32(about + 8, 0);
        Store32(about + 4, players);
        Store16(about, Load16(about) | 4);
        Store32(about + 8, Load32(kFilmTeam));
        bool isTaken = false;
        if (True(Call(ctx, base, sub_8227E590, kFilm + 64, blockAt, update, about)))
        {
            // Is it the tick that comes next?
            const uint32_t queue = Load32(kSessions + 20), state = Load32(queue + 5020);
            const uint32_t next = state == 1 ? Load32(queue + 5024) : state == 0 ? Load32(queue + 5024) + 1 : Load32(queue + 5016);
            if (next != kNone && Load32(update) != next)
                Call(ctx, base, sub_823BD140, queue, 0u);
            else if (True(Call(ctx, base, sub_823BF3D8, queue, update, about)))
                isTaken = true;
            else
                Store8(kSessions + 1, 1);
            if (!isTaken)
                Call(ctx, base, sub_8211AAC8, update);
        }
        isGood = isTaken;
        ++count;
    }
    // If the film is broken or over, the caller ends it
    Store32(countTo, count);
    return isGood ? 1 : 0;
})

// The weapon in a player's hands, as the player sees it, has changed: prepares its animations, and begins the one of taking it
// out.
//   In:  r3 which player on this console; r4 which hand; r5 (byte) 1 if it is taken out, 0 if it is just there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82476D28, first_person_start_weapon, {
    constexpr uint32_t kFirstPerson = 728, kCurrent = names::kCurrent, kIdle = 108, kReady = 29, kDual = names::kDual;
    constexpr uint32_t kBlendTime = 0x8202AEE0, kNow = 0x8279D7DC;
    const uint32_t player = ctx.r3.u32, hand = ctx.r4.u32, isTakenOut = ctx.r5.u32;
    const uint32_t view = TlsSlot(ctx, kFirstPerson) + player * 9264, weapon = view + hand * 4540 + 48, state = weapon + 44;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t found = frame.Address(0);
    // Nothing plays yet
    Call(ctx, base, sub_820DB528, weapon + 272);
    Call(ctx, base, sub_820DB528, weapon + 220);
    for (uint32_t i = 324; i < 336; i += 2)
        Store16(weapon + i, 0xFFFF);
    // The one that always runs: holding it
    Call(ctx, base, sub_82122200, state, weapon + 272, Load32(weapon + 16), kCurrent, kIdle, 31u);
    // Look up three animations now: they are needed all the time
    constexpr uint32_t kNames[3][2] = { { names::kOverlays, 328 }, { names::kAmmunition, 332 }, { names::kPitchAndTurn, 324 } };  // {name, where to note it}
    for (const auto& name : kNames)
    {
        const uint32_t animation = Call(ctx, base, sub_8228E7A8, found, state, Load32(weapon + 16), kCurrent, name[0]);
        Store16(weapon + name[1], Load16(animation));
        Store16(weapon + name[1] + 2, Load16(animation + 2));
    }
    bool isStarted = false;
    // Take it out
    if (True(isTakenOut))
    {
        Call(ctx, base, sub_8228EF18, state);
        const double before = ctx.f1.f64;
        const uint32_t mode = Load32(weapon + 16);
        const uint32_t name = mode != kDual ? kReady : hand != 0 ? 8221u : 4125u;
        if (True(Call(ctx, base, sub_8228FF10, state, kCurrent, mode, 1u, kCurrent, 146u, name)))
        {
            isStarted = true;
            if (AnimationIsPlaying(state))
            {
                // Begin where the last one was
                ctx.f1.f64 = before;
                Call(ctx, base, sub_822FA988, state);
            }
            ctx.f1.f64 = Real(kBlendTime);
            Call(ctx, base, sub_82474C60, player, hand);
        }
    }
    if (isStarted)
        return ctx.r3.u32;
    // It is just there
    Call(ctx, base, sub_82474178, player, hand, names::kIdle, 1u);
    if (hand == 0)
    {
        Store16(view + 9142, Load16(view + 9140));
        Store16(view + 9144, 0);
        Store16(view + 9146, 0);
        Store8(view + 9149, 3);
        Store16(view + 9140, Load16(kNow + 6));
    }
    return ctx.r3.u32;
})

// Looks for the animation of the hands that belongs to one of a weapon, when somebody uses it, and prepares it.
//   In:  r3 the weapon; r4 the name of the animation
//   Out: r3 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82350958, weapon_start_user_animation, {
    constexpr uint32_t kCurrent = 226, kTwoWeapons = 486;
    const uint32_t weapon = ctx.r3.u32, name = ctx.r4.u32, data = Data(ctx, weapon), definition = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t found = frame.Address(0), state = frame.Address(16);
    // Forget the last one
    Store16(data + 628, 0xFFFF);
    Store16(data + 630, 0xFFFF);
    StoreFloat(data + 632, Real(kZero));
    Store32(data + 624, kNone);
    Store32(data + 636, kNone);
    Store32(data + 640, 0);
    Call(ctx, base, sub_823508A0, weapon, name, 0u);
    // Only for players: which hands does this one have?
    if (Load32(data + 364) == kNone)
        return 0;
    const auto User = [&] { return Data(ctx, Load32(data + 364)); };
    const uint32_t player = Load32(User() + 380);
    if (player == kNone)
        return 0;
    const uint32_t body = Call(ctx, base, sub_82119EA0, player), hands = Call(ctx, base, sub_8211A000, definition, body);
    if (hands == 0 || Load32(hands + 28) == kNone)
        return 0;
    // Which animation is it? That depends on whether there is a weapon in each hand
    Call(ctx, base, sub_8228E078, state);
    uint32_t result = 0;
    if (True(Call(ctx, base, sub_8228E1A8, state, Load32(hands + 28), kNone, 1u)))
    {
        const uint32_t user = User();
        const uint32_t mode = Load8(user + 602) != 0xFF && Load8(user + 603) != 0xFF ? kTwoWeapons : kCurrent;
        Call(ctx, base, sub_8228E8C0, found, state, mode, kCurrent, name);
        if (Short(found + 2) >= 0)
        {
            StoreFloat(data + 632, Real(kZero));
            Store32(data + 636, name);
            Store32(data + 624, Load32(hands + 28));
            Store32(data + 628, Load32(found));
            // Is it the weapon in the first hand, or the second one?
            const uint32_t now = User();
            const int32_t first = Byte(now + 602);
            const uint32_t firstWeapon = first == -1 ? kNone : Load32(now + uint32_t(first + 152) * 4);
            Store32(data + 640, firstWeapon != weapon ? 1 : 0);
            Call(ctx, base, sub_820E2C20, weapon);
            if (True(Call(ctx, base, sub_82477980, name)))
            {
                // The weapon can't fire until the hands are done
                const int32_t ticks = int16_t(Call(ctx, base, sub_821538E0, weapon, name, 1u));
                Store16(data + 386, uint32_t(std::max(int32_t(Short(data + 386)), ticks)));
            }
            result = 1;
        }
    }
    Call(ctx, base, sub_823497F8, state);
    return result;
})

// Makes a new entry in the table of what the AI characters have noticed. If that is full, some group of them must forget its least
// important one.
//   In:  r3 the group that needs it; f1 how important it is
//   Out: r3 the entry, -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(82556D18, actor_clump_new_target, {
    constexpr uint32_t kAi = 112;
    constexpr uint32_t kPause = 0x82022BBC;                                // seconds until it may try again
    constexpr uint32_t kSix = 0x820397E4, kSeven = 0x820397E8, kTen = 0x82022850, kThree = 0x820242D4;
    constexpr uint32_t kFiveMinutes = 0x82058AB0;                          // 1 / 300
    constexpr uint32_t kLittle = 0x8203385C;                               // 0.2
    const uint32_t clump = ctx.r3.u32;
    const double importance = ctx.f1.f64;
    if (!(importance > Real(clump + 44)))
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const auto New = [&] { return Call(ctx, base, sub_820AAE70, TlsSlot(ctx, kTargets)); };
    uint32_t target = New();
    if (target != kNone)
        return target;
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12), search = frame.Address(20), ai = TlsSlot(ctx, kAi);
    const double little = Real(kLittle);
    int32_t freed = 0;
    for (;;)
    {
        // Which group can do without one most easily? Those that have not been used for long, and whose targets matter little
        uint32_t best = kNone;
        double most = Real(kZero);
        if (Load8(ai + 1) != 0)
        {
            BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
            while (Load8(ai + 1) != 0)
            {
                const uint32_t other = Call(ctx, base, sub_82084740, search);
                if (other == 0)
                    break;
                if (!(Single(Real(other + 44) + little) < Real(kSeven)) || !(importance > Real(other + 48)))
                    continue;
                double value = Single(Single(Real(kSix) - Real(other + 48)) * Real(kTen));
                if (Load8(other + 36) == 0)
                {
                    const double seconds = Single(Float(int32_t(now - Load32(other + 40))) * Real(TlsSlot(ctx, kGameTime) + 8));
                    const double share = ClampToUnit(Single(seconds * Real(kFiveMinutes)));
                    value = Single(share * Real(kSeven) + Single(value + Real(kThree)));
                }
                if (value > most)
                {
                    most = value;
                    best = Load32(search + 4);
                }
            }
        }
        if (best == kNone)
            break;
        ctx.f1.f64 = little;
        freed = int16_t(Call(ctx, base, sub_82556C08, best));
        if (freed != 0)
            break;
    }
    if (freed > 0)
        target = New();
    if (target == kNone)
    {
        // Not now. It must be more important than this from now on
        StoreFloat(clump + 44, Single(importance + little));
        Store16(clump + 56, uint32_t(Ticks(ctx, kPause)));
    }
    return target;
})

// One step of all groups of AI characters: they forget, see and hear what has changed. Twice per second one of them, in turn, also
// thinks about what it knows as a whole.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AC440, actor_clumps_step, {
    constexpr uint32_t kAi = 112, kShort = 0x82022DBC;  // 0.1 s
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t search = frame.Address(20);
    // How many ticks are one second, and a tenth of one?
    const double rate = Float(Short(TlsSlot(ctx, kGameTime) + 4));
    const int32_t second = int16_t(ppc::Fctiwz(Single(rate + Real(kHalf)))), tenth = int16_t(Ticks(ctx, kShort));
    const auto IsOn = [&] { return Load8(TlsSlot(ctx, kAi) + 1) != 0; };
    if (IsOn())
        BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
    while (IsOn())
    {
        const uint32_t entry = Call(ctx, base, sub_82084740, search);
        if (entry == 0)
            break;
        const uint32_t clump = Load32(search + 4);
        if (Load8(entry + 36) != 0)
        {
            Call(ctx, base, sub_820AC670, clump);
            Call(ctx, base, sub_820AC818, clump);
            Call(ctx, base, sub_820AC8E0, clump);
        }
        Call(ctx, base, sub_825543D8, clump);
        if (Load8(entry + 36) != 0)
            Call(ctx, base, sub_820ACE68, clump);
    }
    const int32_t now = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12));
    if (now % second == 0)
        return Call(ctx, base, sub_825544A8);
    if (now % tenth != 0)
        return ctx.r3.u32;
    // The one that has waited for the longest time has its turn; all others wait one more
    const uint32_t walk = frame.Address(16);
    uint32_t longest = 0;
    bool isDone = false;
    if (IsOn())
        BeginTableSearch(search, TlsSlot(ctx, kActorSquads));
    for (uint32_t entry; (entry = Call(ctx, base, sub_820A9460, walk)) != 0;)
    {
        // A group that is asleep doesn't wait for a turn: it starts again at 0 when it wakes up
        if (Load8(entry + 36) == 0)
        {
            Store16(entry + 38, 0);
            continue;
        }
        // Has it waited as long as the longest one did last time? Then this is the one, but only one each time
        if (Short(entry + 38) == int32_t(Load32(TlsSlot(ctx, kAi) + 24)) && !isDone)
        {
            const uint32_t clump = Load32(walk + 16);
            Call(ctx, base, sub_82555AA0, clump);
            Call(ctx, base, sub_82556788, clump);
            isDone = true;
            Store16(entry + 38, 0);
            continue;
        }
        const uint32_t waited = uint32_t(Short(entry + 38) + 1);
        Store16(entry + 38, waited);
        if (int16_t(waited) > int16_t(longest))
            longest = waited & 0xFFFF;
    }
    Store32(TlsSlot(ctx, kAi) + 24, uint32_t(int32_t(int16_t(longest))));
    return ctx.r3.u32;
})

// Prepares a group of things for drawing: sorts them, and puts those that look the same together, so that they can be drawn in one
// go.
//   In:  r3 the big list of everything that is drawn; r4 the group {.., +12 the first one, +16 how many, .., +24 how much room it
//        needs, +28 the first bundle, +32 how many, +36 the first place, +40 how many}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82231A40, draw_group_make_bundles, {
    // Parts of the list
    constexpr uint32_t kBundlesUsed = 38920, kPlacesUsed = 38924, kOrder = 38928;  // the order: 1024 shorts, then first and count
    constexpr uint32_t kBundleOf = 40988, kBundles = 43036, kMost = 1024;
    constexpr uint32_t kSameDistance = 0x82035544;  // 0.02
    const uint32_t list = ctx.r3.u32, group = ctx.r4.u32, order = list + kOrder;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    // Its bundles and places follow those of the group before
    Store32(group + 28, Load32(list + kBundlesUsed));
    Store32(group + 32, 0);
    Store32(group + 40, 0);
    Store32(group + 36, Load32(list + kPlacesUsed));
    // Sort the things of the group
    Store16(order + 2048, Load32(group + 12));
    Store16(order + 2050, Load32(group + 16));
    for (uint32_t i = 0; i < std::min<uint32_t>(Load16(order + 2050), kMost); ++i)
    {
        const uint32_t at = Load16(order + 2048) + i;
        Store16(order + at * 2, at);
    }
    if (Load16(order + 2050) >= 2)
        Call(ctx, base, sub_82163258, order + uint32_t(Load16(order + 2048)) * 2, uint32_t(Load16(order + 2050)), Load32(order + 2056),
             Load32(order + 2052));
    // Go through them in this order. What is the same as the first of a bundle belongs to it
    const auto End = [&] { return Load32(group + 12) + Load32(group + 16); };
    const auto Thing = [&](uint32_t which) { return list + which * 36; };  // {what, +4, +8 two distances, ..}
    for (uint32_t i = Load32(group + 12); i < End();)
    {
        const uint32_t start = i, bundle = (Load32(group + 32) + Load32(group + 28)) & 0xFFFF, first = Load16(order + i * 2);
        Store16(list + kBundleOf + first * 2, bundle);
        for (++i; i < End(); ++i)
        {
            const uint32_t which = Load16(order + i * 2), thing = Thing(which);
            const auto IsClose = [&](uint32_t at) {
                return ppc::Abs(Single(Real(thing + at) - Real(Thing(first) + at))) < Real(kSameDistance);
            };
            if (Load32(thing) != Load32(Thing(first)) || !IsClose(4) || !IsClose(8))
                break;
            Store16(list + kBundleOf + which * 2, bundle);
        }
        Store16(list + kBundles + bundle * 4, start);
        Store16(list + kBundles + bundle * 4 + 2, i - start);
        Store32(group + 32, Load32(group + 32) + 1);
    }
    // What the next group finds
    Store32(group + 40, Load32(group + 24));
    Store32(list + kBundlesUsed, Load32(group + 32) + Load32(list + kBundlesUsed));
    Store32(list + kPlacesUsed, Load32(list + kPlacesUsed) + Load32(group + 40));
    return ctx.r3.u32;
})

// An object that moves before all others in each tick, because things can stand on it and ride along (such as an elevator), is gone or doesn't do that
// any more: forgets it, and lets go of everything that rides on it.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821125F8, object_early_mover_remove, {
    constexpr uint32_t kEarlyMovers = 264, kHandles = 9728, kCount = 9856, kSize = 304;
    constexpr uint32_t kBodyBits = 0x0C, kIsBiped = 1;  // types of objects
    constexpr uint32_t kSearched = 17;                  // the types that can ride: characters and vehicles
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    if ((Load16(TagData(Load32(data)) + 2) >> 6 & 1) == 0)
        return object;
    const uint32_t movers = TlsSlot(ctx, kEarlyMovers);
    const int32_t count = int32_t(Load32(movers + kCount));
    int32_t which = 0;
    while (which < count && Load32(movers + kHandles + uint32_t(which) * 4) != object)
        ++which;
    if (which >= count)
        return object;
    GuestFrame frame(ctx, base, 176);
    // The last one takes its place in the list
    Store32(data + 172, Load32(data + 172) & ~1u);
    Store32(movers + kHandles + uint32_t(which) * 4, Load32(movers + kHandles + (Load32(movers + kCount) - 1) * 4));
    Call(ctx, base, sub_8258E5C0, movers + uint32_t(which) * kSize, 0u, kSize);
    Store32(movers + kCount, Load32(movers + kCount) - 1);
    // Go through all objects: what rides on it?
    const uint32_t search = frame.Address(12), request = frame.Address(32);
    BeginTableSearch(search, TlsSlot(ctx, h3::native::game::tls::kObjects));
    const auto Next = [&] { return Call(ctx, base, sub_820D61B0, search, 2u, kSearched, 1u); };
    for (uint32_t entry = Next(); entry != 0; entry = Next())
    {
        const uint32_t rider = Load32(search + 4), riderData = Data(ctx, rider);
        const uint32_t carrier = (Load32(riderData + 172) & 6) != 0 ? Load32(riderData + 164) : kNone;
        if (carrier != object)
            continue;
        const uint32_t type = ShiftBit(Load8(entry + 3));
        if ((type & kBodyBits) != 0 || (type & kIsBiped) != 0)
        {
            if ((type & kBodyBits) == 0 && Load8(riderData + 1218) == 3)
            {
                // A limp body that lay on it: it falls now
                Store8(request + 1, 0);
                Store32(request + 8, kNone);
                Store32(request + 4, motor_tasks::kBipedDeadForceAirborne);
                Store8(request, 1);
                Call(ctx, base, sub_8233E620, rider, request);
            }
            Call(ctx, base, sub_820E2F78, rider, 0u);
            Call(ctx, base, sub_820E2C20, rider);
        }
        Store32(riderData + 172, Load32(riderData + 172) & ~0xEu);
        Store32(riderData + 164, kNone);
    }
    return ctx.r3.u32;
})
