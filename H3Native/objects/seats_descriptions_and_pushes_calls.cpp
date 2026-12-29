// Seats and riding, bodies that get stuck in each other, how objects are described before they are made, things that come loose from an
// object, and pushes from explosions.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <cstdint>

namespace actions = h3::native::actions;

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209F748, object_get_node_counts);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F43C8, object_cause_damage);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F5770, game_globals_get_damage_scale);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210DF38, object_group_index_get);
H3_GAME_FUNCTION(8219D2E8, angles_to_forward_and_up);
H3_GAME_FUNCTION(8219E328, quaternion_from_angles);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821C2E10, game_rules_are_symmetric);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821CE7E8, map_placement_settings_to_level_form);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821D20B8, map_variant_get_object);
H3_GAME_FUNCTION(821D2810, map_variant_scenario_to_placement);
H3_GAME_FUNCTION(8220A500, match_is_asymmetric);
H3_GAME_FUNCTION(8221A0C0, globals_get_grenade_type_from_equipment);
H3_GAME_FUNCTION(82233C90, vector_pair_set_with_axes);
H3_GAME_FUNCTION(82234020, effect_start_at_marker);
H3_GAME_FUNCTION(82234198, effect_new_at_point);
H3_GAME_FUNCTION(82251958, group_drive_body);
H3_GAME_FUNCTION(82252220, object_bodies_store_motion);
H3_GAME_FUNCTION(822522F0, object_bodies_restore_motion);
H3_GAME_FUNCTION(8225A7D0, physics_wake_objects_in_box);
H3_GAME_FUNCTION(8225AC50, object_get_box);
H3_GAME_FUNCTION(82265CF8, vitality_traits_damage_factor);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82273400, map_replace_weapon);
H3_GAME_FUNCTION(82273510, map_replace_vehicle);
H3_GAME_FUNCTION(822757A8, player_note_lost_vehicle);
H3_GAME_FUNCTION(822A64C8, player_unlock_achievement);
H3_GAME_FUNCTION(82318D78, object_add_speed);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8232FBB8, object_find_havok_component_region);
H3_GAME_FUNCTION(823309E0, object_wake_neighbors);
H3_GAME_FUNCTION(82332408, emitter_mode_get);
H3_GAME_FUNCTION(823331B0, object_get_box_for_drawing);
H3_GAME_FUNCTION(82336398, object_destroy_or_kill);
H3_GAME_FUNCTION(823376A8, object_ask_children_to_break);
H3_GAME_FUNCTION(82339F48, object_get_acceleration_scale);
H3_GAME_FUNCTION(8233BC50, object_part_start_effects);
H3_GAME_FUNCTION(8233BFA8, vehicle_find_passengers);
H3_GAME_FUNCTION(8233C980, object_get_connected_regions);
H3_GAME_FUNCTION(8233CCD8, object_get_main_region);
H3_GAME_FUNCTION(8233D6B8, object_clamp_push_direction);
H3_GAME_FUNCTION(8233D9D8, object_push);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82340B20, object_throw);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(8235DD08, object_add_velocity);
H3_GAME_FUNCTION(82367120, object_is_vehicle_with_ai_type);
H3_GAME_FUNCTION(825002B8, ai_place_from_object);
H3_GAME_FUNCTION(8258DEF0, memory_move);  // memmove
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8260A380, havok_memory_free);
PPC_EXTERN_FUNC(sub_826259B0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kIsCampaign = 1, kIsMultiplayer = 2;  // the kind of game, at +16 of the game's state
    constexpr uint32_t kFirstPartner = 2432;  // slot; for each group of colliding objects, one more object
    constexpr uint32_t kIsUnit = 4099;                       // the types biped, vehicle and one more, one bit each
    constexpr uint32_t kHasBody = 7391;                      // the types of objects that lie in the level as things of their own
    constexpr uint32_t kMatrixBytes = 52, kSeatBytes = 228, kRequestBytes = 52;

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    void Clear(uint32_t at, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(at + i, 0);
    }
    uint32_t PhysicsBody(uint32_t handle) { return Element(Load32(kPhysicsBodies), handle, 144); }
    // The description of a seat of a unit: the tag's list at +676
    uint32_t Seat(const PPCContext& ctx, uint32_t unit, uint32_t which)
    {
        return Load32(TagData(Load32(Data(ctx, unit))) + 676) + which * kSeatBytes;
    }
    // Is the bit for this type of object among these?
    bool IsOneOf(int32_t type, uint32_t types) { return (ShiftBit(uint32_t(type)) & types) != 0; }

    // Things in a game against others can be left out of some modes: a set of bits has one for each. The bits don't have the same order as
    // the modes. Is the thing there in this mode?
    bool IsInMode(uint32_t bits, uint32_t mode)
    {
        constexpr uint32_t kAll = 0x3FF;
        constexpr uint32_t kBitOf[] = {0, 1, 2, 3, kNone, 7, 4, 5, 6, 8};  // for the modes 1 to 10; mode 5 has none
        if ((bits & kAll) == 0 || mode - 1 > 9 || kBitOf[mode - 1] == kNone)
            return true;
        return Bit(bits, kBitOf[mode - 1]);
    }
}

// Does what happens to a unit in a seat, or to one that was just in one: when it sits in a new seat, the motions that don't fit there end.
// When it doesn't sit any more, it is told to leave.
//   In:  r3 the unit
// (name unconfirmed)
H3_REPLACE_INT(8232D770, unit_check_seat_change, {
    constexpr uint32_t kLeaves = 17, kSits = 20;  // kinds of game and of motions
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t request = frame.Address(0);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, unit), parent = Load32(data + 16);
    const auto Does = [&](uint32_t what) { return True(Call(ctx, base, unit_does_action, unit, what)); };

    // It sits somewhere: is that another seat than the one that is noted (+800 whose, +796 which)?
    if (parent != kNone && Short(data + 582) != -1)
    {
        const uint32_t noted = Load32(data + 800);
        if (parent != noted || Short(data + 582) != Short(data + 796))
        {
            if (Does(actions::kVehicleBoard) && noted == kNone)
                if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kVehicleBoard); slot != 0)
                    Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
            // Not while it gets out of a seat
            if (!Does(actions::kVehicleExit) && !Does(actions::kVehicleExitImmediate) && !Does(actions::kVehicleEjection))
            {
                Call(ctx, base, unit_begin_plain_task, unit, kSits);
                Call(ctx, base, player_note_lost_vehicle, unit, Load32(data + 16));
            }
        }
    }

    // It sits nowhere, but a seat is noted
    if (Load32(data + 16) == kNone && Load32(data + 800) != kNone)
    {
        Clear(request, kRequestBytes);
        Store32(request, kLeaves);
        Store32(request + 4, Load32(data + 800));
        Store16(request + 8, Load16(data + 796));
        const bool stillDoes = Does(actions::kVehicleBoard);
        Store8(request + 11, 1);
        Store8(request + 10, stillDoes ? 1 : 0);
        Call(ctx, base, object_submit_action, unit, request);
    }
    return ctx.r3.u32;
})

// From where does the camera look at a unit, and what limits it there?
//   In:  r3 the unit; r4 where to put how it is turned and where it is (52 bytes); r5 where to put five numbers from the tag
//   Out: r3 = 1 if there is an answer
// (name unconfirmed)
H3_REPLACE_INT(8232DDA8, unit_get_camera_origin, {
    constexpr uint32_t kSeatNumbers = 40, kUnitNumbers = 352;  // where the five numbers are in the seat and in the tag
    const uint32_t matrix = ctx.r4.u32, numbers = ctx.r5.u32, data = Data(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 208);
    const uint32_t place = frame.Address(0), up = frame.Address(16), forward = frame.Address(32), marker = frame.Address(48);
    const uint32_t parent = Load32(data + 16);
    const int32_t seat = Short(data + 582);
    if (parent != kNone && seat != -1)
    {
        // It sits in a seat, which has a marker for this on the vehicle
        const uint32_t description = Seat(ctx, parent, uint32_t(seat));
        if (int16_t(Call(ctx, base, object_markers_get, parent, Load32(description + 8), marker, 1u, 0u)) == 0)
            return 0;
        Call(ctx, base, memory_copy, matrix, marker + 56, kMatrixBytes);
        Call(ctx, base, object_get_origin, Load32(data + 16), matrix + 40);
        Copy(numbers, description + kSeatNumbers, 20);
        return 1;
    }
    const uint32_t tag = TagData(Load32(data));
    if (parent == kNone)
    {
        // It is on its own
        Call(ctx, base, matrix4x3_from_forward_and_up, matrix, data + 96, data + 108);
        Copy(matrix + 40, data + 84, 12);
    }
    else
    {
        // It hangs on one of the other object's nodes: turned with that one
        const uint32_t parentData = Data(ctx, parent);
        const uint32_t node = parentData + uint32_t(Short(parentData + 316) + Byte(data + 20) * int32_t(kMatrixBytes));
        Call(ctx, base, matrix4x3_transform_vector, node, data + 96, forward);
        Call(ctx, base, matrix4x3_transform_vector, node, data + 108, up);
        Call(ctx, base, object_get_origin, parent, place);
        Call(ctx, base, matrix4x3_from_forward_and_up, matrix, forward, up);
        Copy(matrix + 40, place, 12);
    }
    Copy(numbers, tag + kUnitNumbers, 20);
    return 1;
})

// Lets a unit begin to climb into another seat of what it rides, if that seat can be reached this way.
//   In:  r3 the unit; r4 which seat; r7 1 if the seat must be a special one, 0 if it must not
// (name unconfirmed)
H3_REPLACE_INT(8232DFE0, unit_ask_to_change_seat, {
    constexpr uint32_t kCanBeReached = 15, kSpecialA = 25, kSpecialB = 29;  // bits of a seat
    constexpr uint32_t kChangesSeat = 18;                                   // the kind of motion
    const uint32_t unit = ctx.r3.u32, seat = ctx.r4.u32, wanted = ctx.r7.u32 & 0xFF;
    GuestFrame frame(ctx, base, 64);
    const uint32_t request = frame.Address(0);
    if (unit == kNone || seat == kNone)
        return ctx.r3.u32;
    const uint32_t bits = Load32(Seat(ctx, unit, seat));
    if (!Bit(bits, kCanBeReached))
        return ctx.r3.u32;
    const uint32_t isSpecial = Bit(bits, kSpecialA) || Bit(bits, kSpecialB) ? 1 : 0;
    if (isSpecial != wanted)
        return ctx.r3.u32;
    Clear(request, kRequestBytes);
    Store32(request, kChangesSeat);
    Call(ctx, base, object_submit_action, unit, request);
    return ctx.r3.u32;
})

// Looks whether an object, such as a dropped flag or bomb, lies so in another one that it should be fixed to it. That is so when all of its
// bodies touch only that other object, for five ticks one after the other. The object then hangs on the other one.
//   In:  r3 the object; r4 a function to call for it before that happens, or 0
// (name unconfirmed)
H3_REPLACE_INT(8232F590, object_stick_to_partner, {
    constexpr uint32_t kIsLoose = 7, kMaySticks = 3, kSticks = 16;  // bits at +172
    constexpr uint32_t kThings = 11, kHasMoved = 2048;             // a kind of body; what changed
    constexpr uint32_t kTicksInside = 176, kTicksThrough = 177;    // how long all bodies are inside, or reach through it
    constexpr uint32_t kEnough = 5;
    const uint32_t object = ctx.r3.u32, before = ctx.r4.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 224);
    const uint32_t mayTouch = frame.Address(0), inside = frame.Address(4), through = frame.Address(8), contacts = frame.Address(16);
    const uint32_t to = frame.Address(32), from = frame.Address(48);
    const int32_t group = int32_t(Call(ctx, base, object_group_index_get, object));
    bool isIn = false;
    const auto Partner = [&] { return Load32(TlsSlot(ctx, tls::kEarlyMovers) + (uint32_t(group) + kFirstPartner) * 4); };

    // Do the object's bodies all pass through things of the partner's kind?
    const auto CanStick = [&](uint32_t body) {
        const uint32_t filter = Load32(Load32(kHavokWorld) + 108);
        bool can = true;
        for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
        {
            const uint32_t shape = Load32(Load32(body + 32) + uint32_t(i) * 72 + 64);
            if (Load8(Call(ctx, base, sub_826259B0, mayTouch, filter, Load32(shape + 44), kThings)) != 0)
                can = false;
        }
        return can;
    };
    // How often does it touch the partner?
    const auto CountContacts = [&](uint32_t partner) {
        Store16(contacts + 8, 0);
        Store32(contacts + 4, object);
        Store8(contacts, 0);
        Store16(contacts + 10, 0xFFFF);
        Call(ctx, base, object_contact_iterator_next, contacts);
        uint32_t count = 0;
        while (True(Call(ctx, base, object_contact_iterator_is_valid, contacts)))
        {
            const uint32_t body = PhysicsBody(Load32(Data(ctx, Load32(contacts + 4)) + 160));
            const uint32_t list = Load32(Load32(body + 32) + uint32_t(Short(contacts + 8)) * 72);
            if (Load32(list + uint32_t(Short(contacts + 10)) * 68 + 20) == partner)
                ++count;
            Call(ctx, base, object_contact_iterator_next, contacts);
        }
        return count;
    };
    // One tick more, but not above the highest number
    const auto CountTick = [&](uint32_t at) {
        const uint32_t ticks = uint32_t(Load8(at)) + 1;
        Store8(at, ticks < kEnough ? ticks : kEnough);
    };

    const uint32_t bits = Load32(data + 172);
    if (Bit(bits, kIsLoose) && Bit(bits, kMaySticks) && Load32(data + 16) == kNone && Load32(data + 160) != kNone && group != -1 &&
        Partner() != kNone)
    {
        const uint32_t partner = Partner(), body = PhysicsBody(Load32(data + 160));
        if (CanStick(body))
        {
            if (CountContacts(partner) != 0)
            {
                // Look at each body's middle: how is it in the other object?
                int32_t allInside = 0, allThrough = 0;
                for (int32_t i = 0; i < int32_t(Load32(body + 36)); ++i)
                {
                    Call(ctx, base, body_get_center, body, uint32_t(i), contacts);
                    if (!True(Call(ctx, base, object_early_mover_transform_point, object, contacts, from, to, 1u, 0u)))
                        continue;
                    Call(ctx, base, group_drive_body, body, uint32_t(i), from, to, inside, through);
                    // Below zero: this one isn't, so begin to count again
                    if (const int32_t how = int32_t(Load32(inside)); how < 0)
                        Store8(data + kTicksInside, 0);
                    else if (how > 0)
                        ++allInside;
                    // (The original begins the first count again here too, not the second one)
                    if (const int32_t how = int32_t(Load32(through)); how < 0)
                        Store8(data + kTicksInside, 0);
                    else if (how > 0)
                        ++allThrough;
                    isIn = true;
                }
                if (isIn && allInside == int32_t(Load32(body + 36)))
                    CountTick(data + kTicksInside);
                if (isIn && allThrough == int32_t(Load32(body + 36)))
                    CountTick(data + kTicksThrough);
            }
            if (Load8(data + kTicksInside) == kEnough || Load8(data + kTicksThrough) == kEnough)
                if (const uint32_t other = Partner(); other != kNone
                    && True(Call(ctx, base, object_find_havok_component_region, other, through, inside)))
                {
                    // Long enough: hang it on the node of the other object where it is
                    if (before != 0)
                        CallIndirect(ctx, base, before, object);
                    Call(ctx, base, object_attach_to_bone, other, object, uint32_t(Short(through + 2)));
                    Store32(data + 172, Load32(data + 172) | kSticks);
                    Call(ctx, base, object_changed, object, kHasMoved);
                }
        }
    }
    if (!isIn)
    {
        Store8(data + kTicksInside, 0);
        Store8(data + kTicksThrough, 0);
    }
    return ctx.r3.u32;
})

// Where is the box around the second object of a group, inside of which things wake up?
//   In:  r3 which group; r4 where to put the answer: the box's size (six numbers), +24 how it is turned and where it is (52 bytes)
//   Out: r3 = 1 if its tag has such a box
// (name unconfirmed)
H3_REPLACE_INT(8232FA38, partner_get_box, {
    const uint32_t out = ctx.r4.u32, object = Load32(TlsSlot(ctx, tls::kEarlyMovers) + (ctx.r3.u32 + kFirstPartner) * 4);
    GuestFrame frame(ctx, base, 192);
    const uint32_t turn = frame.Address(0), own = frame.Address(16), world = frame.Address(80);
    const uint32_t tag = TagData(Load32(Data(ctx, object)));
    if (Load32(tag + 100) == 0)
        return 0;
    // {the name of a node, +4 the size, +28 how it is turned}
    const uint32_t model = TagData(Load32(tag + 64)), box = Load32(tag + 104);
    Call(ctx, base, object_get_world_matrix, object, world);
    // If the model has the node, the box moves with that, or else with the object
    for (int32_t i = 0; i < int32_t(Load32(model + 172)); ++i)
    {
        if (Load32(Load32(model + 176) + uint32_t(i) * 92) != Load32(box))
            continue;
        const uint32_t data = Data(ctx, object);
        const uint32_t node = data + uint32_t(Short(data + 316)) + uint32_t(int32_t(int16_t(i))) * kMatrixBytes;
        Call(ctx, base, memory_copy, world, node, kMatrixBytes);
        break;
    }
    // The box's own direction comes on top
    Call(ctx, base, quaternion_from_angles, turn, box + 28);
    Call(ctx, base, matrix3x3_from_quaternion, own + 4, turn);
    for (uint32_t i = 40; i < 52; i += 4)
        StoreFloat(own + i, Real(kZero));
    StoreFloat(own, Real(kOne));
    Call(ctx, base, matrix4x3_multiply, world, own, world);
    Copy(out, box + 4, 24);
    Call(ctx, base, memory_copy, out + 24, world, kMatrixBytes);
    return 1;
})

// Wakes the things that lie on or beside an object which goes away: at once, or later from a list.
//   In:  r3 the object; r4 1: put it on the list in any case
// (name unconfirmed)
H3_REPLACE_INT(823309E0, object_wake_neighbors, {
    constexpr uint32_t kEntryBytes = 40;        // slot: the list
    constexpr uint32_t kNoRoom = 0xFF;
    const uint32_t object = ctx.r3.u32, later = ctx.r4.u32, entry = ObjectEntry(ctx, object);
    GuestFrame frame(ctx, base, 80);
    // {.., +4 the time, +8 the box (24 bytes), +32 what kind of box, +36 the room}
    const uint32_t note = frame.Address(0), box = note + 8, room = note + 36;
    if (!IsOneOf(int32_t(Load8(entry + 3)), kHasBody) || Load32(Load32(entry + 12) + 16) != kNone)
        return ctx.r3.u32;
    Store32(note + 32, Call(ctx, base, object_get_box, object, box));
    Call(ctx, base, object_get_root_location, object, room);
    Store32(note + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    if (Load8(room) == kNoRoom)
        return ctx.r3.u32;
    if (!True(later) && Load32(kHavokWorld) != 0)
    {
        Call(ctx, base, physics_wake_objects_in_box, Load32(note + 32), box);
        return ctx.r3.u32;
    }
    const uint32_t added = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kActivationRegions));
    if (added == kNone)
        return ctx.r3.u32;
    const uint32_t to = TlsElement(ctx, tls::kActivationRegions, added, kEntryBytes);
    Store32(to + 32, Load32(note + 32));
    Copy(to + 8, box, 24);
    Store32(to + 4, Load32(note + 4));
    Store32(to + 36, Load32(room));
    return ctx.r3.u32;
})

// Fills in the description of an object that the map places somewhere: which tag, where, how it is turned, its colors, and what the rules
// of a game against others say about it.
//   In:  r3 the type of object; r4 which one of the map's list; r5 what the map says {which entry of the palette, +4 bits, +8 the place,
//        +20 how it is turned, +32 how large, .., +56 its id, .., +70 the object to hang it on, .., +84 more}; r6 the palette
//        {how many, +4 48 bytes each}; r7 1: some types get an extra bit; r8 a byte to pass on; r9 where to put the description
//   Out: r3 = 1 if it is filled in; 0 if there should be no such object
// (name unconfirmed)
H3_REPLACE_INT(82331088, object_placement_describe, {
    constexpr uint32_t kLeftOut = 6, kStays = 8;  // bits of the placement; the second is also a bit at +24
    constexpr uint32_t kHaveColors = 0x1447;      // the types with colors, one bit each
    constexpr uint32_t kSmallestWithColors = 108;
    constexpr uint32_t kToUnit = 0x82039294;                      // 1/255
    constexpr uint32_t kRules = 1184, kRulesOff = 1481, kRuleObjects = 1488, kRuleBytes = 84;  // in the game's state
    constexpr int32_t kNames = 2048;
    const uint32_t kind = ctx.r3.u32, which = ctx.r4.u32, placement = ctx.r5.u32, palette = ctx.r6.u32, mayStay = ctx.r7.u32;
    const uint32_t passedOn = ctx.r8.u32, description = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    // {1 or 2 for which games, +4 in which modes, ..}
    const uint32_t use = frame.Address(32), rule = frame.Address(96);
    const uint32_t game = TlsSlot(ctx, kGame), variant = game + 568, bits = Load32(placement + 4);
    const bool isMultiplayer = Load32(game + 16) == kIsMultiplayer;
    const uint32_t mode = isMultiplayer ? Load32(variant) : 0, type = Load32(kObjectTypes + kind * 4);

    uint32_t tag = kNone;
    if (const int32_t entry = Short(placement); entry >= 0 && entry < int32_t(Load32(palette)))
        if (const uint32_t choice = Load32(palette + 4) + uint32_t(entry) * 48; choice != 0)
            tag = Load32(choice + 12);
    bool isThere = tag != kNone && !Bit(bits, kLeftOut);
    Clear(use, 52);
    // Where the map says how the thing is used in games against others: only these types have that
    const uint32_t useOffset = kind == 1 || kind == 2 ? 116 : kind == 3 ? 88 : kind == 6 ? 128 : kind == 10 ? 124 : 0;
    const uint32_t useOfMap = isThere && isMultiplayer && useOffset != 0 ? placement + useOffset : 0;
    // Do the rules of the game say something about this object? Gives which rule, or -1
    const auto FindRule = [&](uint32_t state) {
        if (!True(Call(ctx, base, map_variant_is_valid, state + kRules)) || Load8(state + kRulesOff) != 0)
            return kNone;
        return Call(ctx, base, map_variant_scenario_to_placement, state + kRules, kind, which);
    };

    if (isThere && isMultiplayer)
    {
        if (useOfMap != 0)
            Call(ctx, base, memory_copy, use, useOfMap, 52u);
        // The rules can put another weapon or vehicle in its place
        if (kind == 1)
            tag = Call(ctx, base, map_replace_vehicle, tag);
        else if (kind == 2)
            tag = Call(ctx, base, map_replace_weapon, tag);
        if (useOfMap != 0)
        {
            if (True(Call(ctx, base, map_variant_is_valid, game + kRules)) && Load8(game + kRulesOff) == 0)
            {
                // What the rules say counts more than the map
                const uint32_t found = Call(ctx, base, map_variant_scenario_to_placement, game + kRules, kind, which);
                Call(ctx, base, map_placement_construct, rule);
                Call(ctx, base, map_variant_get_object, game + kRules, found, rule);
                if (Bit(Load16(rule), 1))
                    Call(ctx, base, map_placement_settings_to_level_form, rule + 60, use);
            }
            // Some things are only for games with or without teams
            const bool onlyA = Load32(game + 16) == kIsMultiplayer && True(Call(ctx, base, game_rules_are_symmetric, variant));
            const bool onlyB = True(Call(ctx, base, match_is_asymmetric));
            if (!True(Call(ctx, base, forge_is_running)) && Load32(use) != 0)
            {
                if (onlyA)
                    isThere = isThere && Load32(use) == 1;
                if (onlyB)
                    isThere = isThere && Load32(use) == 2;
            }
            if (isThere)
                isThere = IsInMode(Load16(use + 4), mode);
        }
        if (isThere && tag != kNone)
        {
            // The tag itself can say the same
            const uint32_t definition = TagData(tag);
            const bool hasUse = int32_t(Load32(definition + 236)) > 0;
            // Grenades and equipment of a kind that the rules have switched off
            if (Call(ctx, base, globals_get_grenade_type_from_equipment, tag) != kNone)
                isThere = Bit(Load32((Load32(game + 16) == kIsMultiplayer ? variant : 0) + 304), 0);
            if (hasUse)
                isThere = IsInMode(Load16(Load32(definition + 240)), mode) && isThere;
        }
    }
    if (!isThere || type == 0)
        return 0;

    uint32_t isDescribed = 0;
    if (tag != kNone)
    {
        // Which, where, how large and how it is turned
        Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
        Copy(description + 28, placement + 8, 12);
        const double scale = Real(placement + 32);
        StoreFloat(description + 88, scale > Real(kZero) ? scale : Real(kOne));
        Store8(description + 320, passedOn);
        Call(ctx, base, angles_to_forward_and_up, description + 40, description + 52, placement + 20);
        const uint32_t emitter = Call(ctx, base, emitter_mode_get, placement);
        isDescribed = 1;
        Store8(description + 20, emitter);
        if (IsOneOf(int32_t(kind), kHaveColors) && Load16(type + 14) >= kSmallestWithColors)
        {
            Store32(description + 12, Load32(placement + 84));
            Store32(description + 116, Load32(placement + 88));
            // Four colors: from one byte for each of red, green and blue to numbers from 0 to 1
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t color = Load32(placement + 92 + i * 4);
                for (uint32_t k = 0; k < 3; ++k)
                    StoreFloat(description + 120 + i * 12 + k * 4, Single(double(color >> (16 - k * 8) & 0xFF) * Real(kToUnit)));
            }
        }
    }
    Copy(description + 4, placement + 56, 8);
    const bool stays = (True(mayStay) && IsOneOf(Byte(placement + 62), kHasBody)) || Bit(Load32(placement + 4), kStays);
    Store32(description + 24, stays ? Load32(description + 24) | 8 : Load32(description + 24) & ~8u);
    Store32(description + 16, which);
    if (useOfMap != 0)
        Call(ctx, base, memory_copy, description + 336, use, 52u);

    // The object to hang it on {which, +4 on which part of it}: none until now
    const uint32_t hangsOn = description + 324;
    const auto HangOnNothing = [&] {
        Store32(hangsOn + 4, 0);
        Store32(hangsOn + 8, 0);
        Store32(hangsOn, kNone);
    };
    HangOnNothing();
    if (const int32_t name = Short(placement + 70); name >= 0 && name < kNames)
    {
        const uint32_t object = Load32(TlsSlot(ctx, tls::kNamedObjects) + uint32_t(name) * 4);
        if (object != kNone && Call(ctx, base, object_find_by_placement, placement + 56) != object)
        {
            Store32(hangsOn, object);
            Copy(hangsOn + 4, placement + 72, 8);
            // Then it is where that one is
            if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0)
            {
                Call(ctx, base, object_get_world_matrix, object, use);
                Copy(description + 28, use + 40, 12);
            }
        }
    }
    // An object that the rules have moved hangs on nothing
    if (const uint32_t state = TlsSlot(ctx, kGame); Load32(state + 16) == kIsMultiplayer)
        if (const uint32_t found = FindRule(state); found != kNone)
        {
            const uint32_t ruleBits = Load16(found > 639 ? 0 : state + kRuleObjects + found * kRuleBytes);
            if (Bit(ruleBits, 1) && !Bit(ruleBits, 8))
                HangOnNothing();
        }
    return isDescribed;
})

// Finds which rooms an object is in for the picture, and gives the renderer the list.
//   In:  r3 the object; r4 what to note with it (20 bytes)
// (name unconfirmed)
H3_REPLACE_INT(82332FB8, object_note_visible_rooms, {
    constexpr uint32_t kIsBusy = 548;                 // slot; a byte in the thread's memory
    constexpr uint32_t kIsReady = 0x321CD, kFirstObject = 2932;       // in what the slot points at
    constexpr uint32_t kNotOwn = 0x80000000, kRoom = 2048, kKind = 21;
    const uint32_t object = ctx.r3.u32, note = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16480);
    // {where the entries are, +4 how many, +8 how much room there is; the entries themselves}
    const uint32_t box = frame.Address(0), list = frame.Address(32), entries = frame.Address(44);
    const uint32_t visible = TlsSlot(ctx, tls::kObjectBroadphase);
    if (Load8(visible + kIsReady) == 0)
        return ctx.r3.u32;
    const uint32_t entry = visible + ((object & 0xFFFF) + kFirstObject) * 28;
    Store8(Load32(ctx.r13.u32) + kIsBusy, 1);
    const uint32_t size = Call(ctx, base, object_get_box_for_drawing, object, box);
    Store32(list, entries);
    Store32(list + 4, 0);
    Store32(list + 8, kNotOwn | kRoom);
    Store32(entry + 24, size);
    Copy(entry + 4, note, 20);
    CallMethod(ctx, base, visible, 8, entry, box, list);
    // The list grew into other memory: give that back
    if (const uint32_t room = Load32(list + 8); (room & kNotOwn) == 0)
    {
        const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
        Call(ctx, base, havok_memory_free, memory, Load32(list), room << 3, kKind);
    }
    Store8(Load32(ctx.r13.u32) + kIsBusy, 0);
    return ctx.r3.u32;
})

// Goes from one point toward another in steps that become larger, until it is inside of the level.
//   In:  r3 the first point; r4 the second; r5 where to put the point that was found; r6 where to put how far it is
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(82333B78, line_find_first_room, {
    constexpr uint32_t kFirstStep = 0x8203AA78, kLargestStep = 0x82022DBC, kTwo = 0x820242D8;  // 0.001, 0.1
    constexpr uint32_t kNoRoom = 0xFF;
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32, pointOut = ctx.r5.u32, distanceOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t room = frame.Address(0), point = frame.Address(8);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(point + i, Single(Real(to + i) - Real(from + i)));
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, point);
    const double length = ctx.f1.f64;
    const double direction[] = {Real(point), Real(point + 4), Real(point + 8)};
    // Both points are the same: there is no way to go
    if (!(length > Real(kZero)))
        return 0;
    double distance = Real(kZero), step = Real(kFirstStep);
    // Is there a room of the level at this distance? If not, go on, with steps twice as large each time up to the largest
    while (distance < length)
    {
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(point + i * 4, Single(direction[i] * distance + Real(from + i * 4)));
        Call(ctx, base, cluster_reference_from_point, room, point);
        if (Load8(room) != kNoRoom)
        {
            StoreFloat(distanceOut, distance);
            Copy(pointOut, point, 12);
            return 1;
        }
        distance = Single(step + distance);
        const double next = Single(step * Real(kTwo));
        step = next > Real(kLargestStep) ? Real(kLargestStep) : next;
    }
    return 0;
})

// Hangs something on an object: a light, a sound, an effect and so on.
//   In:  r3 the object; r4 what kind of thing; r5 its tag
// (name unconfirmed)
H3_REPLACE_INT(82335928, object_attachment_add, {
    const uint32_t object = ctx.r3.u32, tag = ctx.r5.u32, data = Data(ctx, object), firstAt = data + 232;
    const int32_t kind = int16_t(ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t matrix = frame.Address(0);
    // Nothing to hang on
    if (kind == -1 || tag == kNone)
        return ctx.r3.u32;
    // Take an entry for it: {.., +2 (2 bytes) its kind, +4 what was made, +8 the next one on the same object}
    const uint32_t added = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kWidgets));
    if (added == kNone)
        return ctx.r3.u32;
    const uint32_t entry = TlsElement(ctx, tls::kWidgets, added, 12);
    Store16(entry + 2, uint32_t(kind));
    const uint32_t make = Load32(kAttachmentKinds + uint32_t(kind) * 64 + 24);
    if (make == 0)
    {
        // Nothing to make: only the note counts. The new one comes first in the object's list
        Store32(entry + 8, Load32(firstAt));
        Store32(firstAt, added);
        Store32(entry + 4, kNone);
        return ctx.r3.u32;
    }
    // At the object's place, not turned: {how large, forward, left, up, where}
    StoreFloat(matrix, Real(kOne));
    for (uint32_t i = 0; i < 12; ++i)
        StoreFloat(matrix + 4 + i * 4, i == 0 || i == 4 || i == 8 ? Real(kOne) : Real(kZero));
    const uint32_t made = CallIndirect(ctx, base, make, tag, object, matrix);
    Store32(entry + 4, made);
    // It couldn't be made: give the entry back
    if (made == kNone)
    {
        Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kWidgets), added);
        return ctx.r3.u32;
    }
    // The new one comes first in the object's list
    Store32(entry + 8, Load32(firstAt));
    Store32(firstAt, added);
    return ctx.r3.u32;
})

// Takes something off an object that was hung on it.
//   In:  r3 the object; r4 the light, sound or effect; r5 1: end it, too
// (name unconfirmed)
H3_REPLACE_INT(82335A70, object_attachment_remove, {
    const uint32_t object = ctx.r3.u32, thing = ctx.r4.u32, mayEnd = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    if (thing == kNone)
        return ctx.r3.u32;
    // Each entry names the next one at +8: find the one with this thing, and what names it
    const auto Entry = [&](uint32_t handle) { return TlsElement(ctx, tls::kWidgets, handle, 12); };
    uint32_t linkAt = Data(ctx, object) + 232, found = Load32(linkAt);
    while (found != kNone && Load32(Entry(found) + 4) != thing)
    {
        linkAt = Entry(found) + 8;
        found = Load32(linkAt);
    }
    if (found == kNone)
        return ctx.r3.u32;
    const uint32_t entry = Entry(found);
    Store32(linkAt, Load32(entry + 8));
    Store32(entry + 8, kNone);
    // The original leaves the entry in the table when the thing goes on
    if (!True(mayEnd))
        return ctx.r3.u32;
    if (const uint32_t what = Load32(entry + 4); what != kNone)
        CallIndirect(ctx, base, Load32(kAttachmentKinds + uint32_t(Short(entry + 2)) * 64 + 28), what);
    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kWidgets), found);
    return ctx.r3.u32;
})

// Lets an object break or die: all parts that come off at the end do so, a creature falls, and what lay on it wakes up.
//   In:  r3 the object; r6 passed on; r7 1: without leaving anything
// (name unconfirmed)
H3_REPLACE_INT(82336950, object_break_completely, {
    constexpr uint32_t kDamagePlace = 0x82029720;                  // where on the object: nowhere special
    constexpr uint32_t kLeavesNothing = 1024, kBreaksAtEnd = 8, kPartBytes = 68;
    constexpr uint32_t kThrowA = 47, kThrowB = 46;                 // motions: throwing a grenade with either hand
    constexpr uint32_t kDropsAtEnd = 8, kWokeOthers = 9;           // bits in the tag and at +172
    const uint32_t object = ctx.r3.u32, where = ctx.r6.u32, leavesNothing = ctx.r7.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 160);
    const uint32_t place = frame.Address(0), how = frame.Address(16);
    const auto MakeHow = [&] {
        Clear(how, 60);
        Store32(how + 48, True(leavesNothing) ? kLeavesNothing : 0);
    };
    MakeHow();
    Call(ctx, base, object_destroy_or_kill, object, 0u, kDamagePlace, how, 1u, where);
    const uint32_t damage = Call(ctx, base, object_get_damage_info, object);
    MakeHow();
    if (damage != 0)
        for (int32_t i = 0; i < int32_t(Load32(damage + 196)); ++i)
            if ((Load32(Load32(damage + 200) + uint32_t(i) * kPartBytes + 4) & kBreaksAtEnd) != 0)
                Call(ctx, base, object_part_start_effects, damage, object, kDamagePlace, 0u, uint32_t(i), how);

    if (IsOneOf(Byte(data + 154), kIsUnit))
    {
        // A grenade that it was about to throw stays unthrown
        if (const uint32_t unit = Data(ctx, object); Byte(unit + 576) > 0)
        {
            Call(ctx, base, unit_begin_plain_task, object, kThrowA);
            Call(ctx, base, unit_begin_plain_task, object, kThrowB);
            Store8(unit + 576, 0);
        }
        if (Byte(data + 154) == 0)
        {
            // A biped can leave a thing behind, such as an effect with a sound
            const uint32_t tag = TagData(Load32(Data(ctx, object))), leaves = Load32(tag + 1144);
            if (leaves != kNone && Bit(Load32(tag + 784), kDropsAtEnd))
            {
                Call(ctx, base, object_get_origin, object, place);
                Call(ctx, base, ai_place_from_object, object, kNone, leaves, uint32_t(Load16(tag + 1148)), 1u, place);
            }
        }
    }
    Call(ctx, base, object_ask_children_to_break, object);
    if (Bit(Load32(data + 172), kWokeOthers))
        Call(ctx, base, object_wake_neighbors, object, 0u);
    Call(ctx, base, object_delete, object);
    return ctx.r3.u32;
})

// Can some damage do anything to an object?
//   In:  r3 the object; r4 the damage {its tag, .., +12 who did it, +16 of which team, .., +28 what can't be hurt by it}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82337C40, object_takes_damage, {
    constexpr uint32_t kIsGone = 0x10, kIsAsleep = 1, kOnlyWithPlayer = 2;  // bits of the object and of the tag
    constexpr uint32_t kNotOwner = 1, kNotFriends = 8, kNotPlayers = 0x8000;  // bits of the tag at +20
    constexpr int32_t kProjectile = 6;
    const uint32_t object = ctx.r3.u32, damage = ctx.r4.u32, tag = TagData(Load32(damage));
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    GuestFrame frame(ctx, base, 32);
    if (const uint32_t safe = Load32(damage + 28); safe != 0 && safe == Load32(data + 188))
        return 0;
    if ((Load8(entry + 2) & kIsGone) != 0 || (Load32(data + 4) & kIsAsleep) != 0)
        return 0;
    if ((Load32(tag + 12) & kOnlyWithPlayer) != 0)
    {
        // Only units that a player has
        const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, object, kIsUnit);
        return unit != 0 && Load32(unit + 380) != kNone ? 1 : 0;
    }
    const uint32_t bits = Load32(tag + 20);
    if ((bits & kNotOwner) != 0 && object == Load32(damage + 12))
        return 0;
    // A projectile that is stuck somewhere
    if (Load8(entry + 3) == kProjectile && (Load32(data + 352) & 4) != 0)
        return 0;
    if (!IsOneOf(Byte(data + 154), kIsUnit))
        return 1;
    if ((bits & kNotPlayers) != 0 && Load32(TlsSlot(ctx, kGame) + 16) == kIsCampaign && Load32(data + 380) != kNone)
        return 0;
    if ((bits & kNotFriends) != 0 && !True(Call(ctx, base, teams_are_enemies, Load32(data + 376), uint32_t(Byte(damage + 16)))))
        return 0;
    return 1;
})

// By how much must damage to an object be multiplied?
//   In:  r3 the object; r4 the damage {.., +4 bits, .., +64 two numbers of its kind}; r5 the part that was hit {.., +4 bits, .., +128 its
//        material}; r6 the object's state {.., +4 its shield or body, .., +28 how much it takes}
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(823394D0, object_get_damage_factor, {
    constexpr uint32_t kIgnoresRules = 0x100000, kHurtsHard = 0x20, kUsesOwnMaterial = 0x100;  // bits
    constexpr uint32_t kIsHard = 0x20, kIsProtected = 8;
    constexpr uint32_t kHighest = 0x820336F0;  // 1000: from there on, nothing hurts
    constexpr uint32_t kMaterialBytes = 368;
    const uint32_t damage = ctx.r4.u32, part = ctx.r5.u32, state = ctx.r6.u32, data = Data(ctx, ctx.r3.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    double takes = Real(state + 28), byRules = Real(kOne);
    const uint32_t bits = Load32(damage + 4), game = TlsSlot(ctx, kGame);
    int32_t material = Short(part + 128);

    if ((bits & kIgnoresRules) == 0 && Load32(game + 16) == kIsMultiplayer)
    {
        const int32_t type = Byte(data + 154);
        if (type == 0 && Load32(data + 380) != kNone)
        {
            // A player: the rules say how much one withstands
            if (const uint32_t player = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), Load32(data + 380)); player != 0)
            {
                Call(ctx, base, vitality_traits_damage_factor, player + 720);
                if (const double withstands = ctx.f1.f64; withstands > Real(kAlmostNothing))
                    byRules = withstands < Real(kHighest) ? Single(byRules / withstands) : Real(kZero);
            }
        }
        else if (type == 1 && Bit(Load32(game + 568 + 304), 1))
            takes = Real(kZero);  // vehicles can't be destroyed
    }
    if (Bit(Load32(data + 276), kIsProtected))
        takes = Real(kZero);
    const uint32_t shield = Load32(state + 4);
    if ((Load32(shield) & kIsHard) != 0 && (bits & kHurtsHard) == 0)
        takes = Real(kZero);

    // How this kind of damage works on this material
    if (material == -1 && shield != 0)
        material = Short(shield + 222);
    if ((Load32(part + 4) & kUsesOwnMaterial) == 0 && material >= 0)
        if (const uint32_t globals = Load32(kGameGlobalsTag); material < int32_t(Load32(globals + 380)))
            if (const uint32_t entry = Load32(globals + 384) + uint32_t(material) * kMaterialBytes; entry != 0)
            {
                Call(ctx, base, game_globals_get_damage_scale, Load32(damage + 64), Load32(damage + 68), Load32(entry + 12),
                    Load32(entry + 16));
                return float(byRules * Single(ctx.f1.f64 * takes));
            }
    return float(byRules * takes);
})

// Pushes an object because of damage, for example an explosion, if the push is strong enough to be seen.
//   In:  r3 the object; r4 the damage's tag; r5 the part of the object; r6 who did it; r8 the direction; r9 the place; r10 1 if it may
//        be pushed; f1 how strong the damage is; two bytes on the stack: 1 if it has already been pushed, and one to pass on
// (name unconfirmed)
H3_REPLACE_INT(82339FB0, object_push_by_damage, {
    constexpr uint32_t kWeakest = 0x8203AA78, kTwo = 0x820242D8;                         // 0.001
    constexpr uint32_t kWeakestForBiped = 0x8273D40C, kWeakestForOthers = 0x8273D314;    // numbers that can be changed
    constexpr uint32_t kStandsFirm = 18, kThrowsStrongly = 5, kPassedOn = 22;            // bits of the unit and of the tag
    constexpr uint32_t kFartherVehicles = 2;                                             // a bit at +344 of the game's state
    const uint32_t object = ctx.r3.u32, tag = TagData(ctx.r4.u32), part = ctx.r5.u32, who = ctx.r6.u32, direction = ctx.r8.u32;
    const uint32_t place = ctx.r9.u32, mayPush = ctx.r10.u32;
    const bool isPushed = Load8(ctx.r1.u32 + 87) != 0;
    const uint32_t passedOn = Load8(ctx.r1.u32 + 95);
    ppc::FlushModeOff flushModeOff(ctx);
    const double damage = ctx.f1.f64;
    GuestFrame frame(ctx, base, 144);
    const uint32_t push = frame.Address(16);
    const uint32_t data = Data(ctx, object);
    Call(ctx, base, object_get_acceleration_scale, object);
    const double scale = ctx.f1.f64;
    if (!(scale > Real(kWeakest)) || !True(mayPush))
        return ctx.r3.u32;
    double strength = Single(Real(tag + 64) * scale);
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    if (isPushed || !(strength > Real(kWeakest)))
        return ctx.r3.u32;

    // Who gets the blame for what the object hits now
    const int32_t type = Byte(data + 154);
    Call(ctx, base, object_set_vector_192, object, who, 0u);
    const bool isUnit = IsOneOf(type, kIsUnit);
    if (isUnit && Bit(Load32(data + 372), kStandsFirm))
        return ctx.r3.u32;
    const bool isStrong = damage > Real(kHalf) && Bit(Load32(tag + 20), kThrowsStrongly);
    const uint32_t more = Load32(tag + 20) >> kPassedOn & 1, game = TlsSlot(ctx, kGame);
    if (Load32(game + 16) == kIsCampaign && Bit(Load32(game + 344), kFartherVehicles))
    {
        // An option of the campaign: twice as strong, but not for a player and not for something that a player is in
        const bool hasPlayer =
            isUnit && (Load32(data + 380) != kNone || True(Call(ctx, base, vehicle_find_passengers, object, 1u, 1u, kNone, 0u, 0u)));
        if (!hasPlayer)
            strength = Single(strength * Real(kTwo));
    }
    StoreFloat(push, Single(x * strength));
    StoreFloat(push + 4, Single(y * strength));
    StoreFloat(push + 8, Single(z * strength));
    // Things that lie on their own only move when it is worth it
    if (IsOneOf(type, kHasBody) && !(strength > Real(type == 0 ? kWeakestForBiped : kWeakestForOthers)))
        return ctx.r3.u32;
    Call(ctx, base, object_push, object, passedOn, part, isStrong ? 1u : 0u, more, place, push);
    return ctx.r3.u32;
})

// Begins an effect for an object, on one of its markers.
//   In:  r3 the effect's tag; r4 the object; r5 what it passes on; r6 the marker's name, or 0; r7 1: with the speed of the object, 0: the
//        effect finds the marker itself; r8 1 if it may be left out
// (name unconfirmed)
H3_REPLACE_INT(8233A4E0, object_begin_effect, {
    constexpr uint32_t kRoot = names::kRoot;  // the name "root"
    constexpr uint32_t kByMarkers = 3;
    const uint32_t tag = ctx.r3.u32, object = ctx.r4.u32, color = ctx.r5.u32, withSpeed = ctx.r7.u32;
    const uint32_t mayFail = True(ctx.r8.u32) ? 1 : 0;
    uint32_t marker = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t speed = frame.Address(56), place = frame.Address(80), found = frame.Address(176);
    const auto SetStrength = [&] {
        ctx.f1.f64 = Real(kOne);
        ctx.f2.f64 = Real(kOne);
    };
    // The simple way: the effect looks for the marker itself
    if (!True(withSpeed))
    {
        SetStrength();
        Store32(frame.Address(28), 1);
        Store32(frame.Address(12), 0);
        Store32(frame.Address(4), 0);
        Store32(frame.Address(20), mayFail);
        Call(ctx, base, effect_start_at_marker, tag, color, 0u, object, kNone, marker);
        return ctx.r3.u32;
    }
    const uint32_t data = Data(ctx, object);
    // Where is the marker, and how fast is the object?
    if (marker == 0)
        marker = kRoot;
    Call(ctx, base, object_markers_get, object, marker, found, 1u, 0u);
    Call(ctx, base, object_get_velocities, object, speed, 0u);
    // {how it is turned, .., +56 where, +68 its direction, +80 the marker's name}
    Call(ctx, base, vector_pair_set_with_axes, found + 96, place);
    Store32(place + 80, marker);
    Copy(place + 56, found + 96, 12);
    Copy(place + 68, found + 60, 12);
    SetStrength();
    Store32(frame.Address(44), 1);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(36), mayFail);
    Call(ctx, base, effect_new_at_point, tag, color, marker, speed, kByMarkers, place, 0u, data + 28);
    return ctx.r3.u32;
})

// Breaks parts off an object: the bodies of these parts end, and what isn't held any more becomes an object of its own.
//   In:  r3 the object; r4 which parts are gone, one bit each; r5 which parts are damaged
// (name unconfirmed)
H3_REPLACE_INT(8233CE18, object_break_off_parts, {
    constexpr uint32_t kNoRoom = 0xFF;
    constexpr uint32_t kSecondsLeft = 10;  // so long the piece stays when there are too many
    const uint32_t object = ctx.r3.u32, gone = ctx.r4.u32 & 0xFFFF, damaged = ctx.r5.u32 & 0xFFFF;
    GuestFrame frame(ctx, base, 5408);
    const uint32_t partsAt = frame.Address(0), held = frame.Address(4), listAt = frame.Address(8), countAt = frame.Address(12);
    const uint32_t piece = frame.Address(16), bodies = frame.Address(416);
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data));
    const uint32_t damage = Call(ctx, base, object_get_damage_info, object);
    Call(ctx, base, object_set_fixed_in_physics, object, 0u);
    if (damage != 0)
    {
        // Note them
        const int32_t parts = int32_t(Load32(damage + 244));
        for (int32_t i = 0; i < parts; ++i)
        {
            const uint32_t bit = ShiftBit(uint32_t(i));
            if ((gone & bit) != 0)
                Store16(data + 236, Load16(data + 236) | bit);
            if ((damaged & bit) != 0)
                Store16(data + 238, Load16(data + 238) | bit);
        }
    }
    // Which parts are still connected with the main one?
    const uint32_t main = Call(ctx, base, object_get_main_region, object);
    const uint32_t connected = Call(ctx, base, object_get_connected_regions, object, main, held);
    if (Load32(tag + 64) == kNone || Load32(data + 160) == kNone)
        return ctx.r3.u32;
    const uint32_t body = PhysicsBody(Load32(data + 160));
    Call(ctx, base, object_bodies_store_motion, body, bodies);

    // The others come off: they belong to no part of this object any more
    uint32_t loose = 0;
    int32_t count = 0;
    if (gone != 0)
    {
        Call(ctx, base, object_get_node_counts, object, countAt, partsAt, 0u, listAt);
        count = int32_t(Load32(countAt));
        const uint32_t list = Load32(listAt), stillHeld = Load32(held), parts = Load32(partsAt);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t bit = ShiftBit(uint32_t(i)), entry = list + uint32_t(i) * 8;
            if (Load8(parts + uint32_t(i)) == kNoRoom || (bit & connected) != 0 || (bit & stillHeld) != 0)
                continue;
            Store8(parts + uint32_t(i), kNoRoom);
            loose |= bit;
            Store8(entry, kNoRoom);
            Store8(entry + 1, 0);
            Store8(entry + 2, 0);
            Store32(entry + 4, kNone);
        }
    }
    if (loose != 0 && Load32(tag + 80) != kNone)
        while (loose != 0)
        {
            // Take the first loose one with all that hang on it
            uint32_t first = kNone;
            for (int32_t i = 0; i < count && first == kNone; ++i)
                if ((ShiftBit(uint32_t(i)) & loose) != 0)
                    first = uint32_t(i);
            const uint32_t together = Call(ctx, base, object_get_connected_regions, object, first, partsAt);
            loose &= ~together;
            if (Load32(TlsSlot(ctx, kGame) + 16) == kIsMultiplayer)
                continue;  // not in games against others
            // A new object: the same place, direction, speed and look, but only these parts
            Call(ctx, base, object_description_begin, piece, Load32(tag + 80), object, 0u);
            Store8(piece + 314, 1);
            Store32(piece + 316, Load32(data + 28));
            Call(ctx, base, object_get_origin, object, piece + 28);
            Copy(piece + 52, data + 108, 12);
            Copy(piece + 40, data + 96, 12);
            Call(ctx, base, object_get_velocities, object, piece + 64, piece + 76);
            Store32(piece + 300, ~together);  // the parts that it lacks: all others
            Store16(piece + 304, Load16(data + 236));
            Store16(piece + 306, Load16(data + 238));
            const uint32_t made = Call(ctx, base, object_new, piece);
            if (made == kNone)
                continue;
            if (const uint32_t madeBody = Load32(Data(ctx, made) + 160); madeBody != kNone)
                Call(ctx, base, object_bodies_restore_motion, PhysicsBody(madeBody), bodies);
            const int32_t ticks = Short(TlsSlot(ctx, kGameTime) + 4) * int32_t(kSecondsLeft);
            Call(ctx, base, object_recycling_candidate_set, made, 1u, uint32_t(ticks));
        }
    Call(ctx, base, object_restart_body, object, 0u);
    Call(ctx, base, object_bodies_restore_motion, body, bodies);
    return ctx.r3.u32;
})

// Kills or destroys an object at once, with the kind of damage that the game's settings have for this.
//   In:  r3 the object; r4, r5 and r6 three things about the damage, 1 or 0; r7 where it comes from, or 0; r8 the team that did it
// (name unconfirmed)
H3_REPLACE_INT(8233D180, object_destroy_at_once, {
    constexpr uint32_t kCantBeHurt = 2;  // a bit at +276
    constexpr uint32_t kSure = 4, kFirst = 16, kSecond = 128, kThird = 2048;  // bits of the damage
    const uint32_t object = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32, place = ctx.r7.u32;
    const uint32_t team = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t damage = frame.Address(0);
    if (Bit(Load32(Data(ctx, object) + 276), kCantBeHurt))
        return ctx.r3.u32;
    const uint32_t kinds = Load32(Load32(kGameGlobalsTag) + 372), tag = Load32(kinds + 20);
    if (tag == kNone)
        return ctx.r3.u32;
    Store16(damage + 128, 0xFFFF);
    Call(ctx, base, object_placement_data_initialize, damage, tag);
    Store8(damage + 136, team);
    StoreFloat(damage + 84, Real(kOne));
    if (place != 0)
        Copy(damage + 8, place, 12);
    uint32_t bits = (Load32(damage + 4) | kSure) & ~(kFirst | kSecond | kThird);
    bits |= (True(first) ? kFirst : 0) | (True(second) ? kSecond : 0) | (True(third) ? kThird : 0);
    Store32(damage + 4, bits);
    Call(ctx, base, object_cause_damage, damage, object, kNone, kNone, kNone, 0u);
    return ctx.r3.u32;
})

// Pushes an object as it was noted earlier in the tick. Each type of object has its own way to be pushed.
//   In:  r3 the note {.., +12 the push, +24 the object, +28 which part, +30 bits}
// (name unconfirmed)
H3_REPLACE_INT(8233D7F8, object_push_now, {
    constexpr uint32_t kIsPushed = 3;                 // a request to a creature
    constexpr uint32_t kFliesAway = 0x4000;           // a bit of a creature at +1096
    const uint32_t note = ctx.r3.u32, object = Load32(note + 24), bits = Load16(note + 30);
    const uint32_t part = uint32_t(Short(note + 28));
    GuestFrame frame(ctx, base, 160);
    const uint32_t push = frame.Address(0), request = frame.Address(16);
    Copy(push, note + 12, 12);
    const uint32_t type = Load8(ObjectEntry(ctx, object) + 3);
    Call(ctx, base, object_clamp_push_direction, object, push);
    switch (type)
    {
    case 0:  // biped: it decides itself what to do
        Store8(request + 1, 0);
        Store32(request + 8, kNone);
        Store32(request + 4, kIsPushed);
        Copy(request + 12, push, 12);
        Store8(request, 1);
        Call(ctx, base, motor_submit_task, object, request);
        if (Bit(bits, 2))
        {
            const uint32_t data = Data(ctx, object);
            Store16(data + 1096, Load16(data + 1096) | kFliesAway);
        }
        break;
    case 1:  // vehicle
    case 7:  // scenery
    case 10:  // crate
        Call(ctx, base, object_add_speed, object, Bit(bits, 0) ? kNone : part, note, push, 0u);
        break;
    case 2:  // weapon
    case 3:  // equipment
        // Not while it is held
        if ((Load8(Data(ctx, object) + 352) & 4) == 0)
            Call(ctx, base, object_add_speed, object, kNone, 0u, push, 0u);
        break;
    case 5:  // projectile
        Call(ctx, base, object_throw, object, push, 0u);
        break;
    case 11:  // creature
        Call(ctx, base, object_add_velocity, object, push);
        break;
    default:
        break;
    }
    return ctx.r3.u32;
})

// Notes that a player hurt someone in a special way, and gives a medal or tells the others when that happened often enough.
//   In:  r3 who was hurt; r4 the player's handle; r5 the player's team; r6 how: the kind times 4, and two bits more; r7 1: hurting friends
//        doesn't matter
// (name unconfirmed)
H3_REPLACE_INT(8233DC00, player_note_special_hit, {
    constexpr uint32_t kHitsA = 792, kHitsB = 793, kLastKinds = 794;  // in the player: two counters, and the last five kinds
    constexpr uint32_t kForHitsA = 44, kForVehicle = 45, kForHitsB = 46;
    constexpr uint32_t kIsGunner = 11, kNoSeat = 0xFFFF;
    constexpr uint32_t kBanshee = names::kBanshee;                                // the name of the kind of vehicle
    const uint32_t hurt = ctx.r3.u32, player = ctx.r4.u32, team = ctx.r5.u32, how = ctx.r6.u32 & 0xFF, isAllowed = ctx.r7.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, hurt), game = TlsSlot(ctx, kGame);
    // The team of the one that was hurt: a player's own team in games against others
    uint32_t hurtTeam = kNone;
    if (hurt != kNone && Load32(game + 16) == kIsCampaign)
        hurtTeam = Load32(data + 376);
    else if (hurt != kNone && Load32(game + 16) == kIsMultiplayer && Load32(data + 380) != kNone)
        if (const uint32_t other = Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), Load32(data + 380)); other != 0)
            hurtTeam = Load32(other + 312);

    // Is the player still the same one?
    const uint32_t players = TlsSlot(ctx, kPlayers), index = player & 0xFFFF;
    if (int32_t(index) >= int32_t(Load32(players + 56)))
        return ctx.r3.u32;
    const uint32_t state = Load32(players + 68) + Load32(players + 36) * index;
    if (Load16(state) == 0 || Short(state) != int32_t(player) >> 16)
        return ctx.r3.u32;

    if (!True(Call(ctx, base, teams_are_enemies, hurtTeam, team)))
    {
        // Not an enemy. Hurting a friend ends the series
        if (!True(isAllowed) && True(Call(ctx, base, teams_are_friendly, hurtTeam, team)))
        {
            Store16(state + kLastKinds, 0);
            Store16(state + kLastKinds + 2, 0);
            Store8(state + kLastKinds + 4, 0);
        }
        return ctx.r3.u32;
    }
    Call(ctx, base, memory_move, state + kLastKinds + 1, state + kLastKinds, 4u);
    Store8(state + kLastKinds, how);
    // Counts up to 255, and gives how often it was
    const auto Count = [&](uint32_t at) {
        const uint32_t count = uint32_t(Load8(at)) + 1;
        Store8(at, count < 255 ? count : 255);
        return count < 255 ? count : 255;
    };
    switch (how >> 2)
    {
    case 7:
        if (Count(state + kHitsA) >= 5)
            Call(ctx, base, player_unlock_achievement, player, kForHitsA);
        break;
    case 14:
    case 15:
        if ((how & 3) == 1 && Count(state + kHitsB) >= 10)
            Call(ctx, base, player_unlock_achievement, player, kForHitsB);
        break;
    case 19:
    case 20:
    case 21:
    {
        // Was it the one who flies a banshee?
        if (data == 0 || Load16(data + 582) == kNoSeat || Load32(data + 16) == kNone)
            break;
        uint32_t vehicle = Load32(data + 16);
        if (True(Call(ctx, base, unit_seat_test_flag, vehicle, uint32_t(Load16(data + 582)), kIsGunner)))
            break;
        while (Load32(Data(ctx, vehicle) + 16) != kNone)
            vehicle = Load32(Data(ctx, vehicle) + 16);
        if (True(Call(ctx, base, object_is_vehicle_with_ai_type, vehicle, kBanshee)))
            Call(ctx, base, player_unlock_achievement, player, kForVehicle);
        break;
    }
    default:
        break;
    }
    return ctx.r3.u32;
})
