// Larger functions from many places: the time that the picture took, animations, damage and effects where things touch, what
// the player sees, and the first values of new objects.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/graphics_names.h"
#include "types/string_names.h"

#include <atomic>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_82080618);  // game_can_use_flashlights
PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_82089550);  // user_interface_shared_globals_get
PPC_EXTERN_FUNC(sub_820980E8);  // masked_entry_next
PPC_EXTERN_FUNC(sub_82098258);  // simulation_is_not_in_step
PPC_EXTERN_FUNC(sub_820995C8);  // vector3d_from_angles
PPC_EXTERN_FUNC(sub_82099650);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B150);  // transition_function_evaluate
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209C078);  // structure_cluster_get_portal_neighbors
PPC_EXTERN_FUNC(sub_8209CDC8);  // heap_current_lock_owned_by_thread
PPC_EXTERN_FUNC(sub_8209D600);
PPC_EXTERN_FUNC(sub_8209FB10);  // matrix4x3_inverse_transform_point
PPC_EXTERN_FUNC(sub_8209FF18);  // object_early_mover_transform_point
PPC_EXTERN_FUNC(sub_820A15C0);  // multiplayer_object_get_owner_player
PPC_EXTERN_FUNC(sub_820A2810);
PPC_EXTERN_FUNC(sub_820A2DC0);  // bitstream_write_finish
PPC_EXTERN_FUNC(sub_820A2EB0);
PPC_EXTERN_FUNC(sub_820A33D8);  // player_action_is_valid
PPC_EXTERN_FUNC(sub_820AA188);  // ai_task_actor_iterator_new
PPC_EXTERN_FUNC(sub_820AA338);  // ai_task_actor_iterator_next
PPC_EXTERN_FUNC(sub_820AC748);  // object_try_and_get_and_verify_type
PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position
PPC_EXTERN_FUNC(sub_820B1F00);
PPC_EXTERN_FUNC(sub_820B2C90);
PPC_EXTERN_FUNC(sub_820BF508);  // prop_reference_get_state
PPC_EXTERN_FUNC(sub_820C1300);  // reference_frame_point_to_local
PPC_EXTERN_FUNC(sub_820C14A8);
PPC_EXTERN_FUNC(sub_820C1CD0);  // actor_get_firing_pattern_properties
PPC_EXTERN_FUNC(sub_820C3C40);  // prop_has_vehicle
PPC_EXTERN_FUNC(sub_820C7F60);  // object_or_parent_is_hidden
PPC_EXTERN_FUNC(sub_820DB528);  // animation_state_initialize
PPC_EXTERN_FUNC(sub_820DCD10);  // record44_reset
PPC_EXTERN_FUNC(sub_820DCDF0);  // animation_state_export
PPC_EXTERN_FUNC(sub_820DF668);
PPC_EXTERN_FUNC(sub_820DF7D8);
PPC_EXTERN_FUNC(sub_820DF848);  // animation_state_holds
PPC_EXTERN_FUNC(sub_820E2C20);  // object_wake
PPC_EXTERN_FUNC(sub_820E3120);  // object_header_block_allocate
PPC_EXTERN_FUNC(sub_820E4140);
PPC_EXTERN_FUNC(sub_820E4318);  // object_function_override_get
PPC_EXTERN_FUNC(sub_820E4380);
PPC_EXTERN_FUNC(sub_820E83C0);  // vector3d_clamp_length
PPC_EXTERN_FUNC(sub_820ED798);  // animation_channel_start_playing
PPC_EXTERN_FUNC(sub_820F0660);
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_820F0D58);  // unit_update_boosting_flag
PPC_EXTERN_FUNC(sub_820F0E68);
PPC_EXTERN_FUNC(sub_820F25A0);  // matrix4x3_inverse
PPC_EXTERN_FUNC(sub_820F3788);
PPC_EXTERN_FUNC(sub_820F4318);  // object_placement_data_initialize
PPC_EXTERN_FUNC(sub_820F43C8);
PPC_EXTERN_FUNC(sub_820F7D68);  // vector3d_perpendicular
PPC_EXTERN_FUNC(sub_820FC560);
PPC_EXTERN_FUNC(sub_820FCF30);  // object_markers_get
PPC_EXTERN_FUNC(sub_820FD160);  // sound_play_impulse
PPC_EXTERN_FUNC(sub_82102240);
PPC_EXTERN_FUNC(sub_82103258);
PPC_EXTERN_FUNC(sub_82107118);  // impact_array_find
PPC_EXTERN_FUNC(sub_8210EBD8);  // biped_get_tick_velocities
PPC_EXTERN_FUNC(sub_8210F7E8);  // unit_get_damage_owner
PPC_EXTERN_FUNC(sub_8210FF20);  // object_get_attachment_marker
PPC_EXTERN_FUNC(sub_82115740);
PPC_EXTERN_FUNC(sub_8211D200);
PPC_EXTERN_FUNC(sub_82120F60);  // animation_begin_interpolation
PPC_EXTERN_FUNC(sub_82129C18);  // object_get_relative_velocities
PPC_EXTERN_FUNC(sub_82142720);
PPC_EXTERN_FUNC(sub_821469E0);
PPC_EXTERN_FUNC(sub_82147430);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_8214D200);
PPC_EXTERN_FUNC(sub_8214D2D0);  // device_set_word_11812
PPC_EXTERN_FUNC(sub_8214D2E8);
PPC_EXTERN_FUNC(sub_8214D5B0);
PPC_EXTERN_FUNC(sub_8214E9B8);
PPC_EXTERN_FUNC(sub_82153458);
PPC_EXTERN_FUNC(sub_821534C0);
PPC_EXTERN_FUNC(sub_82154188);
PPC_EXTERN_FUNC(sub_8215A430);
PPC_EXTERN_FUNC(sub_82165350);
PPC_EXTERN_FUNC(sub_82165520);  // cluster_get_nearest_portal_distance
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_82167CC8);
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168A20);  // device_set_stencil_enable
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_8216D438);
PPC_EXTERN_FUNC(sub_8216ED90);  // device_set_hi_stencil_bit_2
PPC_EXTERN_FUNC(sub_8216FA20);  // device_set_stencil_function
PPC_EXTERN_FUNC(sub_8216FA40);  // device_set_stencil_reference
PPC_EXTERN_FUNC(sub_8216FA58);  // device_set_stencil_depth_fail_operation
PPC_EXTERN_FUNC(sub_8216FA80);  // device_set_stencil_pass_operation
PPC_EXTERN_FUNC(sub_8216FAA0);  // device_set_stencil_fail_operation
PPC_EXTERN_FUNC(sub_8216FAC8);  // device_set_stencil_read_mask
PPC_EXTERN_FUNC(sub_8216FAE0);  // device_set_stencil_write_mask
PPC_EXTERN_FUNC(sub_8216FAF8);  // device_set_hi_stencil_bit_3
PPC_EXTERN_FUNC(sub_82174A28);
PPC_EXTERN_FUNC(sub_82174AC0);
PPC_EXTERN_FUNC(sub_8217A670);  // game_time_get_seconds
PPC_EXTERN_FUNC(sub_8217FD48);
PPC_EXTERN_FUNC(sub_821837B0);  // texture_cache_find
PPC_EXTERN_FUNC(sub_82192420);
PPC_EXTERN_FUNC(sub_821924C0);
PPC_EXTERN_FUNC(sub_82192880);
PPC_EXTERN_FUNC(sub_821950C8);
PPC_EXTERN_FUNC(sub_82196118);
PPC_EXTERN_FUNC(sub_821B6F48);  // ray_plane_intersection
PPC_EXTERN_FUNC(sub_821B9E60);  // value_list_append
PPC_EXTERN_FUNC(sub_821BBB58);  // object_rebuild_physics
PPC_EXTERN_FUNC(sub_821BCF20);  // havok_group_all_ready
PPC_EXTERN_FUNC(sub_821BD010);
PPC_EXTERN_FUNC(sub_821BFA40);
PPC_EXTERN_FUNC(sub_821BFE40);  // wide_string_copy_256
PPC_EXTERN_FUNC(sub_821BFEB8);  // wchar_string_copy_1024
PPC_EXTERN_FUNC(sub_8220D0E0);
PPC_EXTERN_FUNC(sub_8220D230);
PPC_EXTERN_FUNC(sub_8220D7C0);
PPC_EXTERN_FUNC(sub_8220ECA0);  // shader_set_constants
PPC_EXTERN_FUNC(sub_822210E8);  // bitstream_reset
PPC_EXTERN_FUNC(sub_82233D30);
PPC_EXTERN_FUNC(sub_82233E08);
PPC_EXTERN_FUNC(sub_82234020);
PPC_EXTERN_FUNC(sub_82234870);  // effect_release_attachments
PPC_EXTERN_FUNC(sub_82234B98);  // effect_detach_from_object
PPC_EXTERN_FUNC(sub_822355C0);  // effect_event_chain_delete
PPC_EXTERN_FUNC(sub_8223CC98);
PPC_EXTERN_FUNC(sub_8223E4B8);  // damage_response_start_for_users
PPC_EXTERN_FUNC(sub_822481A0);
PPC_EXTERN_FUNC(sub_8224D160);
PPC_EXTERN_FUNC(sub_822528B8);
PPC_EXTERN_FUNC(sub_82253A30);
PPC_EXTERN_FUNC(sub_82255B00);
PPC_EXTERN_FUNC(sub_8226D710);  // object_is_placed_in_forge
PPC_EXTERN_FUNC(sub_82274E80);
PPC_EXTERN_FUNC(sub_82275018);
PPC_EXTERN_FUNC(sub_822754E0);
PPC_EXTERN_FUNC(sub_82275580);  // weapon_is_empty_and_free
PPC_EXTERN_FUNC(sub_8228E350);
PPC_EXTERN_FUNC(sub_8228EF18);  // animation_state_part_get
PPC_EXTERN_FUNC(sub_822ACC78);
PPC_EXTERN_FUNC(sub_822AECB8);  // effect_get_next_step
PPC_EXTERN_FUNC(sub_822FA988);  // animation_channel_set_fraction
PPC_EXTERN_FUNC(sub_822FBC10);  // animation_channel_lacks_playback_flag_1
PPC_EXTERN_FUNC(sub_8231AC78);
PPC_EXTERN_FUNC(sub_8231C388);
PPC_EXTERN_FUNC(sub_8233F130);
PPC_EXTERN_FUNC(sub_82344910);
PPC_EXTERN_FUNC(sub_8234B8C0);  // weapon_definition_can_run_out
PPC_EXTERN_FUNC(sub_823503E8);
PPC_EXTERN_FUNC(sub_823BF538);
PPC_EXTERN_FUNC(sub_823D3CF8);
PPC_EXTERN_FUNC(sub_823D40F8);
PPC_EXTERN_FUNC(sub_82410250);
PPC_EXTERN_FUNC(sub_824574C0);
PPC_EXTERN_FUNC(sub_82457BA0);
PPC_EXTERN_FUNC(sub_8245A5F0);
PPC_EXTERN_FUNC(sub_8245A6E8);
PPC_EXTERN_FUNC(sub_8245AA78);
PPC_EXTERN_FUNC(sub_8245AD00);
PPC_EXTERN_FUNC(sub_82484D20);
PPC_EXTERN_FUNC(sub_8250CC18);  // reference_frame_find
PPC_EXTERN_FUNC(sub_8251E3B0);
PPC_EXTERN_FUNC(sub_8251E898);
PPC_EXTERN_FUNC(sub_825798C8);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825AB8C0);
PPC_EXTERN_FUNC(sub_8263B970);
PPC_EXTERN_FUNC(sub_8264B350);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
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
    using objects::TruncateToInt32;

    constexpr uint32_t kScenario = 0x827CFF08;  // where the address of the level's own data is
    constexpr uint32_t kGlobals = 0x827CF604;   // where the address of the game's own settings is
    constexpr uint32_t kBodies = 0x828C425C;    // where the address of the physics' table of bodies is
    constexpr uint32_t kMixes = 0x8281DAB8;     // how the graphics chip mixes what is drawn with what is there
    constexpr uint32_t kUpward = 0x8203AAE4;    // the direction straight up

    // For players: {.., +1412 0 plays, ..}, 12 bytes each
    constexpr uint32_t kSessions = 268;

    // Whole numbers with the nearest float
    double Float(int64_t value) { return Single(double(value)); }
    int32_t ToInt(double value) { return TruncateToInt32(value); }

    int32_t Half16(uint32_t value) { return int16_t(value); }

    uint32_t BodyOf(uint32_t data) { return Element(Load32(kBodies), Load32(data + 160), 144); }

    // What stands at a right angle to both directions
    void StoreCross(uint32_t to, double ax, double ay, double az, double bx, double by, double bz)
    {
        StoreFloat(to, Single(ay * bz - Single(az * by)));
        StoreFloat(to + 4, Single(az * bx - Single(ax * bz)));
        StoreFloat(to + 8, Single(ax * by - Single(ay * bx)));
    }

    // What an AI character knows about its target {.., +2 (short) how sure it is, ..}, or 0
    uint32_t TrackingOf(const PPCContext& ctx, uint32_t prop)
    {
        const uint32_t handle = Load32(prop + 20);
        if (handle == kNone)
            return 0;
        const uint32_t entry = TlsElement(ctx, kTrackings, handle, 256);
        return entry != 0 ? entry + 116 : 0;
    }
}

// How fast may a player's character go? The usual speed is 1. Who keeps pushing the stick all the way forward for some time gets
// faster (the game's settings call that "pegged").
//   In:  r3 the character
//   Out: f1 how many times as fast as usual
// (name unconfirmed)
H3_REPLACE_FLOAT(8236DDA0, player_get_run_speed, {
    const uint32_t data = Data(ctx, ctx.r3.u32), part = data + uint32_t(Short(data + 358));
    const double one = Real(kOne), none = Real(kZero), half = Real(kHalf);
    // No player controls it
    if (Load32(data + 380) == kNone)
        return one;
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +32 seconds until it begins, +36 seconds until the full speed, +40 how fast it is lost again, +44 the full speed}
    const uint32_t settings = Load32(Load32(kGlobals) + 264), player = TlsElement(ctx, kPlayers, Load32(data + 380), 880);
    // The player's entry counts ticks: +664 with the stick pushed all the way, +666 without
    const double ticks = Float(Short(TlsSlot(ctx, kGameTime) + 4)), without = Float(Short(player + 666));
    const int32_t begins = ToInt(Single(Real(settings + 32) * ticks + half));
    const uint32_t lost = uint32_t(ToInt(Single(without * Real(settings + 40) + half)));
    const int32_t passed = int32_t(uint32_t(Short(player + 664)) - lost);
    // The rules of a game can make a player faster or slower
    Call(ctx, base, sub_820F0660, player + 736);
    const double usual = ctx.f1.f64;
    double done = none;
    if (passed > begins)
    {
        // How much of the way to the full speed, 0 to 1. A curve makes it begin gently
        const int32_t takes = ToInt(Single(Real(settings + 36) * ticks + half));
        ctx.f1.f64 = ClampToUnit(Single(Float(int32_t(uint32_t(passed) - uint32_t(begins))) / Float(int32_t(uint32_t(takes) - 1))));
        Call(ctx, base, sub_8209B150, 1u);
        done = ctx.f1.f64;
        // Note that it runs
        if (done > none)
            Store16(part + 4, Load16(part + 4) | 2);
    }
    return Single(Single(Real(settings + 44) - one) * done + usual);
})

// Tells the graphics chip how to use its marks for points (stencil), for one of the renderer's three ways to do so.
//   In:  r3 which way (14, 15 or 16); r4 (byte) the mark
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82448E38, device_set_marks, {
    constexpr uint32_t kWay = 0x8281DAAC, kMark = 0x828086B7;
    const uint32_t way = ctx.r3.u32, mark = ctx.r4.u32 & 0xFF;
    // Set already: at most the mark itself is new
    if (way == Load32(kWay))
    {
        if (mark == Load8(kMark))
            return way;
        Store8(kMark, mark);
        return Call(ctx, base, sub_8216FA40, Load32(kDevice), mark);
    }
    // Remember the way and the mark, then tell the chip one setting after the other
    Store32(kWay, way);
    Store8(kMark, mark);
    const auto Set = [&](auto& function, uint32_t value) { return Call(ctx, base, function, Load32(kDevice), value); };
    if (way == 14)
    {
        // Notes the mark where something is drawn
        Set(sub_82168A20, 1);
        Set(sub_8216FA20, 7);
        Set(sub_8216FA40, mark);
        Set(sub_8216FA58, 0);
        Set(sub_8216FA80, 2);
        Set(sub_8216FAA0, 2);
        Set(sub_8216FAC8, 255);
        Set(sub_8216FAE0, 255);
    }
    else if (way == 15)
    {
        // Draws only where the mark is
        Set(sub_82168A20, 1);
        Set(sub_8216FA20, 2);
        Set(sub_8216FA40, mark);
        Set(sub_8216FA58, 0);
        Set(sub_8216FA80, 0);
        Set(sub_8216FAA0, 0);
        Set(sub_8216FAC8, 255);
        Set(sub_8216FAE0, 0);
    }
    else if (way == 16)
    {
        // Both, each with its own bits
        Set(sub_82168A20, 1);
        Set(sub_8216FA20, 6);
        Set(sub_8216FAC8, 31);
        Set(sub_8216FAE0, 224);
        Set(sub_8216FA80, 2);
        Set(sub_8216FAA0, 0);
        Set(sub_8216FA58, 0);
    }
    else
        // Another way: only the mark itself
        return Set(sub_8216FA40, mark);
    Set(sub_8216FAF8, 0);
    Set(sub_8216ED90, 0);
    return Set(sub_8216FA40, mark);
})

// Gives a creature that the physics move its first contact: finds one that it has already, or makes a new one.
//   In:  r3 {the object, ..}; r4 what is touched {.., +28 a direction, +40 another, +52, +56 (byte) it moves}; r5 where; r7 a
//        byte; f1 a number
//   Out: r3 the contact, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82579700, body_begin_contact, {
    constexpr uint32_t kContacts = 260;
    const uint32_t owner = ctx.r3.u32, touched = ctx.r4.u32, point = ctx.r5.u32, byte = ctx.r7.u32;
    const double number = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t body = BodyOf(Data(ctx, Load32(owner)));
    // Do the two touch already?
    uint32_t contact = Call(ctx, base, sub_82107118, body, touched, 0u);
    if (contact == kNone)
    {
        // None yet: is there still room for one?
        Call(ctx, base, sub_82115740, touched + 28, 1u);
        const double size = ctx.f1.f64;
        Call(ctx, base, sub_825798C8, owner, Load32(touched + 52), uint32_t(Load8(touched + 56)));
        ctx.f1.f64 = size;
        if (!True(Call(ctx, base, sub_82255B00, body, ctx.r4.u32, kNone)))
            return kNone;
        contact = Call(ctx, base, sub_822481A0, touched, 1u);
        const uint32_t entry = TlsElement(ctx, kContacts, contact, 180);
        Call(ctx, base, sub_821B9E60, body, contact);
        Store16(entry + 12, Load16(entry + 12) + 1);
        if (contact == kNone)
            return contact;
    }
    const uint32_t entry = TlsElement(ctx, kContacts, contact, 180);
    // The thing moves, so the physics keep the numbers up to date
    if (Load8(touched + 56) != 0)
        return contact;
    // Note where and in which direction they touch
    Copy(entry + 112, touched + 40, 12);
    StoreFloat(entry + 84, Real(kZero));
    StoreFloat(entry + 88, number);
    Copy(entry + 124, touched + 28, 12);
    Copy(entry + 100, point, 12);
    Store8(entry + 19, byte);
    return contact;
})

// Writes down for another console (or for a film) how a player's character looks and what it did, and remembers it.
//   In:  r3 {which player, +4 its text, +8 kind, .., +28 the session, .., +36 when, +40 what was written, .., +156 which}; r4 what
//        to write; r5 kept with it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A25C0, player_state_write, {
    constexpr uint32_t kSize = 116;
    const uint32_t request = ctx.r3.u32, what = ctx.r4.u32, which = ctx.r5.u32, kind = Load32(request + 8);
    GuestFrame frame(ctx, base, 528);
    // In a game over the network, the look and the name go to all others through the session
    if (kind == 1 || kind == 2)
    {
        // Look for the part of the session that has the players' looks and names
        const uint32_t foundAt = frame.Address(0), wanted = frame.Address(8), look = frame.Address(256), name = frame.Address(176);
        Store32(foundAt, 0);
        Store32(wanted + 4, 0);
        Store32(wanted, 10);
        Call(ctx, base, sub_820980E8, Load32(request + 28), wanted, foundAt);
        const uint32_t found = Load32(foundAt), shared = found != 0 ? Load32(found + 12) + 16664 : 0;
        const bool hasLook = True(Call(ctx, base, sub_82410250, request, what, 1u, look));
        const bool hasName = True(Call(ctx, base, sub_823D40F8, Load32(request + 4), name));
        if (shared != 0)
        {
            const uint32_t player = Load32(request);
            // Copy it, and set the player's bit: the session sends whatever has its bit set
            if (hasLook)
            {
                Call(ctx, base, sub_8258E090, shared + 24 + player * 76, look, 76u);
                Store32(shared + 16, Load32(shared + 16) | ShiftBit(player));
            }
            if (Load32(request + 8) == 1 && hasName)
            {
                Call(ctx, base, sub_8258E090, shared + (player + 36) * 72, name, 72u);
                Store32(shared + 2584, Load32(shared + 2584) | ShiftBit(player));
            }
        }
    }
    // A stream {buffer, +4 its end, +8 its size, +12 mode, ..} into which the bits go
    const uint32_t stream = frame.Address(16), buffer = frame.Address(336);
    Store32(stream + 12, 1);
    Store32(stream, buffer);
    Store32(stream + 4, buffer + kSize);
    Store32(stream + 8, kSize);
    Call(ctx, base, sub_822210E8, stream, 0u);
    const uint32_t begin = Load32(stream);
    Store32(stream + 12, 1);
    Store32(stream + 16, 1);
    for (const uint32_t at : {24u, 28u, 52u})
        Store32(stream + at, 0);
    Store8(stream + 20, 0);
    Store32(stream + 44, begin);
    Store32(stream + 48, 0);
    Store64(stream + 32, 0);
    Store32(stream + 40, 0);
    Store32(stream + 152, 0);
    Store32(stream + 156, 0);
    // Write the state in as few bits as possible, then close the stream
    Call(ctx, base, sub_820A2810, stream, what);
    Call(ctx, base, sub_820A2DC0, stream, 0u);
    // Read it back at once: so it is as inexact here as it will be for the others
    Call(ctx, base, sub_822210E8, stream, 3u);
    const uint32_t result = Call(ctx, base, sub_820A2EB0, stream, request + 40);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    Store32(request + 156, which);
    Store32(request + 36, now);
    return result;
})

// Gets what another console wrote about a player's character, if it isn't too old.
//   In:  r3 as for player_state_write; r4 where to put it, 116 bytes; r5 where to put which one it is
//   Out: r3 (bool) there is something
// (name unconfirmed)
H3_REPLACE_INT(820A5428, player_state_read, {
    constexpr uint32_t kTooOld = 0x82808BE0;
    const uint32_t request = ctx.r3.u32, out = ctx.r4.u32, whichOut = ctx.r5.u32, state = request + 40;
    GuestFrame frame(ctx, base, 288);
    // Kind 4 or 5: the state comes from another console
    if (Load32(request + 8) - 4 <= 1)
    {
        const uint32_t session = Load32(request + 28), kind = Load32(session + 8);
        uint32_t found = 0;
        // Where the session keeps it depends on how this console takes part
        if (kind != 4 && kind != 6 && kind != 8)
            found = Call(ctx, base, sub_823BF538, session, request + 20);
        else
        {
            const uint32_t foundAt = frame.Address(0), wanted = frame.Address(8);
            Store32(foundAt, 0);
            Store32(wanted + 4, 0);
            Store32(wanted, 10);
            Call(ctx, base, sub_820980E8, session, wanted, foundAt);
            found = Load32(foundAt);
        }
        if (const uint32_t shared = found != 0 ? Load32(found + 12) + 16664 : 0; shared != 0)
        {
            // One bit for each player says whether there is something new
            const uint32_t player = Load32(request), waiting = Load32(shared + 20), bit = ShiftBit(player);
            if ((waiting & bit) != 0)
            {
                const uint32_t packed = frame.Address(16), unpacked = frame.Address(96);
                Call(ctx, base, sub_8258E090, packed, shared + 24 + player * 76, 76u);
                Store32(shared + 20, waiting & ~bit);
                Call(ctx, base, sub_823D3CF8, packed, unpacked);
                Call(ctx, base, sub_8258E090, state, unpacked, 116u);
                Store32(request + 156, 0);
                Store32(request + 36, Load32(TlsSlot(ctx, kGameTime) + 12));
            }
        }
    }
    // Nothing ever came
    if (Load32(request + 8) == 2 || Load32(request + 36) == kNone)
        return 0;
    const uint32_t time = TlsSlot(ctx, kGameTime);
    // How many seconds old is it? An old state is worse than none
    const double age = Single(Float(int32_t(Load32(time + 12) - Load32(request + 36))) * Real(time + 8));
    if (!(age < Real(kTooOld)) || !True(Call(ctx, base, sub_820A33D8, state, state)))
        return 0;
    Call(ctx, base, sub_8258E090, out, state, 116u);
    Store32(whichOut, Load32(request + 156));
    return 1;
})

// Whether an actor takes cover, because its enemy shoots from so far away that it can't do anything against it.
//   In:  r3 actor; r4 the state of the cover behavior {+12 and +13 how, +16 which impulse it comes from}
//   Out: r3 = 66 (self_preservation, which leads to cover), or NONE
// (name from the game's own list of behaviors: "unassailable_enemy_cover")
H3_REPLACE_INT(820C3A78, impulse_unassailable_enemy_cover, {
    const uint32_t handle = ctx.r3.u32, out = ctx.r4.u32, target = Load32(Actor(ctx, handle) + 1196);
    // It has no target, or that one isn't in a vehicle
    if (target == kNone || !True(Call(ctx, base, sub_820C3C40, target)))
        return kNone;
    const uint32_t prop = TlsElement(ctx, kProps, target, 60), tracking = TrackingOf(ctx, prop);
    if (tracking == 0)
        return kNone;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t farAt = frame.Address(0);
    // How far does it look for a fight at most?
    const auto IsFarther = [&](uint32_t who) {
        StoreFloat(farAt, Real(kZero));
        Call(ctx, base, sub_8211D200, who, 0u, 0u, farAt);
        return Real(prop + 52) > Real(farAt);
    };
    const bool farther = IsFarther(handle);
    const auto NothingToFear = [&] {
        if (Short(tracking + 2) >= 9 && Byte(tracking + 52) <= 1)
            return true;
        // The lowest four bits, as a number with a sign
        if (int32_t(uint32_t(Load8(prop + 30)) << 28) > 0x10000000 || !farther || Byte(tracking + 52) > 1)
            return false;
        return Load8(Call(ctx, base, sub_820AF9F0, prop) + 104) != 0;
    };
    if (!NothingToFear())
        return kNone;
    // If the target is an AI character itself: does that one look farther?
    if (const uint32_t other = Load32(TlsElement(ctx, kTargets, Load32(prop + 12), 196) + 36); other != kNone && IsFarther(other))
        return kNone;
    // Yes. Note why: because of this impulse, number 77
    Store8(out + 12, 4);
    Store8(out + 13, 8);
    Store16(out + 16, behaviors::kUnassailableEnemyCover);
    return behaviors::kSelfPreservation;
})

// What the game does at the end of each picture: measures the time, shows the picture, and counts it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82142558, frame_end, {
    constexpr uint32_t kTimes = 0x830EA1A0, kSlowPictures = 0x831AA408, kPicture = 0x8273A188, kFrame = 312, kShown = 472;
    constexpr uint32_t kProfile = 0x8203E09C, kPictures = 0x8294CA9C;
    const uint32_t profile = Call(ctx, base, sub_82142720, kProfile, 281u);
    // The times of this picture, 8 bytes each
    const uint32_t times = TlsSlot(ctx, kFrame);
    Store64(kTimes + 4872, Load64(times + 40));
    Store64(kTimes + 4880, Load64(times + 40));
    Store64(kTimes + 4888, Load64(times + 48));
    Store64(kTimes + 4896, Load64(times + 56));
    Store64(kTimes + 4904, Call(ctx, base, sub_82080608));
    Call(ctx, base, sub_8220D0E0);
    // After more than fifty late pictures in a row, one isn't shown
    bool show = true;
    uint32_t slow = Load32(kSlowPictures);
    if (int32_t(slow) > 50)
    {
        show = false;
        slow = 0;
    }
    ++slow;
    if (int32_t(uint32_t(Load64(kTimes + 4904)) - uint32_t(Load64(kTimes + 4896))) <= 10)
        slow = 0;
    Store32(kSlowPictures, slow);
    if (show)
    {
        show = True(Call(ctx, base, sub_821469E0));
        if (show)
        {
            // While a level is loaded, or when a film stands still, there is nothing new to show
            const bool standsStill = !True(Call(ctx, base, sub_82080618)) || Load32(TlsSlot(ctx, kGame) + 4) == 0 ||
                                     True(Call(ctx, base, sub_82098258));
            if (!standsStill)
                Call(ctx, base, sub_8220D7C0);
            else
                Call(ctx, base, sub_8220D230, 1u, 0u);
        }
        // Counts the pictures, except the ones that were left out for being late
        Store32(kPicture, Load32(kPicture) + 1);
    }
    Store64(kTimes + 4912, Call(ctx, base, sub_82080608));
    uint32_t result = Call(ctx, base, sub_82192420, profile);
    // A picture that wasn't shown keeps what was added up so far
    if (!show)
        return result;
    const uint64_t shownAt = Load64(TlsSlot(ctx, kFrame) + 32);
    Call(ctx, base, sub_8209CDC8, kPictures);
    Call(ctx, base, sub_821924C0, Whole{shownAt});
    result = Call(ctx, base, sub_82192880);
    // Begin to add up anew
    const uint32_t shown = TlsSlot(ctx, kShown);
    for (const uint32_t at : {4u, 8u, 12u})
        StoreFloat(shown + at, Real(kZero));
    Store32(shown, 0);
    Store32(shown + 16, 0);
    return result;
})

// A new object with a motor (a character, a vehicle, a creature): reserves room for what it does, and it does nothing yet.
//   In:  r3 object; r5 where to note that it failed
//   Out: r3 (bool) it worked
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(823532C0, motor_new, {
    constexpr uint32_t kTypes = 0x8273E2DC;  // for each type of object, the address of its description
    const uint32_t object = ctx.r3.u32, failedAt = ctx.r5.u32, data = Data(ctx, object);
    // Each type of object says how much room it needs
    const uint32_t type = Load32(kTypes + uint32_t(Byte(data + 154)) * 4), rooms = Load32(type + 24);
    const auto Reserve = [&](uint32_t where, uint32_t size, uint32_t step) {
        return True(Call(ctx, base, sub_820E3120, object, where, size, step));
    };
    const bool works = Reserve(352, uint32_t(Half16(uint32_t(Short(rooms)) * 28)), 2) &&
                       Reserve(356, Load16(rooms + 2), Load16(rooms + 4)) && Reserve(360, 108, 2);
    if (!works)
    {
        Store8(failedAt, 1);
        return 0;
    }
    const uint32_t state = data + uint32_t(Short(data + 358)), slots = data + uint32_t(Short(data + 354));
    // It is in no state yet, and nothing is in its slots (types/motor_names.h explains both)
    Store32(state, kNone);
    Store16(state + 4, 0);
    for (int32_t i = 0; i < Short(Load32(type + 24)); i = Half16(uint32_t(i) + 1))
    {
        const uint32_t slot = slots + uint32_t(i) * 28;
        for (uint32_t at = 0; at <= 8; at += 4)
            Store32(slot + at, kNone);
        Store16(slot + 24, 0);
        Store8(slot + 12, 0);
    }
    const uint32_t last = data + uint32_t(Short(data + 362));
    Call(ctx, base, sub_8258E5C0, last, 0u, 108u);
    for (const uint32_t at : {12u, 16u, 24u, 60u})
        Store32(last + at, kNone);
    Store32(last + 96, 0);
    Store32(last + 92, 0xFFFF);
    Store8(last + 96, 0);
    return 1;
})

// Steers a Ghost and the like (vehicles of the kind "alien scout"): the angle that it leans or turns by follows the one that the
// driver wants, a step in each tick.
//   In:  r3 its state {.., +12 the angle that is wanted, .., +24 the angle that it has}; r4 the vehicle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82371320, alien_scout_update_steering, {
    constexpr uint32_t kLeast = 0x82022DBC, kSigns = 0x820585D0, kFastest = 0x8279DCF4;
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, data = Data(ctx, vehicle);
    const uint32_t settings = Load32(TagData(Load32(data)) + 824);
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_820F0D58, vehicle, 0u);
    ctx.f2.f64 = Real(data + 500);
    ctx.f1.f64 = Real(data + 496);
    for (const uint32_t at : {44u, 36u, 28u, 4u})
        Store32(frame.Address(at), 0);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    // How much does the driver steer, and how fast is it?
    Call(ctx, base, sub_820F0E68, vehicle, data + 96, data + 108, vehicle, data, settings, 0u, 0u);
    const double wanted = ctx.f1.f64;
    StoreFloat(state + 12, wanted);
    const double one = Real(kOne), least = Real(kLeast), speed = Real(settings + 108);
    // How fast it follows: 1 less what the settings say, but between a smallest number and 1
    double share = Single(one - Real(settings + 104));
    share = !(share > least) ? least : !(share < one) ? one : share;
    // A step in that direction, but not more than the settings (or the usual number, if they have none) allow
    const double before = Real(state + 24), change = Single(wanted - before), tooSmall = Single(speed - Real(kAlmostNothing));
    const double most = Real(kSigns + (tooSmall < Real(kZero) ? 0 : 4)) >= 0 ? speed : Real(kFastest);
    double step = -most;
    const double atLeast = change > step ? change : step;
    // (kept between minus the most and the most)
    if (!(atLeast < most))
        step = most;
    else if (change > step)
        step = change;
    const double strong = Single(step * share + before);
    StoreFloat(state + 24, strong);
    // While its cover opens (96) or closes (97), as far as that is
    const uint32_t own = Data(ctx, vehicle), animation = own + uint32_t(Short(own + 336));
    uint32_t result = animation;
    double open = one;
    if (const uint32_t which = Load32(animation + 144); which == names::kOpening || which == names::kClosing)
    {
        result = Call(ctx, base, sub_8228EF18, animation);
        open = which == names::kOpening ? Single(one - ctx.f1.f64) : ctx.f1.f64;
    }
    StoreFloat(state + 24, Single(strong * open));
    return result;
})

// An animation that a unit was told to play is over. If it was that of its death: lets it lie there, or the physics take over.
//   In:  r3 the character
//   Out: r3 (bool) it goes on
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82391248, motor_task_custom_animation_ended, {
    constexpr uint32_t kFallSpeed = 0x820242D4;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), state = data + uint32_t(Short(data + 358));
    const uint32_t animation = data + uint32_t(Short(data + 336)), bitsAt = animation + 128;
    const uint32_t bits = Load16(Call(ctx, base, sub_82102240, object) + 12);
    // It isn't over yet
    if ((bits >> 14 & 1) == 0)
        return 1;
    // The physics don't take over: it stays as the animation has left it
    if (Load8(state + 9) == 0)
    {
        if ((bits >> 1 & 1) != 0)
            return 0;
        const uint32_t more = Load16(data + uint32_t(Short(data + 1018)));
        Store16(bitsAt, Load16(bitsAt) | 1);
        if ((more >> 10 & 1) != 0)
            Store8(state + 8, 1);
        return 1;
    }
    Store16(bitsAt, Load16(bitsAt) | 1);
    const uint32_t entry = ObjectEntry(ctx, object);
    if (Load8(entry + 3) == 0)
    {
        // A creature on two legs: from now on it falls like a thing
        const uint32_t own = Load32(entry + 12), fall = state + 12;
        Store16(own + 1096, Load16(own + 1096) | 2048);
        Store16(own + 1096, Load16(own + 1096) | 4096);
        Copy(fall, kZeroVector, 12);
        Call(ctx, base, sub_8210EBD8, object, fall, 0u);
        ctx.f1.f64 = Real(kFallSpeed);
        Call(ctx, base, sub_820E83C0, fall);
    }
    // From here on for every type of object, not only for the first
    if (object != kNone)
    {
        const uint32_t its = Data(ctx, object);
        Store32(its + 276, Load32(its + 276) | 128);
        Call(ctx, base, sub_820E2C20, object);
    }
    // Its animation stands still
    const uint32_t now = Data(ctx, object), still = now + uint32_t(Short(now + 336));
    StoreFloat(still + 104, Real(kZero));
    StoreFloat(still + 108, Real(kZero));
    Store16(still + 114, 0);
    Call(ctx, base, sub_820E2C20, object);
    Store8(state + 8, 1);
    return 1;
})

// Draws the fog that a player sees whose eyes are under water. Reads the finished picture and the depths, and draws over all.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244BD40, underwater_fog_draw, {
    constexpr uint32_t kActive = 0x82825D8C, kNumbers = 0x82825D7C;
    // Not under water
    if (Load32(kActive) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    DrawCloser(ctx, base);
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 0u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    // Numbers for the shaders {which place, how many times four, where they are}
    Call(ctx, base, sub_8220ECA0, 213u, 4u, 0x830F5CE0u);
    Call(ctx, base, sub_8220ECA0, 218u, 1u, 0x827E7CB0u);
    Call(ctx, base, sub_8220ECA0, 219u, 1u, kNumbers - 2112);
    Call(ctx, base, sub_8220ECA0, 220u, 1u, kNumbers + 12);
    Call(ctx, base, sub_8220ECA0, 221u, 1u, kNumbers);
    // Which pictures they read
    Call(ctx, base, sub_8216D438, shaders::kWaterRipple, vertex_types::kRipple, 0u, entry_points::kShadowApply);
    for (uint32_t i = 0; i < 2; ++i)
    {
        Call(ctx, base, sub_8217FD48, i, i == 0 ? surfaces::kAccumLDR : surfaces::kDepthStencil);
        Call(ctx, base, sub_82167BE0, i, 1u, 1u, 1u);
        Call(ctx, base, sub_82167CC8, i, 2u);
    }
    return Call(ctx, base, sub_8214E9B8, 6u, 0u, 1u);
})

// The text of one line of the list of players in a lobby.
//   In:  r3 the list {.., +280 lines, 360 bytes each {kind: 0 = a player, 1 = found, 2 = looked for, 3 = free,
//        .., +60 (byte) 1 = an Elite, .., +78 the service tag, .., +224 the name}, .., +6040 how many};
//        r4 which line; r5 the number of the text; r6 where to put it
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(824E96D0, lobby_line_get_text, {
    constexpr uint32_t kFormat = 0x820512F4;
    const uint32_t list = ctx.r3.u32, which = ctx.r4.u32, text = ctx.r5.u32, out = ctx.r6.u32;
    // There is no such line
    if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(list + 6040)))
        return 0;
    const uint32_t line = list + which * 360 + 280, kind = Load32(line);
    // The menus' own texts, or kNone
    const auto Texts = [&] {
        const uint32_t menus = Call(ctx, base, sub_82089550);
        return menus != 0 ? Load32(menus + 28) : kNone;
    };
    // The name of the player
    if (text == names::kPlayerName && kind == 0)
    {
        Call(ctx, base, sub_821BFEB8, out, line + 224);
        return 1;
    }
    // A text that is the same for all lines of this kind: take it from the menus' texts, in the player's language
    if ((text == names::kPressAToJoin && kind == 3) || (text == names::kLookingForPlayer && kind == 2) || (text == names::kPlayerFound && kind == 1))
    {
        Store16(out, 0);
        if (const uint32_t texts = Texts(); texts != kNone)
            Call(ctx, base, sub_821BFA40, texts, text, out);
        return 1;
    }
    if (text != names::kServiceTag || kind != 0)
        return 0;
    // The service tag, put into another text: it differs between Spartans and Elites
    GuestFrame frame(ctx, base, 2592);
    const uint32_t name = frame.Address(0), format = frame.Address(512);
    const uint32_t formatText = Load8(line + 60) == 1 ? names::kDervish : names::kMasterchief;
    Store16(format, 0);
    const uint32_t texts = Texts(), found = texts != kNone ? Call(ctx, base, sub_821BFA40, texts, formatText, format) : 0;
    if (!True(found))
        return found;
    Store16(name, 0);
    Call(ctx, base, sub_821BFE40, name, line + 78);
    Call(ctx, base, sub_82484D20, out, kFormat, format, name);
    return 1;
})

// Mixes the two sets of sixteen numbers that something has, such as a color or a light before and after.
//   In:  r3, r4 which ones; r5 where to put the sixteen numbers; f1 how much of the second set
//   Out: r3 (bool) there are some
// (name unconfirmed)
H3_REPLACE_INT(820C1B00, sets_mix, {
    const uint32_t out = ctx.r5.u32;
    const double second = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +16 how many sets, +20 where they are}
    const uint32_t sets = Call(ctx, base, sub_820C1CD0, ctx.r3.u32, ctx.r4.u32);
    if (sets == 0 || int32_t(Load32(sets + 16)) <= 0)
        return 0;
    const uint32_t from = Load32(sets + 20);
    // Only one set: nothing to mix
    if (int32_t(Load32(sets + 16)) < 2)
    {
        Call(ctx, base, sub_8258E090, out, from, 64u);
        return 1;
    }
    const double first = Single(Real(kOne) - second);
    double mixed[16];
    for (uint32_t i = 0; i < 16; ++i)
    {
        const double a = Real(from + i * 4), b = Real(from + 64 + i * 4);
        mixed[i] = i == 0 ? Single(b * second + Single(a * first)) : Single(a * first + Single(b * second));
    }
    for (uint32_t i = 0; i < 16; ++i)
        StoreFloat(out + i * 4, mixed[i]);
    return 1;
})

// One step of a character's animations: the one that plays for a moment (such as when it is hit) on top of the usual one.
//   In:  r3 the animations {the usual one, .., +52 the other one, .., +102 (byte) bits}; r4 to r8 passed on
//   Out: r3 (bool) something changed that others should know
// (name unconfirmed)
H3_REPLACE_INT(820D6D80, animations_step, {
    constexpr uint32_t kBlendTime = 0x8202AEE0;
    const uint32_t usual = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, d = ctx.r7.u32, e = ctx.r8.u32;
    const uint32_t other = usual + 52;
    uint32_t result = 0;
    // Move on the one that can be seen
    if (AnimationIsPlaying(other))
        result = Call(ctx, base, sub_820DF7D8, usual, other, a, b);
    else if (AnimationIsPlaying(usual))
        result = Call(ctx, base, sub_820DF7D8, usual, usual, a, b);
    // Only the usual one: that is all
    if (!AnimationIsPlaying(other))
        return result;
    // Bits 2 and 4: it must end now. Otherwise only when it is over
    const uint32_t bits = Load8(usual + 102);
    if ((bits & 4) == 0 && (bits & 2) == 0 && True(Call(ctx, base, sub_820DF848, other)))
        return result;
    if (True(Call(ctx, base, sub_822FBC10, other)))
    {
        // Go over to the usual one slowly
        ctx.f1.f64 = Real(kBlendTime);
        Call(ctx, base, sub_82120F60, usual, ctx.r4.u32, c, d, e);
        result = 1;
    }
    // Now it is gone
    Call(ctx, base, sub_820DB528, other);
    if (AnimationIsPlaying(usual) && (Load16(usual + 12) & 1) != 0)
    {
        Store8(usual + 50, Load8(usual + 50) & 0xFE);
        return 1;
    }
    return result;
})

// Changes some of an object's numbers for its look (such as its armor's colors) at once.
//   In:  r3 {.., +16 (byte) how many there are, .., +20 the numbers, 12 bytes each {.., +4 now, +8 wanted}}; r4 the changes
//        {(byte) how many, +4 where they are, 8 bytes each {(byte) which, +4 the number}}; r5 (bool) also what they are now
//   Out: r3 = 0, or the console's number for a wrong argument
// (name unconfirmed)
H3_REPLACE_INT(82139F10, numbers_change, {
    constexpr uint32_t kWrongArgument = 0x80070057;
    const uint32_t numbers = ctx.r3.u32, changes = ctx.r4.u32, atOnce = ctx.r5.u32;
    // The sound's own thread reads these numbers
    TakeSharedLock(ctx, base);
    for (uint32_t i = 0; i < Load8(changes); i = (i + 1) & 0xFF)
    {
        const uint32_t change = Load32(changes + 4) + i * 8, which = Load8(change);
        // There is no such number. (The original gives the lock back twice here)
        if (which >= Load8(numbers + 16))
        {
            GiveSharedLockBack(ctx, base, 0);
            GiveSharedLockBack(ctx, base, 0);
            return kWrongArgument;
        }
        const uint32_t number = Load32(numbers + 20) + which * 12;
        const double value = Real(change + 4);
        StoreFloat(number + 8, value);
        if (True(atOnce))
            StoreFloat(number + 4, value);
    }
    GiveSharedLockBack(ctx, base, 0);
    return 0;
})

// Sets which small program (shader) the graphics chip runs for each corner of what is drawn, with the numbers that belong to it.
//   In:  r3 the chip's state; r4 the shader {bits, .., +8 when it was used last, .., +872 {.., +20 where its numbers begin}}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214D2E8, device_set_vertex_shader, {
    const uint32_t device = ctx.r3.u32, shader = ctx.r4.u32;
    // The chip must be told about the new one
    if (shader != 0)
        Store64(device + 16, Load64(device + 16) | 0x80000);
    // Remember when the old one was used last: its memory may only be given away after that
    const uint32_t last = Load32(device + 12688), result = last != 0 ? NoteShaderUse(ctx, base, device, last) : device;
    const uint32_t bits = Load8(device + 10942);
    Store32(device + 12688, shader);
    Store8(device + 10942, bits & 0x7F);
    if (shader == 0 || shader + 872 == 0 || Load32(shader + 892) == 0)
        return result;
    return SetShaderNumbers(ctx, base, device, device, shader + 872 + Load32(shader + 892), result);
})

// How far is it for a sound from a point to another part of the level, through all rooms between them? Looks at each room next to
// that part, and from there on.
//   In:  r3 the part where the way begins {(byte) which piece of the level, (byte) which part of it}; r4 the point; r5 where to
//        note for each part from which one it was reached; r6 the part where it ends
//   Out: f1 how far
// (name unconfirmed)
H3_REPLACE_FLOAT(82165350, sound_way_length, {
    // For each thread a table: {.., +4 the number of this search, +8 for each part the last search that was there}
    constexpr uint32_t kSearch = 116, kSearches = 0x82A18D30, kSearchSize = 50196, kNeighbors = 0x8274B794;
    const uint32_t from = ctx.r3.u32, point = ctx.r4.u32, reached = ctx.r5.u32, to = ctx.r6.u32;
    const int32_t piece = int8_t(to >> 8);
    const uint32_t part = to & 0xFF;
    // The straight way. In the same part there is nothing between, so it doesn't count
    double shortest;
    if (int8_t(from >> 8) == piece && (from & 0xFF) == part)
        shortest = Real(kZero);
    else
    {
        Call(ctx, base, sub_82165520, point, to);
        shortest = ctx.f1.f64;
    }
    // Each room is looked at only once in a search. Otherwise it would walk in circles forever
    const auto Table = [&] { return kSearches + TlsSlot(ctx, kSearch) * kSearchSize - kSearchSize; };
    const auto Number = [](int32_t which, uint32_t its) { return uint32_t(which) * 256 + its; };
    const uint32_t number = Number(piece, part), table = Table();
    Store32(table + (number + 2) * 4, Load32(table + 4));
    // Has it any openings to other rooms?
    const uint32_t level = Load32(Load32(Load32(kScenario) + 24) + uint32_t(piece) * 108 + 12);
    if (int32_t(Load32(Load32(TagData(level) + 184) + part * 220 + 160)) <= 0)
        return shortest;
    GuestFrame frame(ctx, base, 192);
    const uint32_t list = frame.Address(16);  // {how many, +4 the parts, 2 bytes each}
    Store32(list, 0);
    if (!True(Call(ctx, base, sub_8209C078, Load32(kNeighbors), to, 0u, list)))
        return shortest;
    const int32_t count = int32_t(Load32(list));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t next = Load16(list + 4 + uint32_t(i) * 2), its = Number(int8_t(next >> 8), next & 0xFF), now = Table();
        if (Load32(now + (its + 2) * 4) == Load32(now + 4))
            continue;  // this search was there already
        Store32(reached + its * 4, Load32(reached + number * 4));
        Call(ctx, base, sub_82165350, from, point, reached, next);
        if (ctx.f1.f64 < shortest)
            shortest = ctx.f1.f64;
    }
    return shortest;
})

// Finds the animations that are mixed with the one that plays, for its weapon and its state, and starts it with them.
//   In:  r3 {.., +124 the tag, ..}; r4 the animation; r5, r6 passed on
//   Out: r3 (bool) it plays
// (name unconfirmed)
H3_REPLACE_INT(8228E4C8, animation_play_mixed, {
    const uint32_t control = ctx.r3.u32, animation = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32;
    if (!AnimationIsPlaying(animation))
        return 0;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    // {the tag, +4, +8 the animation's number, .., +14 (byte), .., +28 two others, 4 bytes each {number, +2}, .., +36 how strong}
    const uint32_t found = frame.Address(0), mixed = frame.Address(16);
    const auto Find = [&](uint32_t number) {
        return Call(ctx, base, sub_8228E350, found, control, number, Load32(mixed + 4), uint32_t(Byte(mixed + 14)), a, b);
    };
    // What plays now? Look for the same animation again, for the weapon and state of this moment
    Call(ctx, base, sub_820DCD10, mixed);
    Call(ctx, base, sub_820DCDF0, animation, mixed);
    const uint32_t number = Load32(mixed + 8);
    Store32(mixed, Load32(control + 124));
    Store32(mixed + 8, Load32(Find(number)));
    const double none = Real(kZero);
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t at = mixed + 30 + i * 4;
        if (Load16(at) >= 0x8000)
            continue;
        const uint32_t its = Find(Load32(at - 2)), second = Load16(its + 2), first = Load16(its);
        Store16(at, second);
        Store16(at - 2, first);
        if (second >= 0x8000)
            StoreFloat(at + 6, none);  // there is none, so it doesn't count
    }
    uint32_t plays = 0;
    if (Short(mixed + 10) >= 0)
    {
        // Go on at the same time
        const double time = AnimationIsPlaying(animation) ? Real(animation + 28) : none;
        if (const uint32_t tag = Load32(control + 124); tag != kNone)
        {
            Store32(mixed, tag);
            plays = True(Call(ctx, base, sub_820ED798, animation, mixed)) ? 1 : 0;
        }
        if (plays != 0)
        {
            ctx.f1.f64 = time;
            Call(ctx, base, sub_822FA988, animation);
        }
    }
    // There is none for this weapon: stop it
    if (plays == 0)
        Call(ctx, base, sub_820DB528, animation);
    return plays;
})

// Brings up to date which effects of one kind the graphics chip should draw next, after one of them changed.
//   In:  r3 the list {.., +8 the table of effects, .., +28 bits, .., +44 more bits, .., +68 their parts, ..}; r4 the effect
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AE970, effect_list_update_bits, {
    const uint32_t list = ctx.r3.u32, handle = ctx.r4.u32, index = handle & 0xFFFF;
    const uint32_t hidden = handle >> 31;  // the highest bit
    GuestFrame frame(ctx, base, 80);
    // {the handle, +4 a number for it, +8 (byte) hidden, +9 (byte), +12, +16 the entry, +20}
    const uint32_t request = frame.Address(0), entry = Load32(Load32(list + 8) + 68) + index * 8, bitsAt = entry + 2;
    uint32_t result = list;
    // How much room will it need? Put the question together
    Store32(request, handle);
    Store8(request + 9, Load8(list + 93));
    Store8(request + 8, hidden);
    Store32(request + 20, Load32(list + 76));
    Store32(request + 12, list + 80);
    Store32(request + 16, entry);
    Store32(request + 4, 0x80000000 | (~(handle >> 16) & 0x7FFF) << 16 | (handle >> 1 & 0x7FFF));
    if ((Load8(bitsAt) & 32) != 0)
    {
        // Is there room for all its parts?
        const uint32_t needed = result = Call(ctx, base, sub_822AECB8, request);
        const uint32_t parts = Load32(list + 68), part = Load32(entry + 4);
        if (Short((part & 0xFFFF) * 20 + Load32(Load32(Load32(parts)) + 68) + 6) < int32_t(needed))
            result = Call(ctx, base, sub_822ACC78, parts, part, needed);
        Store8(bitsAt, Load8(bitsAt) | 64);
    }
    const uint32_t at = (index >> 5) * 4, bit = 1u << (index & 31);
    const auto Shows = [&] { return hidden == 0 && (Load8(bitsAt) & 2) == 0 && (Load8(bitsAt) & 8) != 0; };
    // One list has those that don't show, the other one those that do
    const auto Set = [&](uint32_t words, bool on) { Store32(words + at, on ? Load32(words + at) | bit : Load32(words + at) & ~bit); };
    Set(Load32(list + 28), !Shows());
    Set(Load32(list + 44), Shows());
    return result;
})

// Draws the shield or the glow around something, for one player's view.
//   In:  r3 which one; r4 the view
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82334D00, glow_draw, {
    constexpr uint32_t kGlows = 232, kWarned = 0x831AA463, kMostPlaces = 2;
    const uint32_t which = ctx.r3.u32, view = ctx.r4.u32, glow = TlsElement(ctx, kGlows, which, 228);
    const uint32_t settings = TagData(Load32(glow + 4));
    // This kind has nothing to draw
    if (Load32(settings + 144) == kNone)
        return which;
    GuestFrame frame(ctx, base, 368);
    ppc::FlushModeOff flushModeOff(ctx);
    // {place, +36 how it is turned, ..}, 112 bytes each
    const uint32_t places = frame.Address(48);
    const auto Draw = [&](uint32_t number, uint32_t place, uint32_t turned) {
        const uint32_t shader = Load32(settings + 144);
        const uint32_t color = Call(ctx, base, sub_8215A430, view, Load32(glow + 68));
        ctx.f2.f64 = Real(glow + 200);
        ctx.f3.f64 = Real(kOne);
        Call(ctx, base, sub_8217A670);
        // How long it is there already goes away from how strong it is
        const double age = Float(int32_t(Load32(glow + 16)));
        ctx.f1.f64 = Single(-(age * Real(TlsSlot(ctx, kGameTime) + 8) - ctx.f1.f64));
        Store8(frame.Address(23), color);
        Store32(frame.Address(28), view);
        return Call(ctx, base, sub_8245AA78, shader, 1u, which, number, place, turned, glow + 204);
    };
    // It doesn't sit on anything: its own place counts
    if (Load16(glow + 76) == 0xFFFF)
        return Draw(kNone, glow + 124, glow + 164);
    // It sits on something: ask where that is now
    const uint32_t object = Load32(glow + 68), marker = Call(ctx, base, sub_8210FF20, object, uint32_t(Load16(glow + 76)));
    uint32_t result = Call(ctx, base, sub_820FCF30, object, marker, places, kMostPlaces, 0u);
    int32_t count = int16_t(result);
    if (count > 1)
    {
        // Only one is possible; the first time, that is noted
        if (Load8(kWarned) == 0)
            Store8(kWarned, 1);
        count = 1;
    }
    for (int32_t i = 0; i < count; ++i)
        result = Draw(uint32_t(i) & 0xFFFF, places + 96 + uint32_t(i) * 112, places + 60 + uint32_t(i) * 112);
    return result;
})

// Something hits a vehicle or the like from the outside: does damage or makes an effect there, in the direction against its speed.
//   In:  r3 object; r4 the tag of the damage or the effect, or kNone
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82337350, object_hit_from_outside, {
    constexpr uint32_t kGroupsAt = 0x82948F60, kTags = 0x827CFF0C, kDamage = 0x6A707421;  // "jpt!"
    const uint32_t object = ctx.r3.u32, tag = ctx.r4.u32, data = Data(ctx, object);
    const uint32_t target = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    // Nothing happens, or nobody is hit
    if (tag == kNone || target == kNone)
        return object;
    GuestFrame frame(ctx, base, 224);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t its = Data(ctx, target), against = frame.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(against + i, -Real(its + 424 + i));
    // What kind of tag is it?
    const int32_t group = Short(Load32(kTags) + uint32_t(int16_t(tag)) * 8);
    const uint32_t kind = Load32(Load32(Load32(kGroupsAt) + 4) + uint32_t(group) * 16);
    // Damage. Only the console that decides may do that
    if (kind == kDamage && Load8(TlsSlot(ctx, kGame) + 20) != 4)
    {
        const uint32_t damage = frame.Address(48);
        Store16(damage + 128, 0xFFFF);
        Call(ctx, base, sub_820F4318, damage, tag);
        Store32(damage + 4, Load32(damage + 4) | 8);
        Copy(damage + 60, against, 12);
        Copy(damage + 48, its + 32, 12);
        Copy(damage + 36, its + 32, 12);
        return Call(ctx, base, sub_820F43C8, damage, target, kNone, kNone, kNone, 0u);
    }
    // Everything else is an effect, which belongs to nobody
    const uint32_t owner = frame.Address(32);
    Store32(owner, kNone);
    Store32(owner + 4, kNone);
    Store32(owner + 8, 0xFF000000);
    Store8(frame.Address(7), 0);
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kOne);
    return Call(ctx, base, sub_8223E4B8, target, kNone, tag, owner, against, ctx.r8.u32, ctx.r9.u32, 0u);
})

// A body that got up after it was moved by the physics: how much its muscles hold it, more and more the longer it lies still.
//   In:  r3 object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823895A0, unit_update_muscles, {
    constexpr uint32_t kTurnsFast = 0x8279DDBC;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), state = data + uint32_t(Short(data + 358));
    // Nothing to do, or no body in the physics
    if (Load8(state + 14) == 255 || Load32(data + 160) == kNone)
        return object;
    const uint32_t body = BodyOf(data);
    uint32_t result = Call(ctx, base, sub_820DF668, body);
    // It sleeps, or the physics don't move it
    if (!True(result) || (Load32(body + 4) >> 8 & 1) == 0)
        return result;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t moves = frame.Address(0), turns = frame.Address(16);
    result = Call(ctx, base, sub_82129C18, object, moves, turns, 0u, 0u);
    const auto Squared = [](uint32_t v) {
        const double z = Single(Real(v + 8) * Real(v + 8));
        return Single(Real(v) * Real(v) + Single(Real(v + 4) * Real(v + 4) + z));
    };
    // While it still moves, the time begins again
    const double one = Real(kOne), fast = Real(kTurnsFast);
    if (Squared(moves) > one || Squared(turns) > Single(fast * fast))
        Store32(state + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
    // 1 = as loose as a doll, 0 = held firmly. It goes from one to the other in a second
    double loose = Real(kZero);
    if (Load32(state + 16) != kNone)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double still = Single(Float(int32_t(Load32(time + 12) - Load32(state + 16))) * Real(time + 8));
        if (still < one)
            loose = ClampToUnit(Single(one - still));
    }
    // Tell every joint
    for (int32_t i = 0; i < int32_t(Load32(body + 120)); ++i)
    {
        ctx.f1.f64 = loose;
        result = Call(ctx, base, sub_82253A30, body, uint32_t(i));
    }
    return result;
})

// Each tick of a projectile (a grenade or a rocket, for example). If it is on something that moves, such as a lift, that takes it
// along.
//   In:  r3 object {+84 place, +120 speed, +172 bits: 3 = something carries it directly, 7 = the physics move it, 9 = it rests;
//        +352 a projectile's own bits}
//   Out: r3 = 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820F35B8, projectile_update, {
    constexpr uint32_t kUsualPlace = 0x8203AAC8;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 208);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t speed = frame.Address(0), way = frame.Address(16), place = frame.Address(32), turned = frame.Address(96);
    const uint32_t bits = Load32(data + 172), more = Load32(data + 352);
    Copy(speed, data + 120, 12);
    const bool isCarried = (more >> 18 & 1) != 0 && (bits >> 3 & 1) != 0;
    // How does the thing under it take it along? One that rests only asks if its bits say so
    bool moves = false;
    if ((bits >> 9 & 1) == 0 || (more >> 14 & 1) != 0)
        moves = True(Call(ctx, base, sub_820F3788, object, way, speed, isCarried ? 1u : 0u));
    // Let it fly on with its own speed
    Call(ctx, base, sub_8233F130, object, speed);
    Call(ctx, base, sub_82344910, object);
    // Add how the thing under it moves to its own speed
    if (moves && (!isCarried || True(Call(ctx, base, sub_8209FF18, object, data + 84, way, speed, 1u, 0u))))
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(data + 120 + i, Single(Real(data + 120 + i) + Real(way + i)));
    if (Load32(data + 160) == kNone || (Load32(data + 172) >> 7 & 1) == 0)
        return 1;
    // Its body in the physics goes with it
    const uint32_t body = BodyOf(data);
    Call(ctx, base, sub_8258E090, place, kUsualPlace, 52u);
    Call(ctx, base, sub_8209A080, object, place + 40);
    if (Load32(body + 132) != 0)
    {
        Call(ctx, base, sub_82103258, turned, place);
        Call(ctx, base, sub_8264B350, Load32(body + 132), turned);
    }
    Call(ctx, base, sub_822528B8, body);
    return 1;
})

// Works out everything about a camera that the renderer needs: how to turn the world, and what can be seen.
//   In:  r3 the camera {place, +12 forward, +24 up, .., +92 how near, +96 how far things are drawn}; r4 the shape of the view; r6
//        where to put it, 560 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82153FB8, camera_prepare_view, {
    const uint32_t camera = ctx.r3.u32, edges = ctx.r4.u32 + 104, view = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_8258E5C0, view, 0u, 560u);
    // The three directions: right (+60), up (+72) and back (+84)
    const uint32_t right = view + 60, up = view + 72, back = view + 84;
    // From the camera's directions, made exactly one long and at right angles
    Store8(view, 0);
    Copy(up, camera + 24, 12);
    Call(ctx, base, sub_8209B308, up);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(back + i, -Real(camera + 12 + i));
    Call(ctx, base, sub_8209B308, back);
    StoreCross(right, Real(up), Real(up + 4), Real(up + 8), Real(back), Real(back + 4), Real(back + 8));
    Call(ctx, base, sub_8209B308, right);
    Copy(view + 96, camera, 12);
    StoreFloat(view + 56, Real(kOne));
    // And the other way around, from the picture back into the world
    Call(ctx, base, sub_820F25A0, view + 56, view + 4);
    Store8(view + 108, 1);
    StoreFloat(view + 112, Real(camera + 92));
    Copy(view + 116, camera + 12, 12);
    // How far along its direction the nearest things are
    const double x = Real(camera), y = Real(camera + 4), z = Real(camera + 8);
    double along = Single(Real(camera + 16) * y);
    along = Single(Real(camera + 20) * z + along);
    along = Single(Real(camera + 12) * x + along);
    Store8(view + 132, 1);
    StoreFloat(view + 128, Single(along + Real(camera + 92)));
    StoreFloat(view + 136, Real(camera + 96));
    // The four corners of the picture
    const uint32_t corners[8] = {0, 8, 4, 8, 4, 12, 0, 12};
    for (uint32_t i = 0; i < 8; ++i)
        StoreFloat(view + 516 + i * 4, Real(edges + corners[i]));
    Store32(view + 512, 4);
    Store8(view + 140, 1);
    return Call(ctx, base, sub_82154188, view, 0u, edges, view + 144);
})

// Draws all lens flares (the glow around bright lights) of one view, each as strongly as its light can be seen.
//   In:  r3 the view
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821835E0, lens_flares_draw, {
    constexpr uint32_t kFlares = 0x82836EC8, kLeast = 0x82022838;
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t shownAt = frame.Address(0), askedAt = frame.Address(4);
    // Prepare the chip, then go through the list
    Call(ctx, base, sub_82168258, 1u);
    Call(ctx, base, sub_8216D438, shaders::kLensFlare, vertex_types::kScreen, 0u, entry_points::kDefault);
    uint32_t handle = Call(ctx, base, sub_82147430, kFlares, kNone);
    while (handle != kNone)
    {
        // {its tag, .., +44 when it was drawn last, +48 how many points it has}
        const uint32_t flare = kFlares + 4 + handle * 80;
        double visible = Real(kOne);
        Store32(shownAt, 0);
        Store32(askedAt, kNone);
        const bool current = Load32(kFlares + 21508) == Load32(flare + 44);
        if ((Load16(TagData(Load32(flare)) + 48) & 2) == 0)
        {
            // How many of its points were not hidden behind something?
            Call(ctx, base, sub_821837B0, 0u, handle, view, shownAt, askedAt);
            const double all = Float(int32_t(Load32(flare + 48))), shown = Float(int32_t(Load32(shownAt)));
            visible = ClampToUnit(Single(shown / all));
        }
        if (current && visible > Real(kLeast))
        {
            ctx.f1.f64 = visible;
            Call(ctx, base, sub_8245AD00, view, handle, ctx.r5.u32, Load32(askedAt), 1u);
        }
        handle = Call(ctx, base, sub_82147430, kFlares, handle);
    }
    // Back to the usual settings
    if (Load32(kMixes) != 0)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kMixes, 0);
        Call(ctx, base, sub_82168B98, device, 0u);
    }
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 2u);
    return Call(ctx, base, sub_82168258, 0u);
})

// Counts for how long a dead character or a thing that lies around isn't needed any more, and takes it away in the end.
//   In:  r3 {object, +4 (short) for how long, +6 (byte) it may go, .., +10 (short) how long at most}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82273F40, garbage_step, {
    const uint32_t garbage = ctx.r3.u32, object = Load32(garbage), countAt = garbage + 4;
    // This place in the list is free
    if (object == kNone)
        return garbage;
    uint32_t result = garbage;
    const auto Ask = [&](auto& function) { return True(result = Call(ctx, base, function, object)); };
    const auto MayStillGo = [&] {
        if (Load8(garbage + 6) == 0)
            return false;
        result = Call(ctx, base, sub_820A15C0, object, 0u);
        return !True(result) && !Ask(sub_8226D710);
    };
    bool may = MayStillGo();
    if (!may && Ask(sub_82274E80))
    {
        may = true;
        Store8(garbage + 6, 1);
    }
    const bool now = (may && Ask(sub_82275018)) || Ask(sub_82275580);
    if (const int32_t count = Short(countAt); count > 0 || now)
        Store16(countAt, uint32_t(count == 32767 ? 32767 : count + 1));
    // Long enough? Then it goes
    if (now)
    {
        if (Short(countAt) < Short(garbage + 10))
            return result;
        return Call(ctx, base, sub_820FC560, Load32(garbage));
    }
    // Is it used again? Then the time begins anew
    const uint32_t entry = ObjectEntry(ctx, object), type = Load8(entry + 3);
    result = 0;
    if (Load32(Load32(entry + 12) + 16) != kNone)
        result = 1;  // somebody carries it
    else if (type == 1)
        result = Call(ctx, base, sub_822754E0, object);
    else if (type == 2 || type == 3)
        result = Call(ctx, base, sub_820C7F60, object);
    if (True(result))
        Store16(countAt, 0);
    return result;
})

// A new weapon: how much ammunition it has, and nothing that it does.
//   In:  r3 the weapon
//   Out: r3 = 1
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82349A08, weapon_new, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), tag = TagData(Load32(data));
    const double none = Real(kZero);
    StoreFloat(data + 416, none);
    StoreFloat(data + 412, none);
    Store16(data + 384, 0);
    Store32(data + 612, kNone);
    // Its first animation: just being there
    Call(ctx, base, sub_823503E8, weapon, 0u, 1u);
    Store32(data + 420, kNone);
    Store8(data + 382, 0xFF);
    Store32(data + 620, 0);
    for (const uint32_t at : {379u, 380u, 378u, 377u})
        Store8(data + at, 0);
    // Its magazines {.., +6 (short) rounds at the beginning, .., +10 (short) and +12 (short) how many fit into it}
    for (int32_t i = 0; i < int32_t(Load32(tag + 1092)); i = Half16(uint32_t(i) + 1))
    {
        const uint32_t settings = Load32(tag + 1096) + uint32_t(i) * 128, magazine = data + uint32_t(i) * 24;
        const int32_t rounds = Short(settings + 6), loaded = rounds > Short(settings + 10) ? Short(settings + 10) : rounds;
        Store16(magazine + 574, uint32_t(loaded));
        const int32_t left = Short(settings + 6) - loaded, most = Short(settings + 12);
        Store16(magazine + 570, uint32_t(left > most ? most : left));
    }
    // Its triggers and its barrels
    for (int32_t i = 0; i < int32_t(Load32(tag + 1104)); i = Half16(uint32_t(i) + 1))
        Store32(data + 548 + uint32_t(i) * 12, kNone);
    for (int32_t i = 0; i < int32_t(Load32(tag + 1116)); i = Half16(uint32_t(i) + 1))
    {
        Store8(data + 436 + uint32_t(i) * 52, 127);
        Store32(data + 484 + uint32_t(i) * 52, kNone);
    }
    // Nobody has it, and nothing is aimed at
    Store16(data + 390, 0xFFFF);
    Store16(data + 392, weapon);
    const uint32_t own = Data(ctx, weapon);
    Store16(own + 628, 0xFFFF);
    Store16(own + 630, 0xFFFF);
    StoreFloat(own + 632, none);
    Store32(own + 624, kNone);
    Store32(own + 636, kNone);
    Store32(own + 640, 0);
    Store32(data + 644, kNone);
    Store32(data + 648, kNone);
    return 1;
})

// When the physics have too much to do in one place, takes away the thing there that matters least.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821073C8, physics_relieve_groups, {
    constexpr uint32_t kWorldAt = 0x828A1F04, kBusy = 0x8274B910 + 83;
    constexpr int32_t kTooMuch = 0x10000;
    uint32_t result = ctx.r3.u32;
    if (Load32(kWorldAt) == 0 || Load8(kBusy) != 0)
        return result;
    // Taking a thing away can bring the game back here. This prevents that
    Store8(kBusy, 1);
    GuestFrame frame(ctx, base, 144);
    const uint32_t effectAt = frame.Address(0);
    // {.., +40 its groups of things that touch each other, +44 how many}
    for (int32_t i = 0; i < int32_t(Load32(Load32(kWorldAt) + 44)); ++i)
    {
        const uint32_t group = Load32(Load32(Load32(kWorldAt) + 40) + uint32_t(i) * 4);
        const uint32_t level = result = Call(ctx, base, sub_821BCF20, group);
        // How much memory it takes to work it out
        if (int32_t((Load32(group + 80) * 32 + Load32(group + 20) + 42) * 4 + Load32(group + 12)) <= kTooMuch)
            continue;
        // Seven rounds: at first only things that nobody would miss, then more and more others
        uint32_t least = kNone;
        for (uint32_t round = 0; round < 7 && least == kNone; ++round)
        {
            int32_t most = INT32_MIN;
            for (int32_t k = 0; k < int32_t(Load32(group + 80)); ++k)
            {
                const uint32_t thing = Load32(Load32(group + 76) + uint32_t(k) * 4);
                const int32_t size = int32_t(result = Call(ctx, base, sub_8263B970, thing));
                if (size <= most)
                    continue;
                result = Call(ctx, base, sub_821BD010, round, thing, 0u, 1u, level, kNone);
                if (result == kNone)
                    continue;
                most = size;
                least = result;
            }
        }
        if (least == kNone)
            continue;
        // Let it vanish with an effect
        const uint32_t entry = ObjectEntry(ctx, least);
        if (const uint32_t effect = Load32(Load32(Load32(kGlobals) + 180) + 12); effect != kNone)
        {
            const uint32_t data = Load32(entry + 12);
            Store32(effectAt, effect);
            Call(ctx, base, sub_82233D30, Load32(effectAt), data + 32, data + 96, kUpward, 0u, 1u, 0u, 0u);
        }
        Call(ctx, base, sub_8231AC78, least);
        result = Call(ctx, base, sub_821BBB58, least);
        if ((Load8(entry + 2) & 16) == 0)
            result = Call(ctx, base, sub_820FC560, least);
    }
    Store8(kBusy, 0);
    return result;
})

// Packs three directions at right angles for a corner of what is drawn: away from the surface, and two along it.
//   In:  r3 the corner {place, .., +20, +24, +28 the packed directions}; r4 a matrix that turns them, or 0; r5 away from the
//        surface; r6 along it; r7 (bool) also move the place a little away
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82230B68, corner_pack_directions, {
    constexpr uint32_t kAway = 0x8203AA78;
    const uint32_t corner = ctx.r3.u32, matrix = ctx.r4.u32, moves = ctx.r7.u32;
    uint32_t normal = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t along = frame.Address(0), side = frame.Address(16), turned = frame.Address(32);
    Copy(along, ctx.r6.u32, 12);
    double tx = Real(along), ty = Real(along + 4), tz = Real(along + 8);
    // Turn both directions, if the corner belongs to something that is turned
    if (matrix != 0)
    {
        const auto M = [&](uint32_t row, uint32_t i) { return Real(matrix + 4 + row * 12 + i * 4); };
        const double nx = Real(normal), ny = Real(normal + 4), nz = Real(normal + 8);
        double t[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double xy = Single(M(0, i) * nx + Single(M(1, i) * ny));
            // Which of the products is rounded first is not the same for all three
            const double xz = i == 0 ? Single(M(0, i) * tx + Single(M(2, i) * tz)) : Single(M(2, i) * tz + Single(M(0, i) * tx));
            t[i] = Single(M(1, i) * ty + xz);
            StoreFloat(turned + i * 4, Single(M(2, i) * nz + xy));
        }
        normal = turned;
        tx = t[0];
        ty = t[1];
        tz = t[2];
    }
    const double nx = Real(normal), ny = Real(normal + 4), nz = Real(normal + 8);
    StoreCross(side, nx, ny, nz, tx, ty, tz);
    Call(ctx, base, sub_8209B308, side);
    // Once more, so that all three are really at right angles
    const double sx = Real(side), sy = Real(side + 4), sz = Real(side + 8);
    StoreFloat(along, Single(nz * sy - Single(ny * sz)));
    StoreFloat(along + 4, Single(nx * sz - Single(nz * sx)));
    StoreFloat(along + 8, Single(ny * sx - Single(nx * sy)));
    Call(ctx, base, sub_8209B308, along);
    // Each direction is packed into 32 bits
    Store32(corner + 20, Call(ctx, base, sub_8245A6E8, normal));
    Store32(corner + 24, Call(ctx, base, sub_8245A6E8, side));
    const uint32_t result = Call(ctx, base, sub_8245A6E8, along);
    Store32(corner + 28, result);
    if (True(moves))
    {
        const double away = Real(kAway), x = Real(corner), y = Real(corner + 4), z = Real(corner + 8);
        StoreFloat(corner, Single(Real(normal) * away + x));
        StoreFloat(corner + 4, Single(Real(normal + 4) * away + y));
        StoreFloat(corner + 8, Single(Real(normal + 8) * away + z));
    }
    return result;
})

// An animation of what a player holds has reached a point where something happens: a sound (1) or an effect (2).
//   In:  r3 which player; r4 what {.., +4 kind, +8 the tag, +12 bits, +16 which marker}; r5 which hand
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82474D58, first_person_event, {
    constexpr uint32_t kHands = 728, kNoPlace = kZeroVector + 56, kFirstPerson = 104;
    const uint32_t player = ctx.r3.u32, event = ctx.r4.u32, hand = TlsSlot(ctx, kHands) + player * 9264 + ctx.r5.u32 * 4540;
    // The player sees the character from outside: nothing of this is seen
    if (Load32(TlsSlot(ctx, kSessions) + player * 12 + 1412) != 0)
        return player;
    // Without a weapon, or without something to play or show, there is nothing to do
    const uint32_t weapon = Load32(hand + 60), kind = Load32(event + 4), tag = Load32(event + 8);
    if (weapon == kNone || tag == kNone)
        return player;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    if (kind == 1)
    {
        // Some sounds don't play with a weapon that is charged fully
        uint32_t result = player;
        // (+400 of a weapon is how far it is charged, 1 = fully)
        if ((Load32(event + 12) & 64) != 0)
        {
            const uint32_t data = Data(ctx, weapon);
            result = Call(ctx, base, sub_8234B8C0, Load32(data));
            if (True(result) && std::fabs(Single(Real(data + 400) - Real(kOne))) < Real(kAlmostNothing))
                return result;
        }
        // Play the sound at full strength, and remember it together with the animation that it belongs to
        ctx.f1.f64 = Real(kOne);
        const uint32_t sound = Call(ctx, base, sub_820FD160, weapon, tag, kNone, kZeroVector, kNoPlace + 4);
        const uint32_t animation = Load32(hand + 236);
        Store32(hand + 4572, sound);
        Store32(hand + 4576, animation);
        return sound;
    }
    if (kind != 2)
        return player;
    // An effect: it appears where the weapon is, in the view from the character's eyes
    const uint32_t tagAt = frame.Address(32), place = frame.Address(40), marker = Load32(event + 16);
    Call(ctx, base, sub_8210F7E8, weapon, place);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = Real(kZero);
    Store32(tagAt, tag);
    // No marker is named: start it at the weapon itself
    if (marker == kNone || marker == 0)
    {
        Store32(frame.Address(4), 0);
        return Call(ctx, base, sub_82233E08, Load32(tagAt), place, kFirstPerson, weapon, ctx.r7.u32, 0u, 0u, 0u);
    }
    // Start it at the marker of the weapon that the event names. The function's last arguments are in memory, all 0
    for (const uint32_t at : {28u, 20u, 12u, 4u})
        Store32(frame.Address(at), 0);
    return Call(ctx, base, sub_82234020, Load32(tagAt), place, kFirstPerson, weapon, kNone, marker);
})

// Something that AI characters can shoot at: which of them knows most about it, and how close are they?
//   In:  r4 the target
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82554200, target_update_watchers, {
    constexpr uint32_t kKinds = 0x8272D2B8 + 4;  // for each kind of target, 16 bytes: where its settings come from
    const uint32_t target = TlsElement(ctx, kTargets, ctx.r4.u32, 196);
    // A time that runs down
    if (Short(target + 52) > 0)
        Store16(target + 52, Load16(target + 52) - 1);
    // All who watch it are a chain
    double most = Real(kZero);
    uint32_t best = kNone, surest = 0;
    for (uint32_t handle = Load32(target + 32); handle != kNone;)
    {
        const uint32_t prop = TlsElement(ctx, kProps, handle, 60), tracking = TrackingOf(ctx, prop);
        if (Real(prop + 56) > most)
        {
            most = Real(prop + 56);
            best = handle;
        }
        if (tracking != 0 && Short(tracking + 2) > int16_t(surest))
            surest = Load16(tracking + 2);
        handle = Load32(prop + 44);
    }
    StoreFloat(target + 16, most);
    Store16(target + 20, surest);
    // Somebody sees it clearly
    if (int16_t(surest) > 11)
        Store16(target + 48, Load16(target + 48) | 128);
    if (Short(target + 4) >= 1)
        return best;
    // Its settings are needed: from the one who knows it best, or the usual ones
    const int32_t kind = Short(kKinds + uint32_t(Short(target + 2)) * 16);
    const uint32_t own = target + 84;
    uint32_t settings = 0;
    if (kind == 1 && best != kNone)
        settings = Call(ctx, base, sub_820BF508, best);
    else if (kind != 0)
        return best;
    Store16(target + 4, 1);
    // Nobody remembers it on their own: then look at the target itself
    if (settings == 0 || settings == own)
        return Call(ctx, base, sub_820B2C90, own, Load32(target + 8), kNone, 0u);
    return Call(ctx, base, sub_8258E090, own, settings, 112u);
})

// Which way does a player look, in the world? The angles are seen from what the player's character sits in or hangs on.
//   In:  r3 player; r4 the angles {to the side, up}; r5 where to put the direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820993F0, player_get_look_direction, {
    const uint32_t player = TlsElement(ctx, kPlayers, ctx.r3.u32, 880), angles = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t unit = Load32(player + 40);
    // Without a character, the angles are the direction
    if (unit == kNone)
    {
        Call(ctx, base, sub_820995C8, out, angles);
        return Load32(player + 40);
    }
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit), way = Load32(data + uint32_t(Short(data + 358)));
    if (way == 7 || way == 8)
    {
        // It walks on walls: "up" is wherever its head points
        const uint32_t up = data + 108, side = frame.Address(0), forward = frame.Address(16);
        const double none = Real(kZero), x = Real(up), y = Real(up + 4), z = Real(up + 8);
        const double xNone = Single(x * none), zNone = Single(z * none);
        StoreFloat(side + 4, Single(z - xNone));
        StoreFloat(side + 8, Single(xNone - y));
        StoreFloat(side, Single(y * none - zNone));
        Call(ctx, base, sub_8209B308, side);
        if (ctx.f1.f64 == none)
            Copy(side, kUpward, 12);
        const double sx = Real(side), sy = Real(side + 4), sz = Real(side + 8);
        StoreFloat(forward, Single(z * sy - Single(y * sz)));
        StoreFloat(forward + 4, Single(x * sz - Single(z * sx)));
        StoreFloat(forward + 8, Single(y * sx - Single(x * sy)));
        Copy(out, forward, 12);
        // Turn it by both angles
        const auto Turn = [&](uint32_t axis, double angle) {
            ctx.f1.f64 = angle;
            Call(ctx, base, sub_82081428);
            const double cosine = Single(ctx.f1.f64);
            ctx.f1.f64 = angle;
            Call(ctx, base, sub_82081358);
            ctx.f1.f64 = Single(ctx.f1.f64);
            ctx.f2.f64 = cosine;
            Call(ctx, base, sub_8209B278, out, axis);
        };
        Turn(side, -Real(angles + 4));
        Turn(up, Real(angles));
    }
    else
        Call(ctx, base, sub_820995C8, out, angles);
    // In a vehicle, the direction turns with it
    const uint32_t seat = Load32(player + 40);
    return seat != kNone ? Call(ctx, base, sub_82099650, seat, out) : seat;
})

// What an object's function gives for its look or its sound at the moment, such as "how damaged" or "how charged": its own ones,
// those that its tag describes, or those of what carries it.
//   In:  r3 object; r4 its name; r5 passed on; r6 where to put the number; r7 where to put (byte) whether it is active
//   Out: r3 (bool) there is one of that name
// (name unconfirmed)
H3_REPLACE_INT(820E4140, object_get_function_value, {
    constexpr uint32_t kAlwaysOne = 574, kAlwaysZero = 575;
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, extra = ctx.r5.u32, out = ctx.r6.u32, activeOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t knownAt = frame.Address(0);
    const double none = Real(kZero);
    Store8(activeOut, 1);
    StoreFloat(out, none);
    Store8(knownAt, 0);
    // Names that every object knows
    if (True(Call(ctx, base, sub_820E4318, object, name, out, out, activeOut)))
        return 1;
    if (name == 0 || name == kAlwaysOne)
    {
        StoreFloat(out, Real(kOne));
        return 1;
    }
    if (name == kAlwaysZero)
    {
        StoreFloat(out, none);
        return 0;
    }
    if (object == kNone)
        return 0;
    // Names that only this type of object knows, such as a weapon's heat
    if (True(Call(ctx, base, sub_820E4380, object, name, extra, out, knownAt, activeOut)))
        return Load8(knownAt);
    // Does its tag describe one of that name?
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    const int32_t count = int32_t(Load32(tag + 172));
    uint32_t function = Load32(tag + 176);
    for (int32_t i = 0; i < count; ++i, function += 44)
        if (Load32(function + 8) == name)
        {
            const uint32_t known = Call(ctx, base, sub_8231C388, object, function, extra, out, activeOut);
            Store8(knownAt, known);
            return known & 0xFF;
        }
    // Ask what it is attached to
    if ((Load32(data + 4) >> 26 & 1) != 0 && Load32(data + 16) != kNone)
        return Call(ctx, base, sub_820E4140, Load32(data + 16), name, extra, out, activeOut);
    StoreFloat(out, none);
    return 0;
})

// Finds out which object a player looks through or from: the own character, or somebody else's while the player is dead.
//   In:  r3 which player at this console, or kNone
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82153280, player_find_watched_object, {
    // {the player, +4, +8 ..}; the object; what it sits in; and a byte that says how the camera works
    constexpr uint32_t kWatched = 0x82825FB0, kObject = 0x827374FC, kCarrier = 0x82737500, kCamera = 0x8272CB02;
    constexpr uint32_t kLocalPlayers = 216, kCameras = 284;
    const uint32_t which = ctx.r3.u32;
    const auto StateOf = [&] { return Load32(TlsSlot(ctx, kSessions) + which * 12 + 1412); };
    const auto OwnObject = [&] { return Load32(TlsSlot(ctx, kLocalPlayers) + (which + 50) * 4); };
    Store32(kWatched, kNone);
    Store32(kWatched + 4, 0);
    uint32_t result = Call(ctx, base, sub_82153458, which);
    Store32(kWatched, result);
    // Nobody else's: the own character
    if (result == kNone && which != kNone && StateOf() == 0)
    {
        const uint32_t own = OwnObject();
        Store32(kWatched, own);
        result = Call(ctx, base, sub_821534C0, which, own, 4u, kWatched + 8);
        Store32(kWatched + 4, result);
    }
    Store32(kObject, kNone);
    Store8(kCamera, Load8(TlsSlot(ctx, kCameras)));
    uint32_t object = kNone;
    if (which != kNone && (ShiftBit(StateOf()) & 3) != 0 && OwnObject() != kNone)
    {
        // What carries the character, and what carries that, up to the last one
        for (uint32_t next = OwnObject(); next != kNone; next = Load32(Data(ctx, next) + 16))
            object = next;
        Store32(kObject, object);
    }
    Store32(kCarrier, kNone);
    if (object == kNone)
        return result;
    // Does it stand on something that moves?
    const uint32_t data = Data(ctx, object), bits = Load32(data + 172);
    if ((bits >> 1 & 1) == 0 && (bits >> 2 & 1) == 0)
        return result;
    const uint32_t carrier = Load32(data + 164);
    Store32(kCarrier, carrier);
    if (carrier != kNone && (Load32(Data(ctx, carrier) + 172) >> 9 & 1) != 0)
        Store32(kCarrier, kNone);
    return result;
})

// Begins the description of a new object, from which it is made afterwards.
//   In:  r3 the description, 388 bytes; r4 the object's tag; r5 who makes it, or kNone; r6 whose it is (12 bytes), or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82318F30, object_description_begin, {
    constexpr uint32_t kForward = 0x8203AACC, kNobody = 0x82029720, kUnits = 0x1003;
    const uint32_t description = ctx.r3.u32, tag = ctx.r4.u32, maker = ctx.r5.u32, owner = ctx.r6.u32, bitsAt = description + 24;
    Call(ctx, base, sub_8258E5C0, description, 0u, 388u);
    Store32(description, tag);
    // How it is turned: not at all
    Copy(description + 40, kForward, 12);
    Copy(description + 52, kUpward, 12);
    StoreFloat(description + 88, Real(kOne));
    Store16(description + 308, 0xFFFF);
    // `kNone` as types: it may be anything
    const uint32_t made = Call(ctx, base, sub_820AC748, maker, kNone);
    Store32(description + 92, kNone);
    Store32(description + 100, kNone);
    if (made != 0)
    {
        Store32(description + 96, maker);
        const uint32_t bits = Load32(bitsAt);
        Store32(bitsAt, (Load32(made + 172) >> 2 & 1) != 0 ? bits | 32 : bits & ~32u);
        if ((ShiftBit(uint32_t(Byte(made + 154))) & kUnits) != 0)
        {
            // A character: its player and its side
            Store32(description + 92, Load32(made + 380));
            Store32(description + 100, Load32(made + 376));
        }
    }
    else
        Store32(description + 96, kNone);
    // Whose it is, and which look it has: nothing chosen yet
    Copy(description + 104, owner != 0 ? owner : kNobody, 12);
    Store16(description + 10, 0xFFFF);
    Store16(description + 8, 0xFFFF);
    Store32(description + 4, kNone);
    Store32(description + 16, kNone);
    if (maker != kNone)
        Store8(description + 320, Load8(Data(ctx, maker) + 214) >> 1 & 1);
    for (uint32_t at = 324; at <= 332; at += 4)
        Store32(description + at, kNone);
    for (uint32_t at = 172; at < 300; at += 4)
        Store32(description + at, kNone);
    return made;
})

// Prepares the graphics chip to draw something with one of its shaders: sets the two small programs and all their numbers.
//   In:  r4, r5 the shader; r6 how the corners look in the memory; r7 how they are used; r8 which pass
//   Out: r3 (bool) it can be drawn
// (name unconfirmed)
H3_REPLACE_INT(824579C8, device_set_shader_pass, {
    constexpr uint32_t kDeviceAt = 0x828368CC, kState = 0x830F5D70, kSetsMix = kState + 0x470B8;
    const uint32_t extra = ctx.r4.u32, shader = ctx.r5.u32, corners = ctx.r6.u32, use = ctx.r7.u32, pass = ctx.r8.u32;
    const uint32_t settings = Load32(shader + 44);
    if (Load32(settings + 12) == kNone)
        return 0;
    const uint32_t tag = TagData(Load32(settings + 12));
    if ((Load32(tag + 32) & ShiftBit(pass)) == 0)
        return 0;  // has nothing to draw in this pass
    GuestFrame frame(ctx, base, 240);
    const uint32_t declaration = Call(ctx, base, sub_8214D200, corners, use, pass);
    const uint32_t cornerPart = Call(ctx, base, sub_82174A28, shader, corners, pass);
    const uint32_t pointPart = Call(ctx, base, sub_82174AC0, shader, pass);
    // The shader isn't made for this
    if (cornerPart == 0 || pointPart == 0)
        return 0;
    // The program for corners must know how they look in the memory. It is changed when it is used for the first time
    const uint32_t points = Load32(pointPart + 76), program = Load32(cornerPart + 76), layout = frame.Address(32);
    Call(ctx, base, sub_8245A5F0, corners, use, ctx.r5.u32, layout);
    if ((Load32(program + 872) & 64) == 0)
    {
        if (Load32(program + 8) != 0)
        {
            Call(ctx, base, sub_821950C8, Load32(program + 8));
            Store32(program + 8, 0);
        }
        Call(ctx, base, sub_825AB8C0, program, 0u, declaration, layout, points);
    }
    // Give both programs to the chip
    Call(ctx, base, sub_8214D2D0, Load32(kDeviceAt), 0u);
    Call(ctx, base, sub_8214D2E8, Load32(kDeviceAt), program);
    Call(ctx, base, sub_8214D5B0, Load32(kDeviceAt), points);
    if (Load32(kSetsMix) == 1)
        Call(ctx, base, sub_82196118, Load32(kDeviceAt), Load32(settings + 104));
    // Which numbers are set already: none
    const uint32_t bits = frame.Address(16), set1 = frame.Address(64), set2 = frame.Address(112);
    for (uint32_t i = 0; i < 40; i += 8)
    {
        Store64(set1 + i, 0);
        Store64(set2 + i, 0);
    }
    Store32(bits, 0);
    // Now all the numbers: first those of the material, then those that the renderer adds
    Call(ctx, base, sub_824574C0, kState, extra, shader, pass, set1, set2, bits);
    Store32(frame.Address(4), pass);
    return True(Call(ctx, base, sub_82457BA0, kState, extra, shader, settings, tag, set2, set1, bits)) ? 1 : 0;
})

// The first squad begins to work on a task of an AI objective: runs the script that the level has for that ("entry script"), and lets somebody
// say something about it.
//   In:  r3 the objective; r4 which of its tasks
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82511920, ai_task_on_entry, {
    constexpr uint32_t kObjectives = 368, kTasks = 732, kRunning = 0x82897E18;
    const uint32_t objective = ctx.r3.u32, task = ctx.r4.u32, index = objective & 0xFFFF, level = Load32(kScenario);
    const uint32_t first = Load16(Load32(TlsSlot(ctx, kObjectives) + 68) + index * 10 + 2);
    // {.., +10 bits: 8 the script ran, 16 it is wanted, 128 it was talked about, 256 it should be}
    const uint32_t bitsAt = TlsSlot(ctx, kTasks) + uint32_t(int16_t(first + task)) * 56 + 10;
    const uint32_t its = Load32(Load32(level + 1824) + uint32_t(int16_t(objective)) * 20 + 12) + uint32_t(int16_t(task)) * 204;
    uint32_t result = objective;
    if ((Load16(bitsAt) >> 4 & 1) != 0 && (Load16(bitsAt) >> 3 & 1) == 0)
    {
        // Not every task has a script
        if (Load16(its + 112) != 0xFFFF)
        {
            // While the script runs, it can ask for whom
            Store32(kRunning, 0);
            Store32(kRunning + 4, 0xA0000000 | (task & 0x1FFF) << 16 | index);
            const uint32_t script = Load32(level + 1016) + uint32_t(Short(its + 112)) * 52;
            result = Call(ctx, base, sub_8224D160, Load32(script + 36), 0u, 1u);
            Store32(kRunning, 0);
            Store32(kRunning + 4, 0);
        }
        Store16(bitsAt, Load16(bitsAt) | 8);
        Store16(bitsAt, Load16(bitsAt) & ~16u);
    }
    const uint32_t bits = Load16(bitsAt), says = Load16(its + 120);
    if ((bits >> 8 & 1) == 0 || (bits >> 7 & 1) != 0 || says == 0)
        return result;
    // The first of its characters that lives says something about it
    GuestFrame frame(ctx, base, 160);
    const uint32_t search = frame.Address(0), event = frame.Address(32);
    Call(ctx, base, sub_820AA188, objective, task, search);
    uint32_t actor;
    do
        actor = Call(ctx, base, sub_820AA338, search);
    while (actor != 0 && Load32(actor + 20) == kNone);
    if (actor == 0)
        return 0;
    Call(ctx, base, sub_8251E3B0, event, uint32_t(int32_t(int16_t(says + 64))), Load32(actor + 20), kNone, kNone, kNone, 0u);
    result = Call(ctx, base, sub_8251E898, event);
    Store16(bitsAt, Load16(bitsAt) & ~256u);
    Store16(bitsAt, Load16(bitsAt) | 128);
    return result;
})

// Looks from a point in a direction for the ground on which AI characters can walk.
//   In:  r3 the point; r4 the direction; r5 where to put the place {x, y, z, +12 on what it is, +14 which part of the ground}, or
//        0; r6 where to put what was hit; f1 how far
//   Out: r3 the part of the ground, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8251B658, ground_find_along, {
    constexpr uint32_t kWhat = 0x82F03B94, kFar = 0x82000A3C;
    const uint32_t point = ctx.r3.u32, direction = ctx.r4.u32, out = ctx.r5.u32, hit = ctx.r6.u32, at = hit + 8;
    const double far = ctx.f1.f64;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t none = frame.Address(0), begin = frame.Address(8), way = frame.Address(24);
    Store32(none, kNone);
    // Where to begin, and how far to look
    const double length = Real(kFar);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        StoreFloat(way + i, Single(Real(direction + i) * length));
        StoreFloat(begin + i, Single(Real(direction + i) * far + Real(point + i)));
    }
    // Look along the direction, beginning a little further on
    if (!True(Call(ctx, base, sub_8209D600, Whole{Load64(kWhat)}, 0u, begin, way, kNone, kNone, kNone, hit)))
    {
        // Nothing there: the place is the point itself
        if (out != 0)
        {
            const uint32_t part = Call(ctx, base, sub_820C14A8, begin);
            Copy(out, point, 12);
            Store16(out + 12, 0xFFFF);
            Store16(out + 14, part);
        }
        return Load32(none);
    }
    // Something was hit: which part of the walkable ground is that?
    const uint32_t part = Load32(hit + 72);
    const uint32_t ground = Call(ctx, base, sub_820B1F00, uint32_t(int32_t(int16_t(part))), Load32(hit + 80), Load32(hit + 56),
                                 Load32(hit + 60), Load32(hit + 68), at);
    if (out == 0)
        return ground;
    if (Load32(hit + 60) != kNone)
    {
        // On something that moves: the place is kept as seen from there
        const uint32_t on = Call(ctx, base, sub_8250CC18, Load32(hit + 60), uint32_t(Load16(hit + 66)));
        if (int16_t(on) != -1 && True(Call(ctx, base, sub_820C1300, on, at, out)))
        {
            Store16(out + 12, on);
            Store16(out + 14, Load32(hit + 72));
            return ground;
        }
    }
    // On the level itself: the place as it is
    const uint32_t its = Load32(hit + 72);
    Copy(out, at, 12);
    Store16(out + 12, 0xFFFF);
    Store16(out + 14, its);
    return ground;
})

// Takes an effect away, with all its parts, its sound and its light.
//   In:  r3 the effect; r4 (bool) also the things that it threw around
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822349B8, effect_delete, {
    constexpr uint32_t kEffects = 136, kThrown = 612, kSounds = 4, kLights = 440, kCounts = 304;
    const uint32_t handle = ctx.r3.u32, all = ctx.r4.u32, table = TlsSlot(ctx, kEffects), index = handle & 0xFFFF;
    // Does the handle still mean an effect that exists?
    if (handle == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
        return handle;
    // An entry begins with a mark that changes each time it is used again. Is it still the one of the handle?
    const uint32_t effect = Load32(table + 36) * index + Load32(table + 68);
    if (const int32_t mark = Short(effect); mark == 0 || mark != int32_t(handle) >> 16)
        return handle;
    const uint32_t kind = Load32(effect + 4) >> 14 & 1, tag = TagData(Load32(effect + 8));
    // Take away what it threw around, such as particles: look through all that are in use for those of this effect
    if (True(all))
    {
        // {how many, +4 bits for those that are in use, .., +72 each: 92 bytes {the effect, ..}}
        const uint32_t thrown = TlsSlot(ctx, kThrown);
        const int32_t count = int32_t(Load32(thrown));
        std::atomic_thread_fence(std::memory_order_acquire);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t word = Load32(thrown + uint32_t((i >> 5) + 1) * 4);
            std::atomic_thread_fence(std::memory_order_acquire);
            if ((word & 1u << (i & 31)) != 0 && Load32(thrown + 72 + uint32_t(i) * 92) == handle)
                Call(ctx, base, sub_8223CC98, thrown + 4, uint32_t(i), 0u);
        }
    }
    // Let go of the object that it hangs on
    Call(ctx, base, sub_82234B98, handle);
    // Tell its sound to end
    if (const uint32_t sound = Load32(effect + 12); sound != kNone)
    {
        const uint32_t bitsAt = TlsElement(ctx, kSounds, sound, 28) + 4;
        Store16(bitsAt, Load16(bitsAt) | 2);
        Store32(effect + 12, kNone);
    }
    // Free the places in the world where it happens
    Call(ctx, base, sub_82234870, handle);
    if (const uint32_t light = Load32(effect + 124); light != kNone)
    {
        // It goes on without the effect, and fades
        const uint32_t its = TlsElement(ctx, kLights, light, 40);
        Store32(its + 4, kNone);
        StoreFloat(its + 36, Real(tag + 84));
    }
    // Then its events and the entry itself. One less of this kind is left
    const uint32_t now = TlsElement(ctx, kEffects, handle, 156);
    Call(ctx, base, sub_822355C0, Load32(now + 72), Load32(now + 4) >> 14 & 1);
    const uint32_t result = Call(ctx, base, sub_82085528, TlsSlot(ctx, kEffects), handle);
    const uint32_t countAt = TlsSlot(ctx, kCounts) + kind * 12;
    Store32(countAt, Load32(countAt) - 1);
    return result;
})

// Where one of an effect's places is and points, in the world. With a plane, such as a wall or the water, it is put onto that.
//   In:  r3 where to put it {(short) node, +4 a matrix}; r4 what the effect belongs to {(short) node or -1, +4 its matrix, .., +60
//        the places, 28 bytes each {x, y, z, +12 a direction}}; r5 which place; r6 the plane, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82235DA0, effect_place_get_matrix, {
    constexpr uint32_t kAbove = 0x8200215C;  // so much above the plane, or it would flicker
    const uint32_t out = ctx.r3.u32, owner = ctx.r4.u32, plane = ctx.r6.u32, matrix = owner + 4;
    const uint32_t place = Load32(owner + 60) + uint32_t(int32_t(int16_t(ctx.r5.u32))) * 28;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = frame.Address(0), forward = frame.Address(16), up = frame.Address(32);
    // The same node as what it belongs to. Without one, the places are already in the world
    Store16(out, Load16(owner));
    if (Load16(owner) != 0xFFFF)
    {
        // Seen from the node: turn it into the world
        Call(ctx, base, sub_8209FB10, matrix, place, point);
        const double x = Real(place + 12), y = Real(place + 16), z = Real(place + 20);
        double turned[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            const uint32_t row = matrix + 4 + i * 12;
            const double yz = Single(Real(row + 8) * z + Single(Real(row + 4) * y));
            turned[i] = Single(Real(row) * x + yz);
        }
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(forward + i * 4, turned[i]);
        Call(ctx, base, sub_8209B308, forward);
    }
    else
    {
        Copy(point, place, 12);
        Copy(forward, place + 12, 12);
    }
    // Any direction at a right angle to it will do as "up"
    Call(ctx, base, sub_820F7D68, forward, up);
    Call(ctx, base, sub_8209B308, up);
    if (plane != 0)
    {
        const double x = Real(point), y = Real(point + 4), z = Real(point + 8), nx = Real(plane), above = Real(kAbove);
        // How far is it from the plane? If it is behind it, or nearly in it, move it out, along the plane's direction
        double far = Single(Real(plane + 8) * z);
        far = Single(Real(plane + 4) * y + far);
        far = Single(nx * x + far);
        if (Single(far - Real(plane + 12)) < above)
        {
            Call(ctx, base, sub_821B6F48, point, plane, plane);
            const double back = ctx.f1.f64, ny = Real(plane + 4), nz = Real(plane + 8);
            StoreFloat(point, Single(nx * above + Single(nx * back + x)));
            StoreFloat(point + 4, Single(ny * above + Single(ny * back + y)));
            StoreFloat(point + 8, Single(nz * above + Single(nz * back + z)));
        }
    }
    // Make a matrix out of forward and up, and put the place in it
    const uint32_t result = Call(ctx, base, sub_820F07D0, out + 4, forward, up);
    Copy(result + 40, point, 12);
    return result;
})
