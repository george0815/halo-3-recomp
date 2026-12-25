// Larger functions from many places: effects that are drawn on walls or in the air, streams of data, the places where players
// see others of their team, commands for the graphics chip, and what AI characters do next.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"

#include <atomic>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_8208B0E8);  // signed_in_user_find
PPC_EXTERN_FUNC(sub_8208F7E8);
PPC_EXTERN_FUNC(sub_820932E8);
PPC_EXTERN_FUNC(sub_820933D8);  // network_map_set
PPC_EXTERN_FUNC(sub_82094860);  // storage_format_path
PPC_EXTERN_FUNC(sub_82094A58);
PPC_EXTERN_FUNC(sub_82098258);  // simulation_is_not_in_step
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_8209D0D0);  // matrix3x3_from_quaternion
PPC_EXTERN_FUNC(sub_8209D600);
PPC_EXTERN_FUNC(sub_8209FB10);  // matrix4x3_inverse_transform_point
PPC_EXTERN_FUNC(sub_8209FCB8);  // object_get_center_of_mass
PPC_EXTERN_FUNC(sub_820A0538);  // unit_state_animation_is
PPC_EXTERN_FUNC(sub_820A1B48);  // object_get_orientation
PPC_EXTERN_FUNC(sub_820A1CB8);  // vehicle_passenger_iterator_new
PPC_EXTERN_FUNC(sub_820A1D78);  // object_passenger_iterator_next
PPC_EXTERN_FUNC(sub_820A8988);  // object_changed
PPC_EXTERN_FUNC(sub_820AAE70);  // datum_new
PPC_EXTERN_FUNC(sub_820AAF90);
PPC_EXTERN_FUNC(sub_820C0CC8);  // mixing_board_get_weight
PPC_EXTERN_FUNC(sub_820C1300);  // reference_frame_point_to_local
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820C94A0);
PPC_EXTERN_FUNC(sub_820D04C8);  // data_next_handle
PPC_EXTERN_FUNC(sub_820D2588);  // actor_get_search_properties
PPC_EXTERN_FUNC(sub_820D2AA8);
PPC_EXTERN_FUNC(sub_820D3650);  // movement_order_initialize
PPC_EXTERN_FUNC(sub_820DA2E8);  // unit_get_boost
PPC_EXTERN_FUNC(sub_820DA370);  // vehicle_is_huge_physics_group
PPC_EXTERN_FUNC(sub_820DA3D8);
PPC_EXTERN_FUNC(sub_820DB610);  // matrix3x3_to_quaternion
PPC_EXTERN_FUNC(sub_820DC2A8);
PPC_EXTERN_FUNC(sub_820E2B70);  // object_set_velocities_and_wake
PPC_EXTERN_FUNC(sub_820E2C20);  // object_wake
PPC_EXTERN_FUNC(sub_820E2C88);
PPC_EXTERN_FUNC(sub_820E3120);  // object_header_block_allocate
PPC_EXTERN_FUNC(sub_820E3258);
PPC_EXTERN_FUNC(sub_820ED108);  // linked_flag_set
PPC_EXTERN_FUNC(sub_820EDAF8);  // animation_state_seek
PPC_EXTERN_FUNC(sub_820EFD18);
PPC_EXTERN_FUNC(sub_820F07D0);  // matrix4x3_from_forward_and_up
PPC_EXTERN_FUNC(sub_820F8140);  // effect_mark_stopping
PPC_EXTERN_FUNC(sub_820FE330);  // havok_body_get_object
PPC_EXTERN_FUNC(sub_821018A0);  // datum_new_at_index
PPC_EXTERN_FUNC(sub_82103118);  // object_iterator_next
PPC_EXTERN_FUNC(sub_82104E40);  // havok_body_get_index
PPC_EXTERN_FUNC(sub_82106EF8);
PPC_EXTERN_FUNC(sub_8211BB78);  // actor_target_memory_get
PPC_EXTERN_FUNC(sub_8211EAC8);  // destination_initialize
PPC_EXTERN_FUNC(sub_8213B830);  // sound_get_closest_place_to_listener
PPC_EXTERN_FUNC(sub_8213D510);  // sound_is_spatial
PPC_EXTERN_FUNC(sub_82141A08);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_821478D8);
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_8214CEC0);
PPC_EXTERN_FUNC(sub_8214D060);  // shader_constants_clear_dirty
PPC_EXTERN_FUNC(sub_8214D118);
PPC_EXTERN_FUNC(sub_8214D4B8);
PPC_EXTERN_FUNC(sub_8214D770);
PPC_EXTERN_FUNC(sub_8214D8E0);
PPC_EXTERN_FUNC(sub_8214DAB8);
PPC_EXTERN_FUNC(sub_8214DDE0);  // shader_constants_set_dirty
PPC_EXTERN_FUNC(sub_8214DE98);
PPC_EXTERN_FUNC(sub_8214E2F8);
PPC_EXTERN_FUNC(sub_8214E9B8);
PPC_EXTERN_FUNC(sub_821677A0);  // bitmap_get_image_texture
PPC_EXTERN_FUNC(sub_82167948);
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_82167CC8);
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_82168C18);  // device_set_blend_operation
PPC_EXTERN_FUNC(sub_82168C98);  // device_set_source_blend
PPC_EXTERN_FUNC(sub_82168D18);  // device_set_destination_blend
PPC_EXTERN_FUNC(sub_8216D438);
PPC_EXTERN_FUNC(sub_8216EF90);
PPC_EXTERN_FUNC(sub_8216FF90);
PPC_EXTERN_FUNC(sub_82177748);
PPC_EXTERN_FUNC(sub_8217FD48);
PPC_EXTERN_FUNC(sub_82183230);
PPC_EXTERN_FUNC(sub_82185FF0);  // bitmap_reference_get_image_texture
PPC_EXTERN_FUNC(sub_8218F648);
PPC_EXTERN_FUNC(sub_82195E88);
PPC_EXTERN_FUNC(sub_82196118);
PPC_EXTERN_FUNC(sub_8219E1F0);
PPC_EXTERN_FUNC(sub_821A7940);
PPC_EXTERN_FUNC(sub_821B3510);
PPC_EXTERN_FUNC(sub_821BDC30);
PPC_EXTERN_FUNC(sub_821EC7B0);  // data_next_index
PPC_EXTERN_FUNC(sub_821EE278);
PPC_EXTERN_FUNC(sub_821EE518);
PPC_EXTERN_FUNC(sub_821EE690);
PPC_EXTERN_FUNC(sub_821EE9B0);  // session_result_is_usable
PPC_EXTERN_FUNC(sub_821EED68);
PPC_EXTERN_FUNC(sub_822172E0);
PPC_EXTERN_FUNC(sub_822349B8);
PPC_EXTERN_FUNC(sub_82234C90);
PPC_EXTERN_FUNC(sub_82234E78);  // random_real_in_range
PPC_EXTERN_FUNC(sub_82235728);
PPC_EXTERN_FUNC(sub_82236260);
PPC_EXTERN_FUNC(sub_82238510);
PPC_EXTERN_FUNC(sub_82238A60);  // effect_parts_mark
PPC_EXTERN_FUNC(sub_82238B20);
PPC_EXTERN_FUNC(sub_82239DB0);
PPC_EXTERN_FUNC(sub_8224D840);  // script_thread_stack_allocate
PPC_EXTERN_FUNC(sub_82286E08);
PPC_EXTERN_FUNC(sub_8228EE88);
PPC_EXTERN_FUNC(sub_8228FB38);
PPC_EXTERN_FUNC(sub_822B5308);
PPC_EXTERN_FUNC(sub_822FC658);
PPC_EXTERN_FUNC(sub_822FC740);  // animation_graph_find_keyed_entry
PPC_EXTERN_FUNC(sub_822FDC10);
PPC_EXTERN_FUNC(sub_82318C60);  // object_set_velocities
PPC_EXTERN_FUNC(sub_82320230);
PPC_EXTERN_FUNC(sub_82327B38);  // unit_seat_test_flag
PPC_EXTERN_FUNC(sub_8232CFE0);
PPC_EXTERN_FUNC(sub_8232E920);
PPC_EXTERN_FUNC(sub_8232F940);
PPC_EXTERN_FUNC(sub_823538E0);
PPC_EXTERN_FUNC(sub_823592B0);
PPC_EXTERN_FUNC(sub_8235EC08);
PPC_EXTERN_FUNC(sub_8235EDB8);
PPC_EXTERN_FUNC(sub_8236D508);
PPC_EXTERN_FUNC(sub_823895A0);
PPC_EXTERN_FUNC(sub_82389AE8);
PPC_EXTERN_FUNC(sub_823A2CC8);
PPC_EXTERN_FUNC(sub_823ADA60);
PPC_EXTERN_FUNC(sub_82461A08);
PPC_EXTERN_FUNC(sub_82464D48);
PPC_EXTERN_FUNC(sub_8251E6D0);
PPC_EXTERN_FUNC(sub_825530F0);
PPC_EXTERN_FUNC(sub_825538A0);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_825A3970);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825A89F8);
PPC_EXTERN_FUNC(sub_825A92F0);
PPC_EXTERN_FUNC(sub_8260C180);

namespace
{
    namespace entry_points = h3::native::entry_points;  // ways of drawing
    namespace shaders = h3::native::shaders;  // the game's own shaders
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace vertex_types = h3::native::vertex_types;  // what is known about each corner
    using namespace h3::native::objects::call_helpers;
    namespace game = h3::native::game;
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
    constexpr uint32_t kFilters = 0x827C6178;   // which filter each of the chip's places for pictures has
    constexpr uint32_t kFar = 0x820242D8;       // 2

    // The tables of effects that are running and of their parts
    constexpr uint32_t kEffects = 136, kParts = 200;

    int32_t Half(uint32_t value) { return int16_t(value); }

    // Three numbers multiplied with three others and added up, in the order in which the original does it
    double Dot(uint32_t a, uint32_t b)
    {
        const double z = Single(Real(a + 8) * Real(b + 8));
        return Single(Real(a) * Real(b) + Single(Real(a + 4) * Real(b + 4) + z));
    }

    // What an AI character (or whoever is tracked) knows about its target, or 0
    uint32_t TrackingOf(const PPCContext& ctx, uint32_t prop)
    {
        const uint32_t handle = Load32(prop + 20);
        if (handle == kNone)
            return 0;
        const uint32_t entry = TlsElement(ctx, kTrackings, handle, 256);
        return entry != 0 ? entry + 116 : 0;
    }

    // One of the up to eight things that an AI character does at the same time, or 0
    uint32_t ThingOf(uint32_t actor, int32_t index)
    {
        return index >= 0 && index < 8 ? actor + uint32_t(Short(actor + uint32_t(index + 314) * 2)) + 116 : 0;
    }

    // One of the passes in which the graphics chip itself moves all small parts of one kind of effect. For that it "draws" them without
    // any picture as the target: its small programs (shaders) work out where each part is now, and write that into the memory. A later
    // pass really draws them
    struct EffectPass
    {
        uint32_t slot;         // the table of effects
        uint32_t corners;      // how the corners of what is drawn look in the memory
        uint32_t shaders;      // {.., +4 the shader for corners, +8 its pictures, ..}
        uint32_t points;       // from there: where the pictures of the shader for points are
        uint32_t shape;        // the corners themselves
        uint32_t zeroes;       // how many words of the state begin with 0
        uint32_t limits;       // where {0.0, how many at most, their settings} is in the state
        uint32_t most, settings;
        uint32_t room;         // on the stack
    };
    // update(effect, state) does it for one of them
    template <typename Update>
    uint32_t UpdateEffects(PPCContext& ctx, uint8_t* base, const EffectPass& pass, Update&& update)
    {
        constexpr uint32_t kLastFence = 0x82737664;
        if (int32_t(Load32(TlsSlot(ctx, pass.slot) + 56)) <= 0)
            return ctx.r3.u32;  // there are none
        GuestFrame frame(ctx, base, pass.room);
        const uint32_t foundAt = frame.Address(0), search = frame.Address(4), state = frame.Address(16);
        const uint32_t cornerSet = pass.shaders + 8, pointSet = pass.shaders + pass.points;
        // No picture as the target, and no colors are written
        Call(ctx, base, sub_8214C8A8, 0u, surfaces::kNone);
        Call(ctx, base, sub_8214CE18, Load32(kDevice), 0u);
        Call(ctx, base, sub_8214C8A8, 1u, surfaces::kNone);
        Call(ctx, base, sub_8214C8A8, 2u, surfaces::kNone);
        // The shaders and the corners
        Call(ctx, base, sub_8214CEC0, pass.corners);
        Call(ctx, base, sub_8214D060, cornerSet);
        Call(ctx, base, sub_8214D118, TagData(Load32(Load32(pass.shaders + 4) + 12)), Load32(pointSet - 12), 0u, entry_points::kDefault);
        Call(ctx, base, sub_8214D060, pointSet);
        Call(ctx, base, sub_8214D4B8, TagData(Load32(Load32(pointSet - 4) + 12)), entry_points::kDefault);
        Call(ctx, base, sub_8214D770, Load32(kDevice), 0u, Load32(pass.corners + 4), 0u);
        Call(ctx, base, sub_8214D8E0, cornerSet, Load32(cornerSet + 4), pass.shape);
        // The state that all of them share
        BeginTableSearch(search, TlsSlot(ctx, pass.slot));
        StoreFloat(frame.Address(pass.limits), Real(kZero));
        for (uint32_t i = 0; i < pass.zeroes; ++i)
            Store32(state + i * 4, 0);
        Store32(frame.Address(pass.limits + 4), pass.most);
        Store32(frame.Address(pass.limits + 8), Load32(pass.settings));
        while (true)
        {
            const uint32_t effect = Call(ctx, base, sub_82084740, search);
            Store32(foundAt, effect);
            if (effect == 0)
                break;
            update(effect, state);
        }
        // Clean up, and mark in the commands how far we are
        Call(ctx, base, sub_8214DAB8, Load32(kDevice), 0u, Load32(pass.corners + 4), 0u);
        Call(ctx, base, sub_8214DDE0, cornerSet);
        Call(ctx, base, sub_8214DDE0, pointSet);
        const uint32_t fence = Call(ctx, base, sub_8214DE98, Load32(kDevice));
        Store32(kLastFence, fence);
        return fence;
    }
}

// Finds how something is turned and placed, seen from something else.
//   In:  r3 the one that looks {place, +12 forward, +24 up}; r4 the other's place; r5 and r6 its forward and up; r7 where to put
//        the place; r8 where to put how it is turned, as an axis and an angle or the like
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82456B20, placement_seen_from, {
    const uint32_t from = ctx.r3.u32, place = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, placeOut = ctx.r7.u32;
    const uint32_t turnOut = ctx.r8.u32, forward = from + 12, up = from + 24;
    GuestFrame frame(ctx, base, 192);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t a = frame.Address(0), b = frame.Address(16), matrix = frame.Address(32);
    // The third direction of the one that looks: to the left, at a right angle to the other two
    const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8), ux = Real(up), uy = Real(up + 4), uz = Real(up + 8);
    const double lx = Single(fz * uy - Single(fy * uz)), ly = Single(fx * uz - Single(ux * fz)), lz = Single(ux * fy - Single(fx * uy));
    const auto AlongLeft = [&](uint32_t v) {
        return Single(Real(v + 8) * lz + Single(Real(v + 4) * ly + Single(Real(v) * lx)));
    };
    // Both directions as it sees them: how much forward, left and up
    const double ax = Dot(forward, first), ay = AlongLeft(first), az = Dot(up, first);
    const double bx = Dot(forward, second), by = AlongLeft(second), bz = Dot(up, second);
    StoreFloat(a, ax);
    StoreFloat(a + 4, ay);
    StoreFloat(a + 8, az);
    StoreFloat(b, bx);
    StoreFloat(b + 4, by);
    StoreFloat(b + 8, bz);
    // With the third one between them that is a matrix, which says how it is turned
    Copy(matrix, a, 12);
    StoreFloat(matrix + 12, Single(by * az - Single(bz * ay)));
    StoreFloat(matrix + 16, Single(bz * ax - Single(bx * az)));
    StoreFloat(matrix + 20, Single(bx * ay - Single(by * ax)));
    Copy(matrix + 24, b, 12);
    Call(ctx, base, sub_820DB610, matrix, b);
    const uint32_t result = Call(ctx, base, sub_8219E1F0, b, turnOut);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(placeOut + i, Single(Real(place + i) - Real(from + i)));
    return result;
})

// Where an actor looks that investigates something, and whether it crouches or stays hidden.
//   In:  r3 actor
//   Out: r3 is a leftover, which nobody uses
// (name from the game's own list of behaviors: "investigate")
H3_REPLACE_INT(82537798, behavior_investigate_act, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), look = actor + 1512;  // {kind, +4 what, +8 a point}
    const auto Finish = [&](uint32_t result) {
        Store8(actor + 1627, 1);
        return result;
    };
    if (Load32(actor + 1196) == kNone)
        return Finish(handle);  // knows of no target
    const uint32_t tracking = TrackingOf(ctx, TlsElement(ctx, kProps, Load32(actor + 1196), 60));
    const uint32_t bits = Load32(actor + 1720);
    Store8(actor + 1663, 1);
    bool chosen = true;
    // Told to look around: nothing certain to look at
    if ((bits & 1) != 0)
    {
        Store16(look, 3);
        Store32(look + 4, 0);
    }
    // It knows nothing exact about the target
    else if (tracking == 0)
        chosen = false;
    else if (Load16(tracking + 76) == 0)
    {
        Store16(look, 4);
        Store32(look + 4, 2);
    }
    else
    {
        // Look at the point where the target was seen last
        GuestFrame frame(ctx, base, 64);
        const uint32_t point = frame.Address(0);
        Call(ctx, base, sub_820C51D0, tracking + 84, point);
        Store16(look, 3);
        Store32(look + 4, 3);
        Copy(look + 8, point, 12);
    }
    if (chosen && tracking != 0 && Load16(tracking + 76) == 0)
        Store8(actor + 1636, Half(Call(ctx, base, sub_8211BB78, actor)) >= 6 ? 1 : 0);
    // How does its character search?
    const uint32_t order = Call(ctx, base, sub_820D2588, handle);
    if (order == 0)
        return Finish(order);
    const uint32_t says = Load32(order);
    if ((says & 1) != 0)
    {
        Store8(actor + 1629, 1);
        Store8(actor + 1628, 1);
    }
    else if ((says & 2) != 0 && tracking != 0 && Short(actor + 770) <= 3)
        Store8(actor + 1624, 1);
    return Finish(order);
})

// Changes a direction that somebody in a vehicle's seat wants to go or look: it was meant level with the ground, but the vehicle
// is tilted.
//   In:  r3 the character; r4 the direction, which is changed
//   Out: r3 (bool) it was changed
// (name unconfirmed)
H3_REPLACE_INT(82099650, seat_tilt_direction, {
    constexpr uint32_t kUpward = 0x82032938;
    const uint32_t data = Data(ctx, ctx.r3.u32), direction = ctx.r4.u32;
    if (Load32(data + 380) == kNone || Short(data + 582) == -1)
        return 0;  // no player, or not in a seat
    // Some seats don't tilt whoever sits there
    const uint32_t carrier = Load32(data + 16), seats = Load32(TagData(Load32(Data(ctx, carrier))) + 676);
    if ((Load32(seats + uint32_t(Short(data + 582)) * 228) >> 4 & 1) != 0)
        return 0;
    GuestFrame frame(ctx, base, 160);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t up = frame.Address(0), forward = frame.Address(16), matrix = frame.Address(32), side = matrix + 4;
    Call(ctx, base, sub_820A1B48, carrier, forward, up);
    // The vehicle's side: at a right angle to its up and to the world's up, or, if those are the same, to another direction
    const double x = Real(up), y = Real(up + 4), z = Real(up + 8), none = Real(kZero), one = Real(kUpward);
    const double yNone = Single(y * none), zNone = Single(z * none), xNone = Single(x * none), xOne = Single(x * one);
    StoreFloat(side, Single(-(z * one - yNone)));
    StoreFloat(side + 4, Single(zNone - xNone));
    StoreFloat(side + 8, Single(xOne - yNone));
    Call(ctx, base, sub_8209B308, side);
    if (ctx.f1.f64 == none)
    {
        StoreFloat(side + 4, Single(zNone - xOne));
        StoreFloat(side + 8, Single(xNone - yNone));
        StoreFloat(side, Single(y * one - zNone));
        Call(ctx, base, sub_8209B308, side);
    }
    Call(ctx, base, sub_820F07D0, matrix, side, up);
    // The matrix of these directions turns what we got
    const double dx = Real(direction), dy = Real(direction + 4), dz = Real(direction + 8);
    double turned[3];
    for (uint32_t i = 0; i < 3; ++i)
        turned[i] = Single(dx * Real(side + i * 4) + Single(Real(side + 24 + i * 4) * dz + Single(Real(side + 12 + i * 4) * dy)));
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(direction + i * 4, turned[i]);
    return 1;
})

// Each tick of a vehicle, before anything else: brings its weapons up to date, forgets what it aimed at, and lets everybody in it
// feel the boost.
//   In:  r3 vehicle
//   Out: r3 = 0
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820DA138, vehicle_update, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), tag = TagData(Load32(data));
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    // How strongly does it boost? That is felt below
    Call(ctx, base, sub_820DA2E8, object);
    const double boost = ctx.f1.f64;
    // Its weapons, and for one that nothing carries its own movements
    const uint32_t aims = Call(ctx, base, sub_820DC2A8, object);
    if (Load32(data + 16) == kNone && True(Call(ctx, base, sub_820DA370, object)))
        Call(ctx, base, sub_820EFD18, object, data + 1908);
    if (True(aims))
        Call(ctx, base, sub_823538E0, Data(ctx, object) + 1112, object);
    // What it aims at is found anew
    Store16(data + 1820, 0xFFFF);
    Store32(data + 1824, kNone);
    for (uint32_t at = 1832; at <= 1840; at += 4)
        Store32(data + at, kNone);
    Store16(data + 1828, 0xFFFF);
    Store16(data + 1830, 0xFFFF);
    Call(ctx, base, sub_8209FCB8, object, data + 1844);
    // It hangs on something that moved already in this tick: go along with that
    if ((Load32(data + 4) >> 8 & 1) != 0)
        Call(ctx, base, sub_820DA3D8, object);
    if (boost == Real(kZero))
        return 0;
    // Everybody in it who is a player feels that
    const uint32_t search = frame.Address(0);
    Call(ctx, base, sub_820A1CB8, search, object);
    while (True(Call(ctx, base, sub_820A1D78, search)))
    {
        const uint32_t rider = Load32(search + 16), its = Data(ctx, rider);
        // Not a player
        if (Load32(its + 380) == kNone)
            continue;
        // The one who drives feels something else than those who only ride along
        const bool drives = True(Call(ctx, base, sub_82327B38, rider, uint32_t(Load16(its + 582)), 2u));
        if (const uint32_t effect = Load32(tag + (drives ? 1080 : 1096)); effect != kNone)
        {
            ctx.f1.f64 = boost;
            Call(ctx, base, sub_8232CFE0, rider, effect);
        }
    }
    return 0;
})

// Adds one of the four players at this console to all effects of one kind, or takes the player away from them: an effect can
// show only for some of them.
//   In:  r3 which player (0 to 3); r4 what the effects belong to; r5 (bool) add
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821120E8, effects_set_player, {
    const uint32_t which = ctx.r3.u32, owner = ctx.r4.u32, bit = ShiftBit(which);
    const bool add = True(ctx.r5.u32);
    uint32_t handle = Call(ctx, base, sub_820D04C8, TlsSlot(ctx, kEffects), kNone), result = handle;
    while (handle != kNone)
    {
        // {.., +4 bits, .., +48 what it belongs to, .., +66 (byte) one bit for each player who sees it, +67 (byte) the first one}
        const uint32_t effect = TlsElement(ctx, kEffects, handle, 156);
        if (add)
        {
            if (Load32(effect + 48) == owner && (Load32(effect + 4) >> 7 & 1) != 0)
            {
                const int32_t before = Byte(effect + 66);
                const int32_t now = int8_t(bit | uint32_t(before));
                Store8(effect + 66, uint32_t(now));
                // Nobody saw it yet: it begins now
                if (before == 0)
                    Call(ctx, base, sub_82235728, handle, owner, now != 0 ? 1u : 0u, 0u, 0u, kNone, 0u);
            }
        }
        else if (const int32_t before = Byte(effect + 66); (uint32_t(before) & bit) != 0 && Load32(effect + 48) == owner)
        {
            const int32_t now = int8_t(uint32_t(before) & ~bit);
            Store8(effect + 66, uint32_t(now));
            // Nobody sees it any more
            if (now == 0)
                Call(ctx, base, sub_82234C90, effect);
        }
        // The lowest bit that is set
        int32_t players = Byte(effect + 66), first = -1;
        if (players != 0)
            for (first = 0; (players & 1) == 0; ++first)
                players >>= 1;
        Store8(effect + 67, uint32_t(first));
        // The next effect. A handle is the entry's number, and above it a mark that the entry has
        const uint32_t table = TlsSlot(ctx, kEffects);
        result = Call(ctx, base, sub_821EC7B0, table, (handle + 1) & 0xFFFF);
        handle = result == kNone ? kNone : uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * result)) << 16 | result;
    }
    return result;
})

// Lets the game shake the controllers of the players at this console, as strong as their effects say.
//   In:  f1 how much time has gone by
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821372C0, controllers_shake, {
    constexpr uint32_t kNever = 0x828A1EAC, kMotors = 0x827D1DA0 + 340, kShakes = 412, kUsers = 216;
    const double time = ctx.f1.f64;
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t set = frame.Address(0), strengthAt = frame.Address(4);  // a byte for each controller; {left, right}
    Store32(set, 0);
    const auto MayShake = [&] {
        // Not when it is switched off, while a film plays or while the game stands still
        if (Load8(kNever) != 0)
            return false;
        result = Call(ctx, base, sub_82098258);
        if (True(result))
            return false;
        result = Call(ctx, base, sub_820807A0);
        return !True(result);
    };
    if (MayShake())
        for (uint32_t player = 0; player < 4; ++player)
        {
            // {.., +96 for how long each of the eight parts goes on already, ..}
            const uint32_t shake = TlsSlot(ctx, kShakes) + player * 136;
            // How strong is it now, for the left and the right motor?
            result = Call(ctx, base, sub_822172E0, shake);
            Store32(strengthAt, result);
            const uint32_t user = Load32(TlsSlot(ctx, kUsers) + 184 + player * 4);
            for (uint32_t i = 96; i < 128; i += 4)
                StoreFloat(shake + i, Single(Real(shake + i) + time));
            if (user == kNone)
                continue;
            const uint32_t controller = result = Call(ctx, base, sub_8208B0E8, player);
            if (controller == kNone)
                continue;
            const uint32_t motors = kMotors + uint32_t(Half(controller)) * 4;
            Store16(motors, Load16(strengthAt));
            Store16(motors + 2, Load16(strengthAt + 2));
            Store8(set + controller, 1);
        }
    // The others stand still
    for (uint32_t i = 0; i < 4; ++i)
        if (Load8(set + i) == 0)
        {
            Store16(kMotors + i * 4, 0);
            Store16(kMotors + i * 4 + 2, 0);
        }
    return result;
})

// Tells the graphics chip where to draw to: one of the parts of a picture with several.
//   In:  r3 the chip's state; r4 the picture {.., +28 where it is, for each piece of the screen, .., +148 how many pieces}; r5
//        which part
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82183D40, device_set_picture_part, {
    constexpr uint32_t kSetPieces = 0xC0006000, kSetVisible = 0xC0006100, kSetPlace = 0xC0012D01, kSetEnd = 0xC0005B00;
    const uint32_t device = ctx.r3.u32, picture = ctx.r4.u32, offset = ctx.r5.u32 << 5;
    uint32_t place = CommandPlace(ctx, base, device);
    const auto Write = [&](uint32_t word) { Store32(place += 4, word); };
    for (const uint32_t word : {8712u, 6u, 0x12000u, 0x20000u})
        Write(word);
    uint32_t result = place;
    Write(0);
    const uint32_t pieces = Load32(picture + 148);
    // The whole screen at once: just one place
    if (pieces <= 1)
    {
        Write(8997);
        Write(ChipPlace(Load32(picture + 28) + offset));
    }
    else
    {
        // Each piece of the screen has a place of its own: switch to the piece, then set it
        Write(kSetVisible);
        Write(0);
        for (uint32_t i = 0; i < pieces; ++i)
        {
            const uint32_t at = Load32(picture + 28 + i * 4) + offset, shift = i * 2 & 63;
            for (const uint32_t word : {kSetPieces, shift > 31 ? 0 : 3u << shift, kSetPlace, 0x40325u, ChipPlace(at)})
                Write(word);
            Store32(device + 48, place);
            if (place > Load32(device + 56))
                place = result = Call(ctx, base, sub_82147618, device);
        }
        // And back to all pieces
        for (const uint32_t word : {kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)})
            Write(word);
    }
    Write(kSetEnd);
    Write(21);
    Store32(device + 48, place);
    // Some settings must be sent again
    Store64(device + 16, Load64(device + 16) | 8 | uint64_t(1) << 57 | uint64_t(1) << 56);
    return result;
})

// Begins another setting for which parts of the picture are drawn, inside the ones that are active.
//   In:  r3 the chip's state; r4 (byte) kept with it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218F2D8, device_begin_pieces_setting, {
    const uint32_t device = ctx.r3.u32, active = (Load8(device + 12179) + 1) & 0xFF;
    Store8(device + 12114 + active, ctx.r4.u32);
    return SendPieces(ctx, base, device, active);
})

// Moves the numbers that shake a player's picture or let it swing back: each follows a curve that was chosen when it began.
//   In:  r3 which player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82203950, screen_swings_step, {
    constexpr uint32_t kSwings = 716, kCounts = 0x82745EB0, kLimits = 0x82035DA8;
    constexpr uint32_t kThree = 0x82032900, kTwo = 0x820397E4, kSquare = 0x8202B100;
    const uint32_t table = TlsSlot(ctx, kSwings), swing = table + ctx.r3.u32 * 968 + 4, begins = swing + 200;
    ppc::FlushModeOff flushModeOff(ctx);
    const double none = Real(kZero), cube = Real(kThree), linear = Real(kTwo), square = Real(kSquare), fixed = Real(kFar);
    uint32_t result = ctx.r3.u32, first = 0;
    // Six kinds, each with a few numbers. All numbers of all kinds are behind each other
    for (uint32_t kind = 0; kind < 6; ++kind)
    {
        const uint32_t countAt = kCounts + kind * 2, begin = begins + kind * 4, values = swing + 548 + first;
        const double age = Single(Real(begin) - Real(table));
        // It has not begun, or is over: all of its numbers are 0
        if (!(age > none))
            result = Call(ctx, base, sub_8258E5C0, values, 0u, uint32_t(Short(countAt)) * 4);
        else
        {
            const double age2 = Single(age * age), age3 = Single(age2 * age), most = Real(kLimits + kind * 4);
            for (int32_t i = 0; i < Short(countAt); ++i)
            {
                // How fast a curve of the fourth degree rises: its four parts are kept in four lists
                const uint32_t at = values + uint32_t(i) * 4;
                const double c3 = Single(Real(at + 52) * age3), c2 = Single(Single(Real(at + 104) * age2) * square);
                const double c1 = Single(Real(at + 156) * age);
                double value = Single(c3 * cube + c2);
                value = Single(c1 * linear + value);
                value = Single(Real(at + 208) * fixed + value);
                StoreFloat(at, value);
                if (!(value > most) && !(value < -most))
                    continue;
                // Out of bounds: this kind ends, and all others that began together with it
                for (uint32_t other = 0; other < 6; ++other)
                    if (other != kind && Real(begins + other * 4) == Real(begin))
                        StoreFloat(begins + other * 4, none);
                StoreFloat(begin, none);
            }
        }
        first += uint32_t(Short(countAt)) * 4;
    }
    return result;
})

// Works out the arguments of a script function, one after the other. That may take the thread some time, so the script function is
// called again after each of them. What must be kept until then lies on the thread's own stack.
//   In:  r3 the script's thread; r4 how many arguments; r5 their types, two bytes each; r6 (bool) it is called for the first time
//   Out: r3 the arguments, four bytes each, or 0 = one of them is being worked out, or the stack is full
// (name unconfirmed)
H3_REPLACE_INT(8224DAC0, script_arguments_evaluate, {
    // The address of the scripts' parts, 24 bytes each {.., +4 its type, +8 the next one, .., +16 the first argument of a call}
    constexpr uint32_t kScriptThreads = 108, kScriptParts = 0x827EA8E0;
    const uint32_t threadId = ctx.r3.u32, types = ctx.r5.u32, isFirstTime = ctx.r6.u32,
                   thread = TlsElement(ctx, kScriptThreads, threadId, 1316);
    const int32_t count = Half(ctx.r4.u32);
    GuestFrame frame(ctx, base, 96);
    const uint32_t range = frame.Address(0);
    // On the thread's stack: the arguments, how many are done, and the next one in the script
    const uint32_t arguments = Call(ctx, base, sub_8224D840, threadId, uint32_t(count) * 4, 2u, range);
    const uint32_t doneAt = Call(ctx, base, sub_8224D840, threadId, 2u, 1u, 0u);
    const uint32_t nextAt = Call(ctx, base, sub_8224D840, threadId, 4u, 2u, 0u);
    // The stack is full
    if (arguments == 0 || doneAt == 0 || nextAt == 0)
        return arguments;
    const auto Part = [&](uint32_t handle) { return Element(Load32(kScriptParts), handle, 24); };
    if (True(isFirstTime))
    {
        // The first part of a call is the function's name, the arguments come after it
        Store16(doneAt, 0);
        const uint32_t call = Load32(thread + uint32_t(Short(thread + 16)) + 36);
        Store32(nextAt, Load32(Part(Load32(Part(call) + 16)) + 8));
    }
    // All of them are done
    const int32_t done = Short(doneAt);
    if (done >= count)
        return arguments;
    // The script has another type here than the function wants
    const uint32_t next = Load32(nextAt);
    if (Load16(Part(next) + 4) != Load16(types + uint32_t(done) * 2))
        return arguments;
    // Let the thread work it out, and say where on its stack the result goes: {kind 1, where}
    const uint32_t where = uint32_t(done) * 4 + Load16(range);
    Store32(range, 0);
    Store16(range + 2, where);
    Store16(range, 1);
    Call(ctx, base, sub_820AAF90, threadId, next, Load32(range), 0u);
    Store32(nextAt, Load32(Part(Load32(nextAt)) + 8));
    Store16(doneAt, Load16(doneAt) + 1);
    return 0;
})

// Moves the bones of a face, for speaking and blinking, on top of what the other animations did.
//   In:  r3 the animation state; r4, r6, r7, r8, r10 passed on; f1 how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8228F788, mixing_board_apply_faces, {
    constexpr uint32_t kBlends = 0x8279D458, kKnown = 0x827C88A4, kPart = 0x827C8888, kPartOfWhole = 0x82000A04;
    const uint32_t animations = ctx.r3.u32, a = ctx.r4.u32, c = ctx.r6.u32, d = ctx.r7.u32, e = ctx.r8.u32, g = ctx.r10.u32;
    const double strength = ctx.f1.f64;
    uint32_t result = animations;
    // There are only three mixing boards
    if (Load32(animations + 116) > 2)
        return result;
    // {.., +52 where the faces are, +56 how many}: one for bipeds, none for vehicles and giants
    const uint32_t blend = kBlends + Load32(animations + 116) * 300;
    const int32_t count = int32_t(Load32(blend + 56));
    GuestFrame frame(ctx, base, 144);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t weightAt = frame.Address(0);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t overlay = Load32(blend + 52) + animations + 176 + uint32_t(i) * 92;
        if (!AnimationIsPlaying(overlay))
            continue;
        ctx.f1.f64 = strength;
        const uint32_t kind = uint32_t(Byte(overlay + 15));
        ctx.r5.u64 = kind;
        if (kind != kNone && Load8(overlay + 16) != 0)
        {
            // It depends on a weight of the mixing board (none does so in the game)
            Call(ctx, base, sub_820C0CC8, weightAt, animations, kind, uint32_t(Load8(overlay + 16)));
            // The game works this number out when it is needed for the first time
            if ((Load32(kKnown) & 1) == 0)
            {
                const uint32_t known = Load32(kKnown) | 1;
                StoreFloat(kPart, Real(kPartOfWhole));
                Store32(kKnown, known);
            }
            ctx.f1.f64 = Single(Single(double(Short(weightAt)) * Real(kPart)) * strength);
        }
        // Add what this one moves
        result = Call(ctx, base, sub_822FDC10, overlay, a, ctx.r5.u32, c, d, e, 0u, g);
    }
    return result;
})

// Lists all seats of a vehicle, and those of everything that is attached to it.
//   In:  r3 the vehicle; r4 the list, 12 bytes each {object, +4 which seat, +8 the seat's settings}; r5 where the count is; r6 how
//        many at most; r7 (bool) also of vehicles that are switched off
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232E920, vehicle_list_seats, {
    constexpr uint32_t kUnits = 0x1003;  // one bit for each type of object that can have seats
    const uint32_t object = ctx.r3.u32, list = ctx.r4.u32, countAt = ctx.r5.u32, mostWhole = ctx.r6.u32, all = ctx.r7.u32;
    const int32_t most = Half(mostWhole);
    if (Short(countAt) >= most)
        return object;
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    // Its own seats
    if ((ShiftBit(Load8(entry + 3)) & kUnits) != 0 && (True(all) || (Load32(data + 276) >> 2 & 1) == 0))
    {
        const uint32_t tag = TagData(Load32(data));
        for (int32_t i = 0; i < int32_t(Load32(tag + 672)) && Short(countAt) < most; ++i)
        {
            const uint32_t seat = list + uint32_t(Short(countAt)) * 12;
            Store16(seat + 4, uint32_t(i));
            Store32(seat, object);
            Store32(seat + 8, Load32(tag + 676) + uint32_t(i) * 228);
            Store16(countAt, Load16(countAt) + 1);
        }
    }
    if (Short(countAt) >= most)
        return object;
    // Turrets and the like are vehicles too
    uint32_t child = Load32(data + 12);
    while (child != kNone)
    {
        const uint32_t its = Data(ctx, child);
        if ((ShiftBit(uint32_t(Byte(its + 154))) & kUnits) != 0 && (Load32(its + 4) >> 26 & 1) != 0)
            Call(ctx, base, sub_8232E920, child, list, countAt, mostWhole, all);
        child = Load32(its + 8);
    }
    return child;
})

// Changes a number from 0 to 1 that the level's script or a control sets, such as how far a door is open, and wakes all objects
// that depend on it.
//   In:  r4 which one, or kNone; f1 the number
//   Out: r3 (bool) it is another one now
// (name unconfirmed)
H3_REPLACE_INT(82358938, device_group_set, {
    constexpr uint32_t kGroups = 296, kMachines = 400;  // the types of objects that can belong to one
    const uint32_t group = ctx.r4.u32;
    const double value = ClampToUnit(ctx.f1.f64);
    ppc::FlushModeOff flushModeOff(ctx);
    if (group == kNone)
        return 0;
    // {.., +2 bits: 1 can only change once, 2 has changed, +4 the number}
    const uint32_t entry = TlsElement(ctx, kGroups, group, 12);
    // Nothing new, or it may not change any more
    if (Real(entry + 4) == value || (Load16(entry + 2) & 3) == 3)
        return 0;
    StoreFloat(entry + 4, value);
    Store16(entry + 2, Load16(entry + 2) | 2);
    GuestFrame frame(ctx, base, 112);
    // Go through all objects that can belong to a group
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, kMachines);
    while (True(Call(ctx, base, sub_82103118, search)))
    {
        const uint32_t data = Load32(search), object = Load32(search + 20), tag = TagData(Load32(data));
        if (Load32(data + 356) == group)
        {
            // Switched on or off by it: that has an effect of its own
            Call(ctx, base, sub_820A8988, object, 0x20000u);
            Call(ctx, base, sub_823592B0, object, Load32(tag + (value > Real(kZero) ? 372 : 356)));
            Call(ctx, base, sub_820E2C20, object);
        }
        if (Load32(data + 368) == group)
        {
            // Moved by it
            Call(ctx, base, sub_820A8988, object, 0x8000u);
            Call(ctx, base, sub_820E2C20, object);
        }
    }
    return 1;
})

// A new creature (an infection form).
//   In:  r3 the creature; r4 how it was described when it was made; r5 where to note that it failed
//   Out: r3 (bool) it worked
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235D4F8, creature_new, {
    const uint32_t object = ctx.r3.u32, described = ctx.r4.u32, failedAt = ctx.r5.u32, settings = TagData(Load32(Data(ctx, object)));
    uint32_t data = Data(ctx, object);
    StoreFloat(data + 436, Real(kZero));
    Store16(data + 366, 0xFFFF);
    Store32(data + 444, object);
    Store8(data + 442, 0);
    for (const uint32_t at : {440u, 364u, 572u, 570u})
        Store16(data + at, 0);
    Call(ctx, base, sub_820D3650, data + 376);
    // It needs animations, and if a weapon or the like is described, room for that
    bool works = Short(Data(ctx, object) + 336) != -1;
    if (works)
    {
        if (const int32_t what = Short(described + 308); what != -1)
        {
            Store32(data + 368, uint32_t(what));
            works = True(Call(ctx, base, sub_820E3120, object, 372u, uint32_t(Load16(described + 310)),
                              uint32_t(Load16(described + 312))));
            data = Data(ctx, object);
        }
        else
            Store32(data + 368, kNone);
    }
    if (!works)
    {
        Store8(failedAt, 1);
        return 0;
    }
    // Whose side is it on? In the campaign (1), its own settings decide if nothing else does
    const int32_t team = Half(Load32(described + 100));
    Store16(data + 366, uint32_t(team));
    if (Load32(TlsSlot(ctx, kGame) + 16) == 1 && (team == 0 || team == -1))
        Store16(data + 366, Load16(settings + 252));
    // The first state of its motor
    const bool flies = (Load32(settings + 272) >> 4 & 1) != 0;
    Call(ctx, base, sub_8236D508, data + uint32_t(Short(data + 358)), object, flies ? h3::native::motor_states::kCreatureAirborne
                                                                               : h3::native::motor_states::kCreatureGround);
    return 1;
})

// Finds everything that belongs together because it is close: beginning with one, all that touch it, all that touch those, and
// so on.
//   In:  r3 the list {.., +2 how many, .., +20 each: 20 bytes {x, y, .., +8 how large}}; r5 which one to begin with, or -1; r6
//        where to put one bit for each; f1 how far apart they may be and still touch
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82569990, circles_find_connected, {
    const uint32_t list = ctx.r3.u32, begin = ctx.r5.u32, bits = ctx.r6.u32;
    const double margin = ctx.f1.f64;
    GuestFrame frame(ctx, base, 560);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t waiting = frame.Address(0);  // those that were found, but not yet looked at
    uint32_t result = Call(ctx, base, sub_8258E5C0, bits, 0u, uint32_t((Short(list + 2) + 31) >> 5) * 4);
    const int32_t start = Half(begin);
    if (start == -1)
        return result;
    // One bit for each, 32 in a word
    const auto WordOf = [&](int32_t i) { return bits + uint32_t(i >> 5) * 4; };
    const auto Set = [&](int32_t i) { Store32(WordOf(i), Load32(WordOf(i)) | 1u << (i & 31)); };
    Store16(waiting, begin);
    Set(start);
    int32_t count = 1;
    // Take one that was found, and look for all that touch it
    while (count > 0)
    {
        --count;
        const uint32_t one = list + 12 + uint32_t(Short(waiting + uint32_t(count) * 2)) * 20;
        // Those before the first one can't touch it, or somebody would have begun with them
        for (int32_t i = Half(uint32_t(start) + 1); i < Short(list + 2); i = Half(uint32_t(i) + 1))
        {
            if ((Load32(WordOf(i)) & 1u << (i & 31)) != 0)
                continue;
            const uint32_t other = list + 12 + uint32_t(i) * 20;
            const double reach = Single(Single(Real(other + 16) + margin) + Single(Real(one + 16) + margin));
            const double y = Single(Real(other + 12) - Real(one + 12)), x = Single(Real(other + 8) - Real(one + 8));
            if (Single(x * x + Single(y * y)) > Single(reach * reach))
                continue;
            Store16(waiting + uint32_t(count) * 2, uint32_t(i));
            result = waiting;
            count = Half(uint32_t(count) + 1);
            Set(i);
        }
    }
    return result;
})

// Adds a place where a body touches another one to the body's list of up to 60. Dust, sparks and sounds are made there. If the
// list is full,
// the contact that matters least makes room.
//   In:  r3 the list {where the entries are, +4 how many, +8 for how many there is room}; r4 its kind; r5 (bool) others may make
//        room; r6 a byte; r7, r8, r9 kept with it; r10 a byte; f1 how much it matters; f2 how strong; and four more on the stack
//   Out: r3 which entry, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82106B50, contact_list_add, {
    constexpr uint32_t kSize = 68, kMost = 60;
    const uint32_t list = ctx.r3.u32, kind = ctx.r4.u32, replace = ctx.r5.u32, byte1 = ctx.r6.u32, a = ctx.r7.u32, b = ctx.r8.u32;
    const uint32_t c = ctx.r9.u32, byte2 = ctx.r10.u32, stack = ctx.r1.u32, before = Load32(stack + 84), settings = Load32(stack + 92);
    const uint32_t short1 = Load16(stack + 118), short2 = Load16(stack + 126);
    const double matters = ctx.f1.f64, loud = ctx.f2.f64;
    // The list is full
    if (int32_t(Load32(list + 4)) >= int32_t(kMost))
    {
        if (!True(replace))
            return kNone;
        // The one that matters least, of those that have no effect yet
        int32_t least = -1;
        double lowest = Real(kLargest);
        const int32_t count = int32_t(Load32(list + 4));
        uint32_t entry = Load32(list);
        for (int32_t i = 0; i < count; ++i, entry += kSize)
            if (Real(entry + 44) < lowest && Load32(entry + 4) == kNone)
            {
                least = i;
                lowest = Real(entry + 44);
            }
        if (least == -1)
            return kNone;
        // Take that one out
        Call(ctx, base, sub_82106EF8, list, uint32_t(least));
    }
    // More room, twice as much each time. The two highest bits of that number say something else
    const uint32_t index = Load32(list + 4), needed = index + 1;
    uint32_t room = Load32(list + 8) & 0x3FFFFFFF;
    if (int32_t(room) < int32_t(needed))
    {
        room *= 2;
        if (int32_t(needed) >= int32_t(room))
            room = needed;
        Call(ctx, base, sub_8260C180, list, room, kSize);
    }
    // The new one goes to the end
    const uint32_t entry = Load32(list) + index * kSize;
    Store32(list + 4, needed);
    if (entry == 0)
        return index;
    // Fill the new entry. It has no effect yet
    Store32(entry, a);
    Store32(entry + 8, b);
    Store32(entry + 4, kNone);
    Store16(entry + 12, short1);
    Store16(entry + 14, short2);
    // What the materials say: worked out once, and kept with it
    const uint32_t value = Call(ctx, base, sub_820FE330, settings);
    StoreFloat(entry + 52, matters);
    Store32(entry + 20, c);
    StoreFloat(entry + 56, loud);
    Store16(entry + 60, kind);
    Store8(entry + 64, byte2);
    Store32(entry + 16, value);
    Store16(entry + 62, 1);
    Store8(entry + 65, Call(ctx, base, sub_82104E40, before));
    Store8(entry + 66, Call(ctx, base, sub_82104E40, settings));
    Store8(entry + 67, byte1);
    return index;
})

// Sets a picture that shaders read to one that belongs to one of the level's skies, or to a plain one if there is none.
//   In:  r3 which of the chip's places; r4 which of the sky's pictures; r5 which sky, or kNone
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217A320, texture_set_from_sky, {
    constexpr uint32_t kInUse = 0x828A1ECC, kBorder = 0x828C4708;
    const uint32_t place = ctx.r3.u32, picture = ctx.r4.u32, sky = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // Tries the picture of the sky. That is only possible if the sky is in use, and has pictures, and as many of them
    const auto SetFromSky = [&] {
        if (picture == kNone || sky > 15 || (Load32(kInUse) >> sky & 1) == 0)
            return false;
        const uint32_t its = Load32(Load32(kScenario) + 24) + sky * 108, tag = Load32(its + 84);
        if (Load32(its + 12) == kNone || tag == kNone)
            return false;
        if (int32_t(picture) < 0 || int32_t(picture) >= int32_t(Load32(TagData(tag) + 96)))
            return false;
        return True(Call(ctx, base, sub_8216FF90, place, tag, picture));
    };
    // The plain one
    if (!SetFromSky())
    {
        const uint32_t plain = Load32(Load32(kGlobals) + 1272);
        const uint32_t found = Call(ctx, base, sub_82185FF0, frame.Address(0), plain != kNone ? TagData(plain) : 0, 2u);
        Call(ctx, base, sub_82167948, place, found);
    }
    // What happens at the picture's edges: 1 for each of its three directions
    uint32_t result = Call(ctx, base, sub_82167BE0, place, 1u, 1u, 1u);
    // Read it in the usual way, if the chip was set to another one
    if (Load32(kFilters + place * 4) != 0)
    {
        if (place < 26)
            Store32(kFilters + place * 4, 0);
        result = Call(ctx, base, sub_82195E88, Load32(kDevice), place, 0u, 0u);
    }
    // The color outside the picture, and a mark that it must be sent
    const uint32_t device = Load32(kDevice);
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 60);
    for (uint32_t at = 6268; at >= 6256; at -= 4)
        StoreFloat(device + at, Real(kBorder));
    return result;
})

// Reads bytes from a stream (a sound file or the like) that is loaded piece by piece in the background.
//   In:  r3 the stream {.., +4 its pieces, 32 bytes each {where, +4 how many bytes it takes, .., +12 how many were read, .., +20
//        how many are there}, .., +128 which piece is read now, .., +133 (byte) nothing is there yet, +134 (byte) the end was
//        reached}; r4 where to put them; r5 how many; r6 where to put how many it were
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821EE360, stream_read, {
    constexpr uint32_t kState = 0x82949AD8;  // 1: streams are switched off
    const uint32_t stream = ctx.r3.u32, readAt = ctx.r6.u32;
    uint32_t to = ctx.r4.u32, result = stream;
    int32_t left = int32_t(ctx.r5.u32);
    Store32(readAt, 0);
    if (Load32(kState) == 1)
        return result;
    // Is it ready to be read?
    result = Call(ctx, base, sub_821EE9B0, stream);
    if (!True(result))
        return result;
    const uint32_t mode = Load32(stream + 104);
    if (Load32(kState) == 1 || mode < 1)
        return result;
    if (mode > 1 && Load32(stream + 108) != 0)
    {
        // It was used for something else: begin again where the reader is
        Call(ctx, base, sub_821EE518, stream);
        Store32(stream + 128, 0);
        Store32(stream + 116, Load32(stream + 120));
        result = Call(ctx, base, sub_821EE690, stream);
        Store32(stream + 108, 0);
    }
    // Copy out of one piece after the other
    while (left > 0)
    {
        const uint32_t piece = stream + Load32(stream + 128) * 32 + 4;
        const uint32_t loaded = Load32(piece + 20);
        std::atomic_thread_fence(std::memory_order_acquire);
        int32_t count = int32_t(loaded - Load32(piece + 12));
        if (left <= count)
            count = left;
        if (count > 0)
        {
            result = Call(ctx, base, sub_8258E090, to, Load32(piece) + Load32(piece + 12), uint32_t(count));
            Store32(piece + 12, Load32(piece + 12) + uint32_t(count));
        }
        else
        {
            // This piece has nothing more: is it finished, or is the rest still on its way?
            const uint32_t there = Load32(piece + 20);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (there == Load32(piece + 4))
                result = Call(ctx, base, sub_821EED68, stream);
            else
                Store8(stream + 133, 1);
        }
        Store32(readAt, Load32(readAt) + uint32_t(count));
        to += uint32_t(count);
        left -= count;
        if (Load8(stream + 134) != 0)
        {
            result = Call(ctx, base, sub_821EE278, stream);
            break;
        }
        if (count == 0 && Load8(stream + 133) != 0)
            break;
    }
    Store32(stream + 120, Load32(stream + 120) + Load32(readAt));
    return result;
})

// Begins to load a sound's data from the disc into the store for such data.
//   In:  r3 the sound's tag; r4 its entry {where in the file, +4 how many bytes, +8 its place in the store}; r5 where to note that
//        it failed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F62D0, sound_data_load, {
    constexpr uint32_t kPiecesAt = 0x827E3634, kMemoryAt = 0x827E3638, kCacheAt = 0x827E363C, kFiles = 0x8274B8A0;
    const uint32_t tag = ctx.r3.u32, entry = ctx.r4.u32, failedAt = ctx.r5.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t target = frame.Address(0);  // {where, +4 how many bytes}
    Store8(failedAt, 0);
    // Room for it, in whole blocks of 4096 bytes
    uint32_t size = Load32(entry + 4) & 0x03FFFFFF;
    if ((size & 0xFFF) != 0)
        size = (size | 0xFFF) + 1;
    const uint32_t handle = Call(ctx, base, sub_82141A08, Load32(kCacheAt), kNone, size, 0u);
    if (handle == kNone)
        return handle;
    const uint32_t cache = Load32(kCacheAt), pieces = Load32(kPiecesAt), shift = Load32(cache + 60) & 63;
    const uint32_t block = Load32(Element(Load32(cache + 112), handle, 24) + 8);
    const uint32_t memory = (shift > 31 ? 0 : block << shift) + Load32(kMemoryAt);
    Call(ctx, base, sub_821018A0, pieces, handle);
    Store32(target, memory);
    Store32(target + 4, size);
    Store32(entry + 8, handle);
    // The store notes whose data it is
    const uint32_t piece = Element(Load32(kPiecesAt), handle, 40);
    Store32(piece + 32, tag);
    Store32(piece + 36, entry);
    Store8(piece + 2, 0);
    Store8(piece + 3, 0);
    const uint32_t data = TagData(tag), file = Load32(data + 24);
    uint32_t begun = 0;
    if (file != kNone)
    {
        // Sounds of some classes must not come late
        const int32_t kind = Byte(data + 2);
        const bool urgent = kind == 47 || kind == 46 || kind == 45 || kind == 32 || kind == 38;
        begun = Call(ctx, base, sub_821B3510, Load32(kFiles), file, urgent ? 1u : 0u, Load32(entry),
                     Load32(entry + 4) & 0x03FFFFFF, Whole{Load64(target)}, piece + 4);
        if (True(begun))
            return begun;
    }
    // It could not begin: give the room back
    Store8(failedAt, 1);
    return Call(ctx, base, sub_82286E08, Load32(kCacheAt), handle, 0u);
})

// Takes somebody out of a vehicle at another place, or moves an object and gives it another speed.
//   In:  r3 object; r4 and r5 for the called function; r6 and r7 how much faster it should move and turn, or 0 for each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82318D78, object_add_speed, {
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, move = ctx.r6.u32, turn = ctx.r7.u32;
    GuestFrame frame(ctx, base, 112);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t whoAt = frame.Address(0), turning = frame.Address(8), moving = frame.Address(24);
    // Bit 4: it rests, and must be woken
    const auto Wake = [&](uint32_t which) {
        if ((Load32(Data(ctx, which) + 172) >> 4 & 1) != 0)
            Call(ctx, base, sub_8232F940, which);
    };
    Wake(object);
    // Does it carry on what somebody else does?
    if (True(Call(ctx, base, sub_821BDC30, object, a, b, move, turn, whoAt, moving, turning)))
    {
        const uint32_t who = Load32(whoAt), data = Data(ctx, who);
        Wake(who);
        const uint32_t result = Call(ctx, base, sub_820E2B70, who, moving, turning);
        if (move != 0 && Short(data + 180) >= 0)
            Store16(data + 180, 0);
        return result;
    }
    // Its own speed and what comes to it
    Call(ctx, base, sub_8209CB80, object, moving, turning);
    if (move != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(moving + i, Single(Real(move + i) + Real(moving + i)));
    if (turn != 0)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(turning + i, Single(Real(turn + i) + Real(turning + i)));
    const uint32_t newMoving = move != 0 ? moving : 0, newTurning = turn != 0 ? turning : 0;
    Call(ctx, base, sub_82318C60, object, newMoving, newTurning, 1u);
    return Call(ctx, base, sub_820E2C88, object, newMoving, newTurning, 1u);
})

// Has the graphics chip move the parts of all light volumes (such as the cones of light of lamps in fog).
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82463BA0, light_volumes_update_on_chip, {
    const EffectPass pass{484, 0x827BF2F4, 0x827BF420, 120, 0x827BF340, 3, 64, 512, 0x828C4428, 144};
    return UpdateEffects(ctx, base, pass, [&](uint32_t effect, uint32_t state) {
        if (Load32(effect + 8) != kNone)
            Call(ctx, base, sub_8214E2F8, effect, state);
    });
})

// Has the graphics chip move the parts of all beams (such as lasers and lightning).
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82464B90, beams_update_on_chip, {
    const EffectPass pass{488, 0x827BF508, 0x827BF690, 120, 0x827BF570, 3, 72, 2048, 0x828C442C, 144};
    return UpdateEffects(ctx, base, pass, [&](uint32_t effect, uint32_t state) {
        if (Load32(effect + 8) != kNone)
            Call(ctx, base, sub_82464D48, effect, state);
    });
})

// Has the graphics chip move the parts of all contrails (the bands that fast things leave behind). trail_draw draws them.
//   In:  f1 how much time has gone by
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214E138, contrails_update_on_chip, {
    const EffectPass pass{516, 0x827BE978, 0x827BEA08, 96, 0x8313E360, 4, 92, 0x8000, 0x828C43B4, 176};
    const double time = ctx.f1.f64;
    return UpdateEffects(ctx, base, pass, [&](uint32_t effect, uint32_t state) {
        ctx.f1.f64 = time;
        Call(ctx, base, sub_82461A08, effect, ctx.r4.u32, state);
    });
})

// Reads the list of maps that players can choose online: asks the network for it, and takes it over when it is there.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82401108, online_map_list_step, {
    // {.., +20856 (byte) the list is there, +20857 (byte) it failed, .., +20860 the number of the request, +20864 the list}
    constexpr uint32_t kState = 0x83095A50, kRequest = kState + 53636, kPath = 0x82000FFC, kTagText = 0x6D61706D, kListSize = 32772;
    GuestFrame frame(ctx, base, 336);
    const uint32_t sizeAt = frame.Address(0), textAt = frame.Address(4), address = frame.Address(16);
    // The address: a text, then settings
    Store8(address, 0);
    Store32(address + 256, 0);
    Store32(address + 260, 0);
    Store32(address + 264, 600);
    Store32(address + 268, 0);
    Call(ctx, base, sub_82094860, address);
    Call(ctx, base, sub_82094A58, address, kPath);
    Store32(address + 268, 0);
    Call(ctx, base, sub_820933D8, kRequest, address);
    uint32_t result = Call(ctx, base, sub_8208F7E8, kRequest);
    const uint32_t number = Load32(kRequest + 1676);
    if (Load32(kState + 20860) == number)
        return result;  // we have this one already
    result = Call(ctx, base, sub_823A2CC8);
    if (!True(result))
        return result;
    Store32(sizeAt, 0);
    Store32(textAt, 0);
    // How far is it? 1 it runs, 2 it is done
    const uint32_t phase = result = Call(ctx, base, sub_820932E8, kRequest, textAt, sizeAt), listAt = kState + 90300;
    uint32_t list = 0;
    if (const uint32_t text = Load32(textAt); phase == 2 && text != 0)
    {
        if (Load32(kState + 90296) != Load32(kRequest + 1676))
        {
            result = Call(ctx, base, sub_823ADA60, text, Load32(sizeAt), kTagText, 1u, 0u, listAt + 4);
            Store32(listAt, result);
        }
        list = Load32(listAt);
    }
    else
    {
        Store32(listAt, 0);
        Store32(listAt + 4, 0);
    }
    // No list: it still runs, or it failed
    if (list == 0)
    {
        if (phase == 1)
            return result;
        Store8(kState + 20857, 1);
    }
    else if (Load32(list) <= 128)
    {
        Store8(kState + 20856, 1);
        result = Call(ctx, base, sub_8258E090, kState + 20864, list, kListSize);
        Store8(kState + 20857, 0);
    }
    else
    {
        // More maps than there can be: something is wrong with it
        Store8(kState + 20856, 0);
        Store8(kState + 20857, 1);
    }
    Store32(kState + 20860, number);
    return result;
})

// An AI character is touched or pushed by somebody: if that is an enemy, it turns around; if it is a player on its own side, it
// may say something.
//   In:  r3 actor; r4 the character that touched it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251BD70, actor_touched_by, {
    constexpr uint32_t kInvisible = 60, kSay = 20;
    const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, actor = Actor(ctx, handle), data = Data(ctx, object);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t result = Call(ctx, base, sub_820A0538, object, kInvisible, 1u);
    bool enemy = !True(result);
    if (enemy && Load32(data + 364) != kNone)
    {
        // An AI character too: are their sides enemies?
        const uint32_t other = Actor(ctx, Load32(data + 364));
        result = Call(ctx, base, sub_8209C9F8, uint32_t(Short(actor + 32)), uint32_t(Short(other + 32)));
        enemy = True(result);
    }
    if (enemy)
    {
        // Look there for a second
        const double ticks = double(Short(TlsSlot(ctx, kGameTime) + 4));
        const uint32_t time = uint32_t(Half(uint32_t(TruncateToInt32(Single(ticks + Real(kHalf))))));
        Call(ctx, base, sub_825530F0, handle, object, 5u, 2u, time, kNone, kNone, kNone);
        // And know from now on where it is
        result = Call(ctx, base, sub_825538A0, handle, object, 0u, 0u);
        if (result != kNone)
        {
            const uint32_t prop = TlsElement(ctx, kProps, result, 60);
            if (const uint32_t tracking = TrackingOf(ctx, prop); tracking != 0)
                Store16(tracking + 6, 3);
            const uint32_t bits = Load8(prop + 30);
            Store8(prop + 29, 3);
            Store8(prop + 30, (bits & 15) | 3 << 4);
        }
    }
    if (Load32(actor + 904) == kNone && Load32(data + 380) != kNone)
        result = Call(ctx, base, sub_8251E6D0, handle, kSay);
    return result;
})

// Will something that flies or falls hit the level soon, and when? Looks along its way in four short steps.
//   In:  r3 object; r6 what can be hit; r9 where to put the time in seconds, or 0
//   Out: r3 (bool) it will
// (name unconfirmed)
H3_REPLACE_INT(820FCD70, object_time_to_hit, {
    constexpr uint32_t kGravity = 228, kStep = 0x82033BC0, kStepPart = 0x82028BEC, kGravityPart = 0x82000AE8;
    const uint32_t object = ctx.r3.u32, timeOut = ctx.r9.u32;
    const uint64_t what = ctx.r6.u64;  // two sets of flags in one register: which kinds of things count
    GuestFrame frame(ctx, base, 272);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t point = frame.Address(0), way = frame.Address(16), start = frame.Address(32), speed = frame.Address(48);
    const uint32_t hit = frame.Address(64);  // {.., +8 where, .., +32}
    const double gravity = Real(TlsSlot(ctx, kGravity));
    // Where is it, and how fast?
    Call(ctx, base, sub_8209A080, object, start);
    Call(ctx, base, sub_8209CB80, object, speed, 0u);
    Copy(point, start, 12);
    const double step = Real(kStep), part = Real(kStepPart), falls = Single(gravity * Real(kGravityPart));
    double x = Single(Real(speed) * step), y = Single(Real(speed + 4) * step), z = Single(Real(speed + 8) * step), time = Real(kZero);
    StoreFloat(way, x);
    StoreFloat(way + 4, y);
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Each step goes down a little steeper
        z = Single(z - falls);
        StoreFloat(way + 8, z);
        const double length = Single(std::sqrt(Single(z * z + Single(y * y + Single(x * x)))));
        // It hardly moves
        if (std::fabs(length) < Real(kAlmostNothing))
            continue;
        Store16(hit + 32, 0xFFFF);
        if (True(Call(ctx, base, sub_8209D600, Whole{what}, 0u, point, way, object, kNone, kNone, hit)))
        {
            // How much of this step was left to go?
            const double dx = Single(Real(hit + 8) - Real(point)), dy = Single(Real(hit + 12) - Real(point + 4));
            const double dz = Single(Real(hit + 16) - Real(point + 8));
            const double far = Single(std::sqrt(Single(dy * dy + Single(dz * dz + Single(dx * dx)))));
            if (timeOut != 0)
                StoreFloat(timeOut, Single(Single(far / length) * step + time));
            return 1;
        }
        time = Single(time + step);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(point + k, Single(Real(way + k) * part + Real(point + k)));
        x = Real(way);
        y = Real(way + 4);
        z = Real(way + 8);
    }
    return 0;
})

// Sets which small program (shader) the graphics chip runs for each point of the picture, with the numbers that belong to it.
//   In:  r3 the chip's state; r4 the shader {bits, .., +8 when it was used last, .., +40 {.., +20 where its numbers begin}}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214D5B0, device_set_pixel_shader, {
    const uint32_t device = ctx.r3.u32, shader = ctx.r4.u32, last = Load32(device + 12684);
    const uint32_t result = last != 0 ? NoteShaderUse(ctx, base, device, last) : device;
    Store32(device + 12684, shader);
    Store64(device + 16, Load64(device + 16) | 0x120000);
    // Its numbers are behind it, if it has any
    if (shader == 0 || Load32(shader + 60) == 0)
        return result;
    return SetShaderNumbers(ctx, base, device, device + 8, shader + 40 + Load32(shader + 60), result);
})

// Draws a picture over the whole screen, mixed with what is there.
//   In:  r4 the picture's tag, or kNone; r5 which one in it; f1 how strong; f2 how much of what is there goes away; f3 a number for
//        the shader
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218F488, screen_draw_picture, {
    constexpr uint32_t kMixes = 0x8281DAB8, kShader = 0x8204B7A8;
    const uint32_t tag = ctx.r4.u32, which = ctx.r5.u32;
    const double strength = ctx.f1.f64, away = ctx.f2.f64, number = ctx.f3.f64;
    if (tag == kNone)
        return tag;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t found = frame.Address(0), picture = frame.Address(4), size = frame.Address(16), color = frame.Address(32);
    // Find the picture, and let the shaders read it
    Store32(found, kNone);
    Call(ctx, base, sub_821677A0, tag, which, found, frame.Address(8), 0u);
    Store32(picture, Load32(found));
    Call(ctx, base, sub_82167948, 0u, picture);
    Call(ctx, base, sub_82167BE0, 0u, 1u, 1u, 1u);
    if (Load32(kFilters) != 2)
    {
        Store32(kFilters, 2);
        Call(ctx, base, sub_82195E88, Load32(kDevice), 0u, 2u, 2u);
    }
    // How large it is on the screen. These numbers go to the shaders; each change is marked with a bit
    const double one = Real(kOne);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(size + i, one);
    Call(ctx, base, sub_8216EF90, 0u);
    StoreFloat(size + 12, ctx.f1.f64);
    uint32_t device = Load32(kDevice);
    Copy(device + 6048, size, 16);
    const uint32_t mixes = Load32(kMixes);
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 63);
    // How much of what was there stays, for the colors and for how solid it is
    const double stays = Single(one - away);
    StoreFloat(color, stays);
    device = Load32(kDevice);
    StoreFloat(color + 12, stays);
    StoreFloat(color + 4, number);
    StoreFloat(color + 8, strength);
    Copy(device + 6816, color, 16);
    Store64(device + 8, Load64(device + 8) | uint64_t(1) << 51);
    if (mixes != 1)
    {
        // How the chip mixes it with what is there
        device = Load32(kDevice);
        Store32(kMixes, 1);
        Call(ctx, base, sub_82168B98, device, 1u);
        Call(ctx, base, sub_82168C18, device, 0u);
        Call(ctx, base, sub_82168C98, device, 1u);
        Call(ctx, base, sub_82168D18, device, 1u);
    }
    // A rectangle over the whole screen
    return Call(ctx, base, sub_8218F648, kShader, 0u);
})

// Lets a part of an effect that goes on and off begin its next phase, and chooses for how long.
//   In:  r3 the effect; r4 the part {.., +2 (byte) bits: 1 it is on, 2, 4 it was on before, +3 (byte) which of the tag's parts, +4
//        how often, .., +12 for how long already, +16 for how long at all}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822388A0, effect_part_next_phase, {
    constexpr uint32_t kOffTime = 0x8203E8C0, kOnTime = 0x8203E8D8;  // texts for a log
    const uint32_t handle = ctx.r3.u32, partHandle = ctx.r4.u32, table = TlsSlot(ctx, kEffects);
    ppc::FlushModeOff flushModeOff(ctx);
    // The effect, if the handle still means one that exists
    uint32_t effect = 0;
    if (const uint32_t index = handle & 0xFFFF; handle != kNone && int32_t(index) < int32_t(Load32(table + 56)))
    {
        const uint32_t entry = Load32(table + 36) * index + Load32(table + 68);
        if (const int32_t mark = Short(entry); mark != 0 && mark == int32_t(handle) >> 16)
            effect = entry;
    }
    const uint32_t tag = TagData(Load32(effect + 8)), part = TlsElement(ctx, kParts, partHandle, 20), bitsAt = part + 2;
    const uint32_t its = Load32(tag + 48) + Load8(part + 3) * 68;
    const double none = Real(kZero);
    uint32_t result = handle;
    // A random time between two limits; if both are the same, no random number is used up
    const auto ChooseTime = [&](uint32_t limits, uint32_t text) {
        ctx.f1.f64 = Real(limits);
        ctx.f2.f64 = Real(limits + 4);
        if (ctx.f1.f64 != ctx.f2.f64)
            result = Call(ctx, base, sub_82234E78, text, 1u, effect);
        return ctx.f1.f64;
    };
    // From on to off, or from off to on
    Store8(bitsAt, (Load8(bitsAt) ^ 1) & 0xFD);
    StoreFloat(part + 12, none);
    if ((Load8(bitsAt) & 1) == 0)
    {
        const double time = ChooseTime(its + 16, kOffTime);
        StoreFloat(part + 16, time);
        if (time == none)
            Store8(bitsAt, Load8(bitsAt) ^ 1);  // no pause: it goes on at once
    }
    if ((Load8(bitsAt) & 1) == 0)
        return result;
    const double time = ChooseTime(its + 24, kOnTime);
    const uint32_t bits = Load8(bitsAt);
    StoreFloat(part + 16, time);
    if ((bits & 4) != 0)
        Call(ctx, base, sub_82238510, handle, partHandle);
    else
    {
        Store16(part + 4, Load16(part + 4) + 1);
        Call(ctx, base, sub_82236260, handle, partHandle);
    }
    result = Call(ctx, base, sub_82239DB0, handle, partHandle, 1u);
    if ((Load32(tag) >> 2 & 1) == 0)
        Store8(bitsAt, Load8(bitsAt) | 4);
    return result;
})

// A body that the physics moved gets up or lies still: starts the animation for that, from the pose that it has.
//   In:  r3 object; r4 (byte) which state it is in now, also where the animation begins
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82389770, unit_begin_after_physics, {
    constexpr uint32_t kBodies = 0x828C425C, kAnimation = 538;
    const uint32_t object = ctx.r3.u32, state = ctx.r4.u32, data = Data(ctx, object);
    const uint32_t part = data + uint32_t(Short(data + 358)), animation = data + uint32_t(Short(data + 336)), bitsAt = data + 1096;
    const bool first = Byte(part + 14) == -1;
    uint32_t result = object;
    Store8(part + 15, 0);
    Store8(part + 14, state);
    // Do the physics have a body for it that is active?
    if (Load32(data + 160) == kNone || (Load32(Element(Load32(kBodies), Load32(data + 160), 144) + 4) >> 8 & 1) == 0)
        return result;
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // Has it an animation for this?
    const uint32_t found = frame.Address(0);
    result = Call(ctx, base, sub_822FC740, found, TagData(Load32(animation + 124)), kAnimation);
    if (Short(found + 2) < 0)
        return result;
    if (first)
        Store32(part + 16, Load32(TlsSlot(ctx, kGameTime) + 12));
    // While this is prepared, bit 512 is set
    Store16(bitsAt, Load16(bitsAt) | 512);
    Call(ctx, base, sub_8228EE88, animation, Load32(found), 0u);
    if (AnimationIsPlaying(animation))
    {
        ctx.f1.f64 = Single(double(int32_t(state)));
        Call(ctx, base, sub_820EDAF8, animation);
    }
    Call(ctx, base, sub_820ED108, animation, 1u);  // even if nothing plays
    // Take over the pose, and give it to the body in the physics
    Call(ctx, base, sub_82320230, object, 0u);
    Call(ctx, base, sub_820E3258, object);
    Call(ctx, base, sub_82389AE8, object);
    Store16(bitsAt, Load16(bitsAt) & ~512u);
    Call(ctx, base, sub_820E3258, object);
    Call(ctx, base, sub_82320230, object, 1u);
    return Call(ctx, base, sub_823895A0, object);
})

// Finds how an AI character should walk to its next place without a turn that is too sharp: the direction from the step before.
//   In:  r3 actor; r4 where to put how far it is, squared, or 0; r5 where to put the direction, or 0
//   Out: r3 (bool) there is one
// (name unconfirmed)
H3_REPLACE_INT(82518118, actor_get_way_direction, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32), farOut = ctx.r4.u32, directionOut = ctx.r5.u32;
    // {(byte) it has a way, .., +62 (byte) how many steps, +64 each: 28 bytes {kind, .., +12 a place}}
    const uint32_t way = actor + 1836, steps = way + 64;
    if (Load8(way) == 0)
        return 0;
    const uint32_t where = Load16(actor + 932);
    // The next step of kind 1 is the one that it walks to
    int32_t index = 0;
    const int32_t count = Byte(way + 62);
    while (index < count && Load16(steps + uint32_t(index) * 28) != 1)
        index = Half(uint32_t(index) + 1);
    if (index >= count)
        return 0;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    // Where that step is, and where the one before it is; before the first one, that is the actor itself
    const uint32_t before = frame.Address(0), there = frame.Address(16), place = frame.Address(32), self = actor + 920;
    Call(ctx, base, sub_820C51D0, steps + uint32_t(index) * 28 + 12, before);
    Call(ctx, base, sub_820C1300, where, before, there);
    if (index == 0)
        Copy(before, self, 12);
    else
    {
        Call(ctx, base, sub_820C51D0, steps + uint32_t(index - 1) * 28 + 12, place);
        Call(ctx, base, sub_820C1300, where, place, before);
    }
    const double bx = Real(before), by = Real(before + 4), none = Real(kZero);
    const double x = Single(bx - Real(self)), z = Single(Real(before + 8) - Real(self + 8)), y = Single(by - Real(self + 4));
    // Level with the ground
    StoreFloat(before, Single(Real(there) - bx));
    const double dy = Single(Real(there + 4) - by);
    StoreFloat(before + 8, none);
    StoreFloat(before + 4, dy);
    const double far = Single(y * y + Single(z * z + Single(x * x)));
    Call(ctx, base, sub_8209B308, before);
    if (!(ctx.f1.f64 > none))
        return 0;
    if (farOut != 0)
        StoreFloat(farOut, far);
    if (directionOut != 0)
        Copy(directionOut, before, 12);
    return 1;
})

// Prepares the commands that make the graphics chip forget what it has read from parts of the memory that have changed since.
//   In:  r3 the chip's state; r4 where to put where they are; r5 where to put how many words, 0 if nothing is needed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147718, device_prepare_forget, {
    constexpr uint32_t kWaitFor = 0xC0043C00, kForget = 2609, kWords = 11;
    const uint32_t device = ctx.r3.u32, placeOut = ctx.r4.u32, countOut = ctx.r5.u32, changedAt = device + 11816;
    // {from, to} of what has changed; "nothing" is from the end to the beginning
    const bool changed = Load64(changedAt) != 0xFFFFFFFF, more = (Load8(device + 10942) >> 2 & 1) != 0;
    const uint32_t count = ((changed ? 1 : 0) + (more ? 1 : 0)) * kWords;
    if (count == 0)
    {
        Store32(countOut, 0);
        return device;
    }
    GuestFrame frame(ctx, base, 112);
    uint32_t begin;
    do
        begin = Call(ctx, base, sub_821478D8, device, count, 32u);
    while (begin == 0);
    uint32_t place = begin - 4;
    // Forget a range, in whole blocks of 4096 bytes, and wait until that is done
    const auto Forget = [&](uint32_t how, uint32_t from, uint32_t to) {
        for (const uint32_t word : {kForget, how, 0x10A2Fu, to - from, from, kWaitFor, 3u, kForget, 0u, 0x80000000u, 8u})
            Store32(place += 4, word);
    };
    if (changed)
    {
        // Takes the range, and leaves "nothing" there in one step
        const uint32_t from = frame.Address(0), to = frame.Address(4);
        Call(ctx, base, sub_825A3970, changedAt, from, to);
        Forget(0x03000000, Load32(from) & ~0xFFFu, (Load32(to) + 0xFFF) & ~0xFFFu);
    }
    if (more)
        Forget(0x01000000, ChipPlace(Load32(device + 14888)) & ~0xFFFu, (ChipPlace(Load32(device + 14892)) + 0xFFF) & ~0xFFFu);
    Store32(placeOut, ChipPlace(begin));
    Store32(countOut, count);
    return kForget;
})

// Makes a new effect of the third kind at a place, with all its parts.
//   In:  r3 type; r4 the place; r5 where it is and points; r6 where its random numbers begin
//   Out: r3 the effect, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822B4D28, place_effect_new3, {
    constexpr uint32_t kThird = 496, kPlaces = 392, kThirdParts = 528, kLimits = 0x828C43A8, kHasRoom = 0x8319A43C;
    const uint32_t which = ctx.r3.u32, type = which & 0xFF, place = ctx.r4.u32, from = ctx.r5.u32, seed = ctx.r6.u32;
    const uint32_t table = TlsSlot(ctx, kThird), limit = Load32(Load32(Load32(kLimits) + 4) + 212) + type * 16;
    // There are enough of this type already
    if (Load32(table + 60) + 1 > Load32(limit + 12))
    {
        Store8(kHasRoom + type, 0);
        return kNone;
    }
    const uint32_t made = Call(ctx, base, sub_820AAE70, table), effect = TlsElement(ctx, kThird, made, 96);
    Store32(effect + 4, kNone);
    Store32(effect + 8, place);
    Store32(effect + 12, kNone);
    // Where it is and points; how it moves: not yet
    Call(ctx, base, sub_8258E090, effect + 20, from, 52u);
    Copy(effect + 84, from + 40, 12);
    Copy(effect + 72, kZeroVector, 12);
    // Its parts become a chain: the effect knows the first one, and each part the next
    const uint32_t tag = TagData(Load32(TlsElement(ctx, kPlaces, place, 48) + 16));
    uint32_t last = 0;
    for (int32_t i = 0; i < int32_t(Load32(tag)); ++i)
    {
        const uint32_t part = Call(ctx, base, sub_822B5308, which, made, uint32_t(i), seed);
        if (part == kNone)
            continue;
        Store32(last != 0 ? last + 4 : effect + 12, part);
        last = TlsElement(ctx, kThirdParts, part, 76);
    }
    Store8(kHasRoom + type, 1);
    return made;
})

// Lets the feet of a creature with many legs stand on the ground: finds for each when it steps, and where to.
//   In:  r3 the creature {.., +1096 its legs, 60 bytes each, .., +13788 how many}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8235EA48, creature_update_legs, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), animation = data + uint32_t(Short(data + 336));
    uint32_t result = object;
    GuestFrame frame(ctx, base, 160);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t place = frame.Address(16), point = frame.Address(56);
    for (int32_t i = 0; i < int32_t(Load32(data + 13788)); ++i)
    {
        // {which node, +4, +16, +28 and +40 what was found, +52 how far the step is, +56 when it ends, +58 (byte) bits: 1 a place
        // is known, +59 (byte) 0 no step, 1 the foot is on the ground, 2 in the air}
        const uint32_t leg = data + 1096 + uint32_t(i) * 60, partAt = leg + 52, whenAt = leg + 56, bitsAt = leg + 58, stateAt = leg + 59;
        if (Load32(leg) == kNone)
            continue;
        const uint32_t before = Load8(stateAt);
        result = Call(ctx, base, sub_8228FB38, animation, uint32_t(i), stateAt, partAt, whenAt);
        if (!True(result))
        {
            // The animation says nothing about this leg: take the state from its settings
            result = Call(ctx, base, sub_822FC658, TagData(Load32(animation + 124)), uint32_t(i), Load32(animation + 132));
            Store8(stateAt, result);
            StoreFloat(partAt, Real(kOne));
            Store16(whenAt, uint32_t(TruncateToInt32(Real(animation + 24))));
        }
        // A step begins or ends: the place is found anew
        if (Load8(stateAt) != before && Load8(stateAt) == 1)
            Store8(bitsAt, Load8(bitsAt) & 0xFE);
        if (before == 0 && Load8(stateAt) == 2)
            Store8(bitsAt, Load8(bitsAt) & 0xFE);
        if ((Load8(bitsAt) & 1) != 0)
            continue;
        // Where will this foot be when the step ends? Then look for the ground there
        result = Call(ctx, base, sub_8235EDB8, object, Load32(leg), uint32_t(Short(whenAt)), place);
        if (!True(result))
            continue;
        Copy(leg + 16, point, 12);
        result = Call(ctx, base, sub_8235EC08, object, point, leg + 28, leg + 40, leg + 4);
        if (True(result))
            Store8(bitsAt, Load8(bitsAt) | 1);
    }
    return result;
})

// Works out from the heights of the ripples how steep the water is at each place: the shader of the water needs that, to
// know in which direction the light goes. Reads "aux_water_interaction_height", draws into "aux_water_interaction_slope".
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244BA60, water_ripples_make_slopes, {
    constexpr uint32_t kMixes = 0x8281DAB8, kRipples = 0x82825D60, kState = 0x828C46AC;
    DrawCloser(ctx, base);
    // Write what is drawn as it is, without mixing it with what is there. The chip is only told if that is new
    const auto MixNothing = [&] {
        if (Load32(kMixes) == 0)
            return;
        const uint32_t device = Load32(kDevice);
        Store32(kMixes, 0);
        Call(ctx, base, sub_82196118, device, 0u);
    };
    // Draw both sides of everything, and write all four colors (15 = one bit for each)
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 0u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    MixNothing();
    Call(ctx, base, sub_8214CEC0, kRipples);
    // The shader for that, what it reads, and where it draws
    Call(ctx, base, sub_8216D438, shaders::kWaterRipple, vertex_types::kRipple, 0u, entry_points::kDynamicLight);
    Call(ctx, base, sub_8217FD48, 1u, surfaces::kAuxWaterInteractionHeight);
    Call(ctx, base, sub_82167BE0, 1u, 1u, 1u, 1u);
    Call(ctx, base, sub_82167CC8, 1u, 2u);
    Call(ctx, base, sub_8214C8A8, 0u, surfaces::kAuxWaterInteractionSlope);
    // Draw one shape over the whole picture: the shader runs once for each place of the water
    Call(ctx, base, sub_8214E9B8, 6u, 0u, 1u);
    MixNothing();
    // Copy the result from the chip's own memory to where other shaders can read it
    Call(ctx, base, sub_82177748, surfaces::kAuxWaterInteractionSlope, surfaces::kNone, 0u, 0u, 0u);
    // Draw into the usual picture again
    Store8(kState, 0);
    return Call(ctx, base, sub_8214C8A8, 0u, surfaces::kAccumLDR);
})

// Chooses what an AI character does next while it hunts a target that it doesn't see any more.
//   In:  r3 actor; r4 which of the eight things that it does; r5 for the called function
//   Out: r3 the choice, or kNone
// (name from the game's own list of behaviors: "stealth_stalk_group")
H3_REPLACE_INT(82572E68, behavior_stealth_stalk_group_decide, {
    constexpr uint32_t kSearch = 27;  // the thing below this one, if it searches already
    const uint32_t handle = ctx.r3.u32, which = ctx.r4.u32, extra = ctx.r5.u32, actor = Actor(ctx, handle);
    const uint32_t thing = ThingOf(actor, Half(which));
    // Is it already searching where the target could be, and is the target too far away to be heard?
    const auto SearchesFar = [&]() -> uint32_t {
        if (Load16(thing + 2) == 0xFFFF || Load16(ThingOf(actor, Half(which + 1))) != kSearch || Load32(actor + 1196) == kNone)
            return 0;
        const uint32_t prop = TlsElement(ctx, kProps, Load32(actor + 1196), 60);
        return Real(prop + 52) > Real(kFar) ? prop : 0;
    };
    if (const uint32_t prop = SearchesFar(); prop == 0)
        Store16(thing + 36, 0);
    else
    {
        // Give up if it saw the target, or if it has looked for long enough
        const uint32_t tracking = TrackingOf(ctx, prop);
        if (Load8(tracking + 6) == 3 || (tracking != 0 && Byte(tracking + 52) <= 0 && Short(tracking + 2) >= 11))
        {
            Store16(thing + 2, 0xFFFF);
            Store16(thing + 4, 3);
            Store8(actor + 1836, 0);
            Store32(actor + 1892, kNone);
            for (const uint32_t at : {1896u, 2012u, 2014u, 1828u})
                Store16(actor + at, 0);
            Call(ctx, base, sub_8211EAC8, actor + 1724);
        }
    }
    // And then choose as usual
    return Call(ctx, base, sub_820D2AA8, handle, which, extra);
})

// Which of a list of circles (that AI characters must avoid) does a way hit first, and on which side should one go around it?
//   In:  r4 the list {.., +2 how many, .., +12 each: 20 bytes {bits, +4 which object, ..}}; r5 to r9, f1 and f2 passed on; on the
//        stack where to put the object, and bits that say why
//   Out: r3 (bool) it hits one
// (name unconfirmed)
H3_REPLACE_INT(820C92D8, way_find_obstacle, {
    constexpr uint32_t kSettings = 0x8272FAFC;
    const uint32_t list = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32, e = ctx.r9.u32;
    const uint32_t objectOut = Load32(ctx.r1.u32 + 92), whyOut = Load32(ctx.r1.u32 + 100);
    GuestFrame frame(ctx, base, 112);
    const uint32_t found = frame.Address(64);  // {.., +14 which one}
    // More values than fit into the registers go on the stack
    Store32(frame.Address(4), e);
    Store32(frame.Address(60), found);
    Store8(frame.Address(31), 1);
    Store32(frame.Address(52), 0);
    Store8(frame.Address(47), 0);
    Store8(frame.Address(39), 0);
    Call(ctx, base, sub_820C94A0, 1u, list, kNone, a, b, c, d, Load32(kSettings));
    const int32_t index = Short(found + 14);
    if (index < 0 || index >= Short(list + 2))
        return 0;
    const uint32_t circle = list + 12 + uint32_t(index) * 20, bits = Load16(circle);
    Store32(objectOut, Load32(circle + 4));
    // The first of the circle's bits that is set becomes another one
    constexpr struct { uint32_t is, becomes; } kReasons[] = {{0x10, 4}, {0x200, 128}, {0x40, 8}, {0x20, 2}, {0x100, 16}, {0x80, 32}, {8, 64}};
    for (const auto& reason : kReasons)
        if ((bits & reason.is) != 0)
        {
            Store16(whyOut, Load16(whyOut) | reason.becomes);
            break;
        }
    return 1;
})

// How loud does somebody hear a sound? Works out where the sound comes from, and into which direction it goes, as the listener
// sees it.
//   In:  r3 which listener (each player on this console is one); r4 where the sound is {.., +3 (byte) its kind in the upper four
//        bits: 1 = in the world, else already as the listener sees it, .., +12 a point, +24 a rotation}; r5 the sound's tag; r6
//        where to put how loud, 0 to 1; r7 passed on; r8 where to put the point
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213D348, sound_get_volume_for_listener, {
    constexpr uint32_t kListeners = 0x827D1F10;
    const uint32_t which = ctx.r3.u32, source = ctx.r4.u32, tag = ctx.r5.u32, volumeOut = ctx.r6.u32, extra = ctx.r7.u32;
    const uint32_t pointOut = ctx.r8.u32;
    GuestFrame frame(ctx, base, 128);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t direction = frame.Address(0), point = frame.Address(16), turned = frame.Address(32);
    Copy(direction, kZeroVector, 12);
    // Each listener has 80 bytes, with a matrix that says where it is and how it is turned
    const uint32_t matrix = Load32(kListeners) + which * 80 + 184;
    if ((Load8(source + 3) & 0xF0) == 16)
    {
        // In the world: find its nearest point (it may be a line), and turn both to how the listener sees them
        Call(ctx, base, sub_8213B830, source, which, point);
        Call(ctx, base, sub_8209FB10, matrix, point, point);
        if (True(Call(ctx, base, sub_8213D510, source, tag)))
        {
            Call(ctx, base, sub_8209D0D0, turned, source + 24);
            const double x = Real(turned), y = Real(turned + 4), z = Real(turned + 8);
            for (uint32_t i = 0; i < 3; ++i)
            {
                const uint32_t row = matrix + 4 + i * 12;
                StoreFloat(direction + i * 4, Single(Real(row) * x + Single(Real(row + 8) * z + Single(Real(row + 4) * y))));
            }
        }
    }
    else
    {
        // Already as the listener sees it: take both as they are
        Copy(point, source + 12, 12);
        if (True(Call(ctx, base, sub_8213D510, source, tag)))
        {
            Call(ctx, base, sub_8209D0D0, turned, source + 24);
            Copy(direction, turned, 12);
        }
    }
    // From how far and from which side is that? The sound's tag says how loud it is there
    const uint32_t result = Call(ctx, base, sub_821A7940, source, tag, point, direction, extra);
    StoreFloat(volumeOut, ctx.f1.f64);
    Copy(pointOut, point, 12);
    return result;
})

// Looks which of the questions "how much of this was visible?" the graphics chip has answered, and gives up those that nobody
// asks for any more.
//   In:  r3 which of the lists {how many, +4 up to 256 questions, 32 bytes each {(byte) it waits, (byte) there is an answer, .., +4
//        the answer, +8 when it was asked for, .., +16 the chip's question}, .., +8196 how many each object has, .., +8708 whose}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82183068, visibility_questions_update, {
    constexpr uint32_t kLists = 0x8288E370, kPicture = 0x8273A188;
    const uint32_t list = kLists + ctx.r3.u32 * 9220, picture = Load32(kPicture);
    uint32_t result = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t answer = frame.Address(0);
    const auto OwnerAt = [&](int32_t i) { return list + uint32_t(i + 4354) * 2; };
    // The next one that belongs to somebody, or -1
    const auto Next = [&](int32_t i) {
        if (Load32(list) == 0)
            return -1;
        while (true)
        {
            if (i == 255)
                return -1;
            if (Short(OwnerAt(++i)) != -1)
                return i;
        }
    };
    for (int32_t i = Next(-1); i != -1; i = Next(i))
    {
        const uint32_t question = list + 4 + uint32_t(i) * 32;
        // It still waits: ask the chip for the answer
        if (Load8(question) != 0)
        {
            const uint32_t state = result = Call(ctx, base, sub_82183230, Load32(question + 16), answer, 16u, 0u);
            if (state == 0)
            {
                Store8(question, 0);
                Store8(question + 1, 1);
                Store32(question + 4, Load32(answer));
            }
            else if (state == 1)
                Store8(question, 1);  // not yet
            else
            {
                // Something went wrong: a new one
                result = Call(ctx, base, sub_825A89F8, Load32(question + 16));
                Store32(question + 16, 0);
                result = Call(ctx, base, sub_825A92F0, Load32(kDevice), 9u, 6u);
                Store32(question + 16, result);
            }
        }
        // For more than three pictures nobody wanted to know: free it
        if (int32_t(picture - Load32(question + 8)) > 3)
        {
            const uint32_t countAt = list + uint32_t(Short(OwnerAt(i)) + 4098) * 2;
            Store16(countAt, Load16(countAt) - 1);
            Store16(OwnerAt(i), 0xFFFF);
            Store32(list, Load32(list) - 1);
        }
    }
    return result;
})

// One step of an effect: lets its parts go on, and ends it when all have ended.
//   In:  r3 the effect; f1 how much time has gone by
//   Out: r3 (bool) it was ended because its tag says so and nothing else keeps it
// (name unconfirmed)
H3_REPLACE_INT(82238D10, effect_step, {
    const uint32_t handle = ctx.r3.u32, effect = TlsElement(ctx, kEffects, handle, 156), bitsAt = effect + 4;
    const double time = ctx.f1.f64;
    const uint32_t result = effect == 0 ? 1 : 0;
    ppc::FlushModeOff flushModeOff(ctx);
    if ((Load32(bitsAt) >> 5 & 1) != 0)
    {
        // It only waits for its end
        const double left = Real(effect + 128);
        if (left > Real(kZero))
            StoreFloat(effect + 128, Single(left - time));
        else
            Call(ctx, base, sub_822349B8, handle, 0u);
        return result;
    }
    // It stands still
    if ((Load32(bitsAt) >> 1 & 1) != 0)
        return result;
    // The called functions put these registers on the stack, and one of them later stores what it finds there. So the values
    // must be the original's, or the game's memory would differ
    const KeptRegister keepHandle(ctx.r26, handle), keepFinished(ctx.r27, 1u), keepEffect(ctx.r28, effect);
    const KeptRegister keepParts(ctx.r29, kParts), keepTls(ctx.r30, Load32(ctx.r13.u32)), keepPart(ctx.r31, Load32(effect + 72));
    // All parts go on. Is one of them not finished yet?
    bool finished = true;
    for (uint32_t part = Load32(effect + 72); part != kNone; part = Load32(TlsElement(ctx, kParts, part, 20) + 8))
    {
        ctx.r31.u64 = part;
        ctx.f1.f64 = time;
        if (!True(Call(ctx, base, sub_82238B20, handle, part)))
            finished = false;
        ctx.r27.u64 = finished ? 1 : 0;
    }
    ctx.r31.u64 = kNone;
    if (finished)
    {
        // Does it begin again? Only if the tag says so, and if somebody (bit 1) or a wish (bit 512) keeps it
        const uint32_t tag = TagData(Load32(effect + 8)), bits = Load32(bitsAt);
        if ((Load32(tag) >> 1 & 1) == 0 || ((bits & 1) == 0 && (bits >> 9 & 1) == 0))
        {
            Call(ctx, base, sub_820F8140, handle, 1u);
            return 1;
        }
        Call(ctx, base, sub_82238A60, handle);
    }
    Store32(bitsAt, Load32(bitsAt) & ~512u);
    if ((Load32(bitsAt) >> 6 & 1) != 0)
        Call(ctx, base, sub_820F8140, handle, 1u);
    return result;
})
