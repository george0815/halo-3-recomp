// Functions for units (their health, their animations, leaps and blows), for cloth such as flags, for big walking vehicles, for
// particles, and for the objects that are made or deleted when a new part of the level is loaded.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/simulation_kinds.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(820A7860, game_is_network_client);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820C9180, object_get_world_matrix);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D61B0, data_iterator_next_with_flags);
H3_GAME_FUNCTION(820DB5A8, matrix4x3_to_orientation);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E3EC8, object_set_active);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);
H3_GAME_FUNCTION(820EB010, physics_body_part_get_angular_velocity);
H3_GAME_FUNCTION(820EB078, body_part_push);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820EDF18, game_ceil);  // ceil
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(820F0E68, vehicle_steer_towards);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(820F5770, game_globals_get_damage_scale);
H3_GAME_FUNCTION(820F5A58, object_body_vitality_get);
H3_GAME_FUNCTION(820F5AF0, object_damage_aftermath);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8210DC58, reference_record_release_list);
H3_GAME_FUNCTION(8210DCC8, light_connect_to_map);
H3_GAME_FUNCTION(82112918, objects_collect_garbage_now);
H3_GAME_FUNCTION(821169F0, periodic_function_evaluate);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(82120E88, object_update_node_functions);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(82142B98, effect_parameters_set_real_source);
H3_GAME_FUNCTION(82142CD8, effect_parameters_refresh);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8219D0C8, placement_multiply);
H3_GAME_FUNCTION(821B6F48, ray_plane_intersection);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(821D0E00, map_variant_scenario_object_is_kept);
H3_GAME_FUNCTION(821D1A18, map_variant_remove_scenario_object);
H3_GAME_FUNCTION(821E0818, player_belongs_to_this_console);
H3_GAME_FUNCTION(821ECBA0, matrix3x3_orthonormalize);
H3_GAME_FUNCTION(82226588, sky_make_object);
H3_GAME_FUNCTION(822860B0, memory_pool_compact);
H3_GAME_FUNCTION(8228D490, level_find_floor_near);
H3_GAME_FUNCTION(8228EF18, animation_state_part_get);
H3_GAME_FUNCTION(822FBE70, animation_channel_get_length_seconds);
H3_GAME_FUNCTION(822FCBB8, animation_get_bone_matrix);
H3_GAME_FUNCTION(82307A60, node_mask_is_empty);
H3_GAME_FUNCTION(82307AE8, node_masks_and);
H3_GAME_FUNCTION(823180B8, object_is_in_rooms);
H3_GAME_FUNCTION(823185E8, structure_clusters_have_pvs_bound_object);
H3_GAME_FUNCTION(82318760, object_deactivate);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231FDA0, placed_object_make);
H3_GAME_FUNCTION(82320050, object_find_by_placement);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(82321420, shared_list_add_8);
H3_GAME_FUNCTION(823214A0, shared_list_copy_used);
H3_GAME_FUNCTION(823244B8, unit_may_use_seat_animations);
H3_GAME_FUNCTION(8232B890, player_set_least_wait);
H3_GAME_FUNCTION(8232B900, unit_melee);
H3_GAME_FUNCTION(8232FF10, fade_value_get);
H3_GAME_FUNCTION(82332388, placement_can_be_damaged);
H3_GAME_FUNCTION(823325B0, placements_apply_again);
H3_GAME_FUNCTION(82333CB0, light_new_for_structure_marker);
H3_GAME_FUNCTION(82334BE8, light_delete);
H3_GAME_FUNCTION(82335DC0, packed_normal_unpack_normalize);
H3_GAME_FUNCTION(823362D8, object_set_damage_reals);
H3_GAME_FUNCTION(823387D0, object_damage_sections_by_blast);
H3_GAME_FUNCTION(82339C80, object_describe_hit);
H3_GAME_FUNCTION(8233A1F0, damage_get_amount);
H3_GAME_FUNCTION(8233B630, object_damage_part);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82342640, projectile_set_spin);
H3_GAME_FUNCTION(82347D88, biped_get_melee_pill);
H3_GAME_FUNCTION(823523F8, unit_speech_can_start);
H3_GAME_FUNCTION(82352658, unit_play_described_animation);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82355E10, unit_request_animation);
H3_GAME_FUNCTION(82359FD8, device_start_position_animation);
H3_GAME_FUNCTION(8235AAE8, unit_set_current_vitality);
H3_GAME_FUNCTION(8235BBB0, custom_animation);
H3_GAME_FUNCTION(8235EC08, unit_find_floor);
H3_GAME_FUNCTION(82369468, cloth_follow_object);
H3_GAME_FUNCTION(82369938, wind_sample_for_cloth_and_leaves);
H3_GAME_FUNCTION(82369FC0, cloth_begin_shape);
H3_GAME_FUNCTION(823749F0, vehicle_turn_wish);
H3_GAME_FUNCTION(82374A88, walker_plan_step);
H3_GAME_FUNCTION(82374EB0, walker_find_move);
H3_GAME_FUNCTION(8237A1A0, unit_begin_melee);
H3_GAME_FUNCTION(823ABE70, object_tell_consoles_two_bytes);
H3_GAME_FUNCTION(82459F78, corners_draw_with_material);
H3_GAME_FUNCTION(8245A6E8, vector3d_pack);
H3_GAME_FUNCTION(82503060, actor_get_facing_for_moving);
H3_GAME_FUNCTION(8251A030, actor_set_vehicle_to_enter);
H3_GAME_FUNCTION(8251A178, actor_set_vehicle_seat);
H3_GAME_FUNCTION(82520748, speech_begun);
H3_GAME_FUNCTION(82577D68, unit_find_near_seats);
H3_GAME_FUNCTION(82577F38, value_step_toward_target);
H3_GAME_FUNCTION(82579AF8, walker_turn_legs);
H3_GAME_FUNCTION(8257A408, mantis_find_feet_on_ground);
H3_GAME_FUNCTION(8257A590, mantis_get_matrix_from_feet);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace motor_tasks = h3::native::motor_tasks;
    namespace actions = h3::native::actions;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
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
    constexpr uint32_t kSlot460 = 460;
    constexpr uint32_t kSlot620 = 620;

    // Places in the game's memory
    constexpr uint32_t kDegrees25 = 0x82000A44;  // 0.43633232: 25 degrees
    constexpr uint32_t kDegrees90 = 0x82000A90;  // 1.5707964: 90 degrees
    constexpr uint32_t kOne32nd = 0x82000AE8;  // 1/32
    constexpr uint32_t kRandomToPart = 0x82000B34;  // 1/65536: makes 0 to 1 out of a random number with 16 bits
    constexpr uint32_t kOne4096th = 0x8200215C;  // 1/4096
    constexpr uint32_t kSmallest = 0x82022024;  // -the largest number: -the largest number: -the largest number: the smallest number there is
    constexpr uint32_t kFourFifths = 0x82022510;  // 0.8
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kFifteen = 0x82022BBC;  // 15
    constexpr uint32_t kTenth = 0x82022DBC;  // 0.1
    constexpr uint32_t kFive = 0x82024264;  // 5
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    constexpr uint32_t kFullTurn = 0x820249C8;  // 6.2831855: 360 degrees
    constexpr uint32_t kHalfTurn = 0x82024F00;  // 3.1415927: 180 degrees
    constexpr uint32_t kMinusHalf = 0x820254E4;  // -0.5
    constexpr uint32_t kOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kTwoTicks = 0x82029200;  // 0.067, about two steps of the game in seconds
    constexpr uint32_t kOne30th = 0x8202AED4;  // 1/30
    constexpr uint32_t kTwenty = 0x82032900;  // 20
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kTurnDirections = 0x820361A8;  // directions around which something that is thrown away turns (three numbers each)
    constexpr uint32_t kOne255th = 0x82039294;  // 1/255
    constexpr uint32_t kThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kZeroVectorY = 0x8203AA94;  // 0, the second number of the vector 0 0 0
    constexpr uint32_t kZeroVectorZ = 0x8203AA98;  // 0, the third number of the vector 0 0 0
    constexpr uint32_t kForward = 0x8203AACC;  // the vector 1 0 0, straight ahead
    constexpr uint32_t kForwardY = 0x8203AAD0;  // its second number, 0
    constexpr uint32_t kForwardZ = 0x8203AAD4;  // its third number, 0
    constexpr uint32_t kUp = 0x8203AAE4;  // the vector 0 0 1, straight up
    constexpr uint32_t kUsualPlaceBackwards = 0x82058700;  // -0.625: the usual place when the picture moves the other way
    constexpr uint32_t kDegrees100 = 0x8205893C;  // 1.7453293: 100 degrees
    constexpr uint32_t kClothFalls = 0x82058A78;  // -3.20866: how fast a cloth falls
    constexpr uint32_t kObjectKinds = 0x8273E2DC;  // the kinds of objects: where the scenario keeps those of each kind
    constexpr uint32_t kThingKinds = 0x8273E318;  // the kinds of small things that the level's tag places: letters for each, and functions
    constexpr uint32_t kThingNew = 0x8273E330;  // the function that makes such a thing
    constexpr uint32_t kScenarioDatum = 0x8274B794;  // the handle of the scenario's tag
    constexpr uint32_t kUsualPlace = 0x827C6054;  // where a thing that floats over a screen is usually, 0.375 of the picture
    constexpr uint32_t kGameGlobalsTag = 0x827CF604;  // the tag with the settings that all levels share
    constexpr uint32_t kScenarioTag = 0x827CFF08;  // the scenario (the level) that is loaded
    constexpr uint32_t kFirstBits = 0x827FC320;  // for each kind of object: which bit stands for the first one of the scenario
    constexpr uint32_t kLoadedParts = 0x828A1ECC;  // the parts of the level that are loaded, one bit each
    constexpr uint32_t kPhysicsObjects = 0x828C425C;  // the list of the objects in physics
    constexpr uint32_t kEffectSources = 0x828C43AC;  // which facts an effect can ask for
    constexpr uint32_t kLungeTest = 0x82F03B94;  // what counts when a way is looked at for a leap with a blow

    // Goes through a list of objects that a script has made, and does something with each. "entryAt" is 4 bytes on the stack
    template <typename Action>
    void ForEachInList(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t entryAt, const Action& action)
    {
        constexpr uint32_t kLists = kSlot460, kEntries = kSlot620, kListSize = 12;
        if (list == kNone)
            return;
        // A list has the handle of its first entry at +8. An entry has the object at +4, and the handle of the next one at +8
        Store32(entryAt, Load32(TlsElement(ctx, kLists, list, kListSize) + 8));
        uint32_t object = Call(ctx, base, object_list_get_next, list, entryAt), entry = Load32(entryAt);
        while (object != kNone)
        {
            action(object);
            object = kNone;
            if (entry != kNone)
            {
                const uint32_t itsEntry = TlsElement(ctx, kEntries, entry, Load32(TlsSlot(ctx, kEntries) + 36));
                object = Load32(itsEntry + 4);
                entry = Load32(itsEntry + 8);
            }
        }
    }

    // The kinds of objects that are units: characters, vehicles and giants; one bit for each kind
    constexpr uint32_t kUnitKinds = 0x1003;

    // Gives the data of a unit, or 0 if the object has gone or is something else
    uint32_t UnitData(PPCContext& ctx, uint32_t unit)
    {
        const uint32_t table = TlsSlot(ctx, tls::kObjects), index = unit & 0xFFFF;
        if (unit == kNone || int32_t(index) >= int32_t(Load32(table + 56)))
            return 0;
        // The upper half of the handle must be the same as the mark of the place: another object may be there now
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index, mark = SignedShort(entry);
        if (mark == 0 || mark != uint32_t(int32_t(unit) >> 16) || (ShiftBit(uint32_t(Load8(entry + 3))) & kUnitKinds) == 0)
            return 0;
        return Load32(entry + 12);
    }
}

// For packed animations: the position of a part of the body between two pictures.
//   In:  r3 data: the packed animation
//        r4 node: which part of the body
//        r5 first: the picture before
//        r6 second: the picture behind
//        r9 result: gets it at +16
//        f1 part: how far between them, 0 to 1
H3_REPLACE_INT(82307CB0, animation_codec_frames_get_position_between, {
    const double part = ctx.f1.f64;
    const uint32_t data = ctx.r3.u32, node = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, result = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // +24 is how many bytes the pictures of one part need, +12 where the positions begin
    const uint32_t stride = Load32(data + 24);
    const uint32_t begin = Load32(data + 12);
    const uint32_t firstOffset = first * 12;
    const uint32_t nodeOffset = stride * node;
    const uint32_t offset = nodeOffset + begin;
    const uint32_t frames = offset + data;
    // 12 bytes for each picture: x, y and z
    const uint32_t from = firstOffset + frames;
    Store32(frame.Address(0), Load32(from));
    const double fromX = Real(frame.Address(0));
    Store32(frame.Address(4), Load32(from + 4));
    Store32(frame.Address(8), Load32(from + 8));
    const uint32_t secondOffset = second * 12;
    // The same place in the other picture
    const uint32_t to = secondOffset + frames;
    Store32(frame.Address(16), Load32(to));
    const double toX = Real(frame.Address(16));
    const uint32_t toZWord = Load32(to + 8);
    const double fromY = Real(frame.Address(4));
    Store32(frame.Address(20), Load32(to + 4));
    const double toY = Real(frame.Address(20));
    Store32(frame.Address(24), toZWord);
    const double fromZ = Real(frame.Address(8));
    const double toZ = Real(frame.Address(24));
    // Go from one to the other, as far as "part" says
    StoreFloat(result + 16, Single(Single(toX - fromX) * part + fromX));
    StoreFloat(result + 20, Single(Single(toY - fromY) * part + fromY));
    StoreFloat(result + 24, Single(Single(toZ - fromZ) * part + fromZ));
    return ctx.r3.u32;
})

// For packed animations: the size of a part of the body between two pictures.
//   In:  r3 data: the packed animation
//        r4 node: which part of the body
//        r5 first: the picture before
//        r6 second: the picture behind
//        r9 result: gets it at +28
//        f1 part: how far between them, 0 to 1
H3_REPLACE_INT(82307D58, animation_codec_frames_get_scale_between, {
    const double part = ctx.f1.f64;
    const uint32_t data = ctx.r3.u32, node = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, result = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    // +28 is how many bytes the pictures of one part need, +16 where the sizes begin
    const uint32_t stride = Load32(data + 28);
    const uint32_t begin = Load32(data + 16);
    const uint32_t nodeOffset = stride * node;
    const uint32_t offset = nodeOffset + begin;
    const uint32_t frames = offset + data;
    const uint32_t toWord = Load32((second << 2) + frames);
    Store32(frame.Address(0), Load32((first << 2) + frames));
    const double from = Real(frame.Address(0));
    Store32(frame.Address(4), toWord);
    // One number for each picture. Go from one to the other, as far as "part" says
    StoreFloat(result + 28, Single(Single(Real(frame.Address(4)) - from) * part + from));
    return ctx.r3.u32;
})

// Takes the turns, places and sizes of the parts of a body out of one picture of an animation that isn't packed.
//   In:  r3 data: the animation
//        r4 count: how many parts the body has
//        r5 picture: which picture
//        r9 onlyFirst: 1 if only the first part shall get a place and a size
//        r10 whole: which parts the animation moves: one bit for each part, 32 bytes for the turns, then for the places, then for the sizes
//        r1 + 84 wanted: which parts are wanted, one bit each
//        r1 + 92 taken: gets which parts are taken from here, like whole
//        r1 + 100 pose: gets the turns, places and sizes (32 bytes for each part)
// (name unconfirmed)
H3_REPLACE_INT(82309C68, animation_codec_uncompressed_get_pose, {
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack: the arguments that have no register
    const uint32_t wanted = Load32(home + 84);
    const uint32_t taken = Load32(home + 92);
    const uint32_t pose = Load32(home + 100);
    const uint32_t data = ctx.r3.u32, count = ctx.r4.u32, picture = ctx.r5.u32, onlyFirst = ctx.r9.u32, whole = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);

    // Is any part wanted at all?
    auto isEmpty = [&](uint32_t bits) {
        for (uint32_t i = 0; i < 32; i += 4)
            if (Load32(bits + i) != 0)
                return false;
        return true;
    };
    if (isEmpty(wanted))
        return data;

    // Three sets of bits, one after the other
    constexpr uint32_t kPlaces = 32, kSizes = 64, kAllBytes = 96;
    // What is taken: what the animation has, without what isn't wanted
    Call(ctx, base, memory_copy_fast, taken, whole, kAllBytes);
    Call(ctx, base, node_masks_and, taken, wanted);

    // How many words of 32 bits are needed for all parts; 8 at most
    const uint32_t neededWords = uint32_t(int32_t(count + 31) >> 5);
    const uint32_t words = neededWords <= 8 ? neededWords : 8;
    // The animation only has numbers for the parts that it moves, one after the other. Goes through these parts, and calls
    // copy(number in the animation, part of the pose) for those that are wanted
    auto forEachPart = [&](uint32_t which, auto copy) {
        uint32_t number = 0;
        for (uint32_t word = 0; int32_t(word) < int32_t(words); ++word)
        {
            const uint32_t moved = Load32(whole + which + word * 4);
            const uint32_t asked = Load32(wanted + word * 4);
            // None of these is wanted: only count them (for the sizes, the compiler has put the counting into this function)
            if (moved != 0 && (asked == 0 || count == 0))
            {
                number += which != kSizes ? Call(ctx, base, bit_count, moved) : uint32_t(std::popcount(moved));
                continue;
            }
            for (uint32_t bit = 0; bit < 32; ++bit)
            {
                if (((moved >> bit) & 1) == 0)
                    continue;
                if (((asked >> bit) & 1) != 0)
                    copy(number, pose + (word * 32 + bit) * 32);
                ++number;
            }
        }
    };
    auto copyWords = [](uint32_t to, uint32_t from, uint32_t bytes) {
        for (uint32_t i = 0; i < bytes; i += 4)
            Store32(to + i, Load32(from + i));
    };

    // First the turns (four numbers), which come right after the head of the animation. The head says how many bytes there are from one
    // part to the next, and where the places and the sizes begin
    const uint32_t turns = data + 32 + picture * 16;
    if (!True(Call(ctx, base, node_mask_is_empty, taken)))
        forEachPart(0, [&](uint32_t number, uint32_t part) { copyWords(part, turns + number * Load32(data + 20), 16); });

    const uint32_t places = data + Load32(data + 12) + picture * 12;
    const uint32_t sizes = data + Load32(data + 16) + picture * 4;
    // Only the first part gets a place and a size: the others keep theirs
    if (True(onlyFirst))
    {
        if ((Load32(wanted) & 1) != 0)
        {
            if ((Load32(taken + kPlaces) & 1) != 0)
                copyWords(pose + 16, places, 12);
            if ((Load32(taken + kSizes) & 1) != 0)
                StoreFloat(pose + 28, Real(sizes));
        }
        for (uint32_t which : { kPlaces, kSizes })
        {
            Call(ctx, base, large_memset, taken + which + 4, 0u, 28u);
            Store32(taken + which, Load32(taken + which) & 1);
        }
        return data;
    }

    // Then the places (three numbers), and the sizes (one)
    if (!True(Call(ctx, base, node_mask_is_empty, taken + kPlaces)))
        forEachPart(kPlaces, [&](uint32_t number, uint32_t part) { copyWords(part + 16, places + number * Load32(data + 24), 12); });
    if (!isEmpty(taken + kSizes))
        forEachPart(kSizes, [&](uint32_t number, uint32_t part) { StoreFloat(part + 28, Real(sizes + number * Load32(data + 28))); });
    return data;
})

// A particle of a swarm keeps its distance to another one: if it is nearer than that it is pushed away, else it is pulled to it.
//   In:  r3 the particle
//        r4 other: the other one
//        r7 speed: the speed of the particle, is changed
//        f1 range: the distance to keep
//        f2 strength: how strong
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82313D70, particle_keep_distance, {
    const double strength = ctx.f2.f64;
    const double range = ctx.f1.f64;
    const uint32_t particle = ctx.r3.u32, other = ctx.r4.u32, speed = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // No force
    if (std::fabs(strength) < Real(kTiny))
        return particle;
    const auto Away = [&](uint32_t axis) { return Single(Real(particle + 44 + axis) - Real(other + 44 + axis)); };
    const double x = Away(0), y = Away(4), z = Away(8);
    // The direction to the other one, with a length of 1
    const uint32_t way = frame.Address(0);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(way + axis, Single(Real(other + 44 + axis) - Real(particle + 44 + axis)));
    Call(ctx, base, vector3d_normalize, way);
    // How near is it? Too near: away from it, and the less the nearer they are. Too far away: towards it, always with the whole strength
    const double least = Real(kTenth), distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
    const double share = Single(distance / (range > least ? range : least));
    const double force = share < Real(kOne) ? -Single(share * strength) : strength;
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(speed + axis, Single(Real(speed + axis) + Single(force * Real(way + axis))));
    return way;
})

// A particle of a swarm that is about to fly into a wall is pushed away from it.
//   In:  r3 the particle
//        r5 speed: the speed of the particle, is changed
//        f1 range: how far it looks ahead
//   Out: r3 = a leftover
H3_REPLACE_INT(82313EC0, particle_avoid_walls, {
    const double range = ctx.f1.f64;
    const uint32_t particle = ctx.r3.u32, speed = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // What counts as a wall for the test
    Store32(frame.Address(0), 2048);
    Store32(frame.Address(4), 0);
    Store64(frame.Address(0), uint64_t(2048) << 32 | 0);
    // Look along the way on which it flies (+56), as far as the range goes
    Store32(frame.Address(8), Load32(particle + 56));
    Store32(frame.Address(0), 2057);
    const uint32_t directionZ = Load32(particle + 64);
    Store32(frame.Address(12), Load32(particle + 60));
    Store32(frame.Address(16), directionZ);
    Store16(frame.Address(64), kNone);
    // Give the direction a length of 1
    Call(ctx, base, vector3d_normalize, frame.Address(8));
    StoreFloat(frame.Address(8), Single(Real(frame.Address(8)) * range));
    StoreFloat(frame.Address(12), Single(Real(frame.Address(12)) * range));
    const uint64_t test = Load64(frame.Address(0));
    StoreFloat(frame.Address(16), Single(Real(frame.Address(16)) * range));
    const uint32_t wasHit = Call(ctx, base, collision_test_vector, h3::native::Whole{test}, 0u, particle + 44, frame.Address(8), kNone,
        kNone, kNone, frame.Address(32));
    if (!True(wasHit))
        return wasHit;
    const double speedY = Real(speed + 4);
    const double wallY = Real(frame.Address(72));
    const double speedZ = Real(speed + 8);
    const double wallZ = Real(frame.Address(76));
    // There is a wall: add the direction in which the wall looks
    StoreFloat(speed, Single(Real(speed) + Real(frame.Address(68))));
    StoreFloat(speed + 4, Single(wallY + speedY));
    StoreFloat(speed + 8, Single(wallZ + speedZ));
    return wasHit;
})

// Lets the wind blow the particles of a list: it swings them to and fro and turns them a little.
//   In:  r3 mover: the tag's part for this kind of movement: +8 its numbers (from +4 on three, 36 bytes each), +16 which of them are the
//             same for all particles, one bit each
//        r4 facts: what the numbers depend on
//        r6 first: the first particle, or kNone
//        f1 seconds: the time since the last step
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823145A8, particles_apply_wind, {
    constexpr uint32_t kNumbers = 3, kNumberSize = 36, kUsualInputs = 0x100000, kSmoothNoise = 10;  // a kind of curve
    constexpr uint32_t kStrength = 0, kOwnTime = 4, kTurning = 8;                                   // the three numbers
    constexpr uint32_t kLiesOrIsAttached = 0x48;                                                    // marks of a particle
    constexpr uint32_t kOfParticle = 0x1EE84F1;  // the inputs that are different for each particle
    const uint32_t mover = ctx.r3.u32, facts = ctx.r4.u32, first = ctx.r6.u32, settings = Load32(mover + 8) + 4;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t numbers = frame.Address(0), inputs = frame.Address(32);
    const uint32_t wanted = inputs + 108, known = inputs + 112;  // which inputs are needed, and which are there already

    // Where the numbers come from: first only from the effect
    StoreFloat(inputs + 80, Real(kZero));
    for (uint32_t i = 0; i < kNumbers; ++i)
        StoreFloat(numbers + i * 4, Real(kZero));
    for (uint32_t i = 116; i <= 128; i += 4)
        Store32(inputs + i, 0);
    Store32(wanted, Load32(kEffectSources));
    Store32(known, kUsualInputs);
    const uint32_t sameForAll = Load32(mover + 16);
    Call(ctx, base, effect_parameters_set_real_source, inputs, facts);
    const auto WorkOut = [&](uint32_t which) {
        Call(ctx, base, effect_property_get, settings + which * kNumberSize, inputs);
        StoreFloat(numbers + which * 4, ctx.f1.f64);
    };
    // Those that are the same for all particles are worked out only once
    for (uint32_t i = 0; i < kNumbers; ++i)
        if ((sameForAll >> i & 1) != 0)
            WorkOut(i);
    // (The game takes these three as the direction of the wind, too)
    const double windX = Real(numbers), windY = Real(numbers + 4), windZ = Real(numbers + 8);

    uint32_t next = kNone;
    for (uint32_t particle = first; particle != kNone; particle = next)
    {
        const uint32_t data = TlsElement(ctx, tls::kParticles, particle, 124);
        next = Load32(data + 4);
        // Not those that lie still or hang on something, and not those at the end of their life (+16 goes from 0 to 1)
        if ((Load16(data + 2) & kLiesOrIsAttached) != 0 || Real(data + 16) > Real(kOne))
            continue;
        // Forget the inputs that belong to the particle before, and get those that are needed
        Store32(inputs + 128, data);
        Store32(known, Load32(known) & ~kOfParticle);
        if (const uint32_t missing = Load32(wanted) & ~Load32(known) & kOfParticle; missing != 0)
        {
            Call(ctx, base, effect_parameters_refresh, inputs, missing);
            Store32(known, Load32(known) | missing);
        }
        for (uint32_t i = 0; i < kNumbers; ++i)
            if ((Load32(mover + 16) >> i & 1) == 0)
                WorkOut(i);

        // How the wind blows at this moment: from -1/2 to 1/2. Each particle may be ahead of the others by its own time
        const uint32_t time = TlsSlot(ctx, kGameTime), ticks = Load32(time + 12);
        Store64(frame.Address(16), uint64_t(int64_t(int32_t(ticks))));
        ctx.f1.f64 = Single(ToReal(ticks) * Real(time + 8) + Single(Real(numbers + kOwnTime) * seconds));
        Call(ctx, base, periodic_function_evaluate, kSmoothNoise);
        const double gust = Single(Single(ctx.f1.f64 - Real(kHalf)) * seconds);
        // It changes how fast the particle turns (+68) and flies (+56)
        StoreFloat(data + 68, Single(gust * Real(numbers + kTurning) + Real(data + 68)));
        const double push = Single(gust * Real(numbers + kStrength));
        StoreFloat(data + 56, Single(Real(data + 56) + Single(windX * push)));
        StoreFloat(data + 60, Single(Real(data + 60) + Single(windY * push)));
        StoreFloat(data + 64, Single(Real(data + 64) + Single(windZ * push)));
    }
    return ctx.r3.u32;
})

// Other rooms of the level are active now: makes those objects of the scenario that were waiting for one of them.
//   In:  r3 before: which rooms were active, one bit each
//        r4 now: which are active now
// (name unconfirmed)
H3_REPLACE_INT(82318270, objects_clusters_changed, {
    constexpr uint32_t kMultiplayer = 2, kPartSize = 108, kRoomSize = 220, kMostParts = 32, kDeleteWhenAway = 0x20000;
    // What is known about placed objects: for each kind which one is the first, and then the handle of each
    constexpr uint32_t kFirstOfKind = 588, kHandles = 644;
    const uint32_t before = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 192);
    // Each part of the level (structure) has up to 256 rooms, one bit each
    const auto IsActive = [](uint32_t rooms, uint32_t part, uint32_t room) {
        return (Load32(rooms + (part * 8 + (room >> 5)) * 4) & ShiftBit(room & 31)) != 0;
    };

    // A room gives a list of objects that wait for it. In a match all objects exist from the beginning
    if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer)
    {
        const uint32_t scenario = Load32(kScenarioTag);
        const auto Make = [&](uint32_t entry) {
            const uint32_t kind = SignedShort(entry), first = Load32(TlsSlot(ctx, tls::kObjectGlobals) + kFirstOfKind + kind * 4);
            // Is it there already, or was another room that it waits for active before?
            if (first != kNone && Load32(TlsSlot(ctx, tls::kObjectGlobals) + kHandles + (first + SignedShort(entry + 2)) * 4) != kNone)
                return;
            if (True(Call(ctx, base, structure_clusters_have_pvs_bound_object, before, now, entry)))
                return;
            // Where the level keeps the objects of this kind {.., +10 the list, +12 the list of the tags, +14 the size of an entry}
            const uint32_t about = Load32(kObjectKinds + kind * 4), size = SignedShort(about + 14);
            const uint32_t placement = Load32(scenario + SignedShort(about + 10) + 4) + SignedShort(entry + 2) * size;
            const uint32_t tags = scenario + SignedShort(about + 12);
            Call(ctx, base, placed_object_make, kind, uint32_t(Load16(entry + 2)), placement, tags, kNone, 1u, 1u, 0u);
        };
        for (uint32_t part = 0; part < kMostParts; ++part)
        {
            if ((Load32(kLoadedParts) & ShiftBit(part)) == 0)
                continue;
            const uint32_t structure = TagData(Load32(Load32(Load32(kScenarioTag) + 24) + part * kPartSize + 12));
            for (uint32_t room = 0; int32_t(room) < int32_t(Load32(structure + 180)); ++room)
            {
                const uint32_t about = Load32(structure + 184) + room * kRoomSize;
                if (!IsActive(now, part, room) || IsActive(before, part, room))
                    continue;
                for (uint32_t i = 0; int32_t(i) < int32_t(Load32(about + 196)); ++i)
                    Make(Load32(about + 200) + i * 4);
            }
        }
    }

    // Now the objects that exist {+2 bit 0: it is active}: some aren't in active rooms any more, and others are now
    const uint32_t search = frame.Address(28);
    Store32(search + 8, kNone);
    Store32(search + 4, kNone);
    Store32(search, TlsSlot(ctx, tls::kObjects));
    while (const uint32_t object = Call(ctx, base, data_iterator_next_with_flags, search, 2u, 64u, 64u))
    {
        const uint32_t handle = Load32(search + 4);
        const bool isInRooms = True(Call(ctx, base, object_is_in_rooms, handle, now));
        const bool isActive = (Load8(object + 2) & 1) != 0;
        if (!isActive && isInRooms)
            Call(ctx, base, object_set_active, handle);
        if (!isActive || isInRooms)
            continue;
        // It goes to sleep, or is deleted if it is of no use there. But what the host has made only the host deletes
        const uint32_t data = Data(ctx, handle);
        const bool isOfHost = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient && Load32(data + 208) != kNone;
        if (!isOfHost && (Load32(data + 4) & kDeleteWhenAway) != 0)
            Call(ctx, base, object_delete, handle);
        else
            Call(ctx, base, object_deactivate, handle, 0u);
    }
    return 0;
})

// Moves the entries of a list together that are still used, so that there is room for new ones. Another list is the place where they
// wait meanwhile.
//   In:  r3 the list
//   Out: r3 = how many didn't fit
H3_REPLACE_INT(823206F8, shared_list_tidy, {
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // Take the number of entries: at the end it is written back, but only if no other thread has changed it meanwhile
    const uint32_t lock = Load32(list);
    Barrier();
    Call(ctx, base, shared_list_copy_used, list, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    const uint32_t lost = Call(ctx, base, shared_list_copy_used, TlsSlot(ctx, tls::kObjectMessages), list);
    Barrier();
    Exchange(base, list, lock);
    return lost;
})

// Copies those entries (8 bytes each) of a list that are used to the end of another one, as far as there is room for 2,048.
//   In:  r3 to: the other list
//        r4 from: the list
//   Out: r3 = how many didn't fit
H3_REPLACE_INT(823214A0, shared_list_copy_used, {
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kMost = 2048, kEntryBytes = 8;
    const uint32_t count = Load32(from);
    Barrier();
    uint32_t lost = 0;
    // A list: {how many, +4 one bit for each entry that is used, +260 the entries}
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const uint32_t used = Load32(from + 4 + (i >> 5) * 4);
        Barrier();
        if ((ShiftBit(i & 31) & used) == 0)
            continue;
        // There must be room for one more; other threads may add something at the same time
        const uint32_t toCount = Load32(to);
        Barrier();
        if (int32_t(toCount + 1) < int32_t(kMost))
            Call(ctx, base, shared_list_add_8, to, from + 260 + i * kEntryBytes);
        else
            ++lost;
    }
    return lost;
})

// A character begins to run around in panic: chooses the direction by chance, near to where it was going.
//   In:  r3 the character
//   Out: r3 = a leftover
H3_REPLACE_INT(8232CB90, panic_choose_direction, {
    const uint32_t character = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kRunsAround = 1 << 20, kActor = 364, kDirection = 900;
    const uint32_t data = Data(ctx, character), angles = frame.Address(0);
    if ((Load32(data + 372) & kRunsAround) != 0)
        return character;
    Store32(data + 372, Load32(data + 372) | kRunsAround);
    // It walks somewhere: go on like that, at most 25 degrees to one side
    const uint32_t actor = Load32(data + kActor);
    double spread = Real(kDegrees25);
    uint32_t last = actor != kNone ? Call(ctx, base, actor_get_facing_for_moving, actor, angles) : 0;
    if (True(last))
        StoreFloat(data + kDirection, Real(kZero));
    else
    {
        // It stands, or nothing in it thinks: take the direction in which it looks (+96), at most 100 degrees to one side
        last = Call(ctx, base, vector3d_to_angles, angles, data + 96);
        const double angle = Real(angles);  // between -180 and 180 degrees
        StoreFloat(data + kDirection, angle > Real(kHalfTurn) ? Single(angle - Real(kFullTurn)) : angle);
        spread = Real(kDegrees100);
    }
    // The next random number of the game's own row, which is the same each time a film is played. Its upper half: a direction between the two sides
    const uint32_t seedAt = TlsSlot(ctx, tls::kRandomState), seed = Load32(seedAt) * 0x19660D + 0x3C6EF35F, high = seed >> 16;
    Store32(seedAt, seed);
    Store64(frame.Address(0), uint64_t(high));
    const double part = Single(Single(double(high)) * Real(kRandomToPart));
    // (one rounding for both steps, as the original does it)
    const double turned = Single(part * Single(spread + spread) - spread);
    StoreFloat(data + kDirection, Single(turned + Real(data + kDirection)));
    return last;
})

// While a unit opens (animation 96, "opening") or closes (97, "closing"), for example a bunker: how far it is open.
//   In:  r3 the unit, or kNone
//   Out: f1 = 0 closed to 1 open; 1 in all other states
// (name unconfirmed)
H3_REPLACE_DOUBLE(8232E1E0, unit_get_lean_part, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const double one = Real(kOne);
    if (unit == kNone)
        return one;
    const uint32_t data = Data(ctx, unit);
    const uint32_t offset = SignedShort(data + 336);
    const uint32_t animation = offset + data;
    const uint32_t state = Load32(animation + 144);
    // Opening: the part of the animation that is done
    if (state == 96)
    {
        Call(ctx, base, animation_state_part_get, animation);
        return ctx.f1.f64;
    }
    // Closing: the part that is left
    if (state == 97)
    {
        Call(ctx, base, animation_state_part_get, animation);
        const double part = ctx.f1.f64;
        return Single(one - part);
    }
    return one;
})

// Gives an object a number of its own under a name, which its pictures and lights can use. The change takes some time. For scripts.
//   In:  r3 the object, or kNone
//        r4 the name
//        f1 goal: the number
//        f2 ticks: how long the change takes, in thirtieths of a second
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82330028, object_set_function_variable, {
    const double ticks = ctx.f2.f64;
    const double goal = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kEntries = 32, kEntryBytes = 20, kHasNumbers = 1 << 11;
    if (object == kNone || name == 0 || name == kNone)
        return object;
    // Is there a number with this name already? Then it changes from the value that it has now. A new one has the wanted value at once
    const uint32_t entryAt = frame.Address(0), valueAt = frame.Address(8);
    Store32(entryAt, kNone);
    const double from = True(Call(ctx, base, fade_value_get, object, name, valueAt, entryAt)) ? Real(valueAt) : goal;
    // The table has 32 entries {the name, +4 from, +8 to, +12 when it began, +16 how many ticks it takes}, and behind them (+640) which
    // objects they belong to
    const uint32_t table = TlsSlot(ctx, tls::kObjectScripting);
    uint32_t which = Load32(entryAt);
    if (which == kNone)
    {
        // The first free entry. If all are used, the oldest one goes
        int32_t oldestTime = INT32_MAX;
        for (uint32_t i = 0; i < kEntries; ++i)
        {
            if (Load32(table + 640 + i * 4) == kNone)
            {
                which = i;
                break;
            }
            const int32_t time = int32_t(Load32(table + i * kEntryBytes + 12));
            if (time < oldestTime)
            {
                which = i;
                oldestTime = time;
            }
        }
    }
    const uint32_t data = Data(ctx, object), entry = table + which * kEntryBytes;
    Store32(table + 640 + which * 4, object);
    Store32(entry, name);
    StoreFloat(entry + 4, from);
    StoreFloat(entry + 8, goal);
    Store32(entry + 12, Load32(TlsSlot(ctx, kGameTime) + 12));
    // Seconds to ticks, rounded to the nearest whole number
    const double wanted = Single(ticks * Real(kOne30th)), seconds = wanted > 0.0 ? wanted : 0.0;
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    Store64(valueAt, uint64_t(int64_t(int32_t(ticksPerSecond))));
    Store32(entry + 16, ToWhole(Single(ToReal(ticksPerSecond) * seconds + 0.5)));
    Store32(data + 172, Load32(data + 172) | kHasNumbers);
    return TlsSlot(ctx, tls::kObjects);
})

// Lets the shield of an object shine as strongly as a script says. The change takes some time.
//   In:  r3 the object, or kNone
//        f1 goal: how strongly; 0 with 0 seconds switches it off
//        f2 seconds: how long the change takes
H3_REPLACE_INT(82330270, object_set_shield_effect, {
    const uint32_t object = ctx.r3.u32;
    const double goal = ctx.f1.f64, seconds = ctx.f2.f64;
    constexpr uint32_t kShines = 1 << 13;
    constexpr int32_t kMostTicks = 127;  // what fits into a byte
    ppc::FlushModeOff flushModeOff(ctx);
    if (object == kNone)
        return object;
    // {.., +256 how strongly, .., +264 the change in each tick, .., +276 bits, +280 (byte) how many ticks are left, ..}
    const uint32_t data = Data(ctx, object), strengthAt = data + 256, changeAt = data + 264, bitsAt = data + 276, ticksLeftAt = data + 280;
    const double zero = Real(kZero);
    if (goal == zero && seconds == zero)
    {
        // Switch it off
        Store32(bitsAt, Load32(bitsAt) & ~kShines);
        StoreFloat(strengthAt, zero);
        StoreFloat(changeAt, zero);
        Store8(ticksLeftAt, kNone);
        return object;
    }
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    const int32_t wanted = int32_t(ToWhole(Single(ticksPerSecond * seconds + Real(kHalf)))), ticks = int8_t(wanted > kMostTicks
        ? kMostTicks : wanted);
    Store8(ticksLeftAt, ticks);
    if (ticks == 0)
    {
        // At once
        StoreFloat(strengthAt, goal);
        StoreFloat(changeAt, zero);
    }
    else
        // Slowly: the same change in every tick
        StoreFloat(changeAt, Single(Single(goal - Real(strengthAt)) / Single(double(ticks))));
    Store32(bitsAt, Load32(bitsAt) | kShines);
    return object;
})

// When a level begins: makes all objects of the scenario that shall be there from the start.
//   In:  r4 onlyMissing: 1: not those that are there already
// (name unconfirmed)
H3_REPLACE_INT(82331A98, objects_place_automatic, {
    enum Kind : uint32_t { kVehicle = 1, kWeapon = 2, kEquipment = 3, kScenery = 6, kCrate = 10, kKinds = 14 };
    constexpr uint32_t kMultiplayer = 2;
    constexpr uint32_t kFirstOfKind = 0xD330;  // in a changed map: for each kind where its things begin (2 bytes)
    // How the makers of the level have marked an object: 0, 10: not at the beginning, 11: made by itself
    constexpr uint32_t kNotAutomatic = 1 << 0, kNotNow = 1 << 10, kAutomatic = 1 << 11;
    const uint32_t onlyMissing = ctx.r4.u32 & 0xFF;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 928);
    const uint32_t scenario = Load32(kScenarioTag);
    const uint32_t made = frame.Address(32);  // one bit for each object that was made
    Call(ctx, base, memory_fill, made, 0u, 736u);
    const auto IsMatch = [&] { return Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer; };
    const auto IsRunning = [&] { return True(Call(ctx, base, game_engine_is_running)); };

    // Does the changed map (Forge) still have it? If not, it is noted there
    const auto IsOnChangedMap = [&](uint32_t kind, uint32_t number) {
        // The usual settings of a thing {bits (2 bytes), 12, 9, four bytes, four numbers for its size}
        const uint32_t settings = frame.Address(0);
        Store16(settings, 0);
        Store8(settings + 2, 12);
        Store8(settings + 3, 9);
        for (uint32_t i = 4; i < 8; ++i)
            Store8(settings + i, 0);
        for (uint32_t i = 8; i < 24; i += 4)
            StoreFloat(settings + i, Real(kZero));
        if (!IsMatch() || True(Call(ctx, base, map_variant_scenario_object_is_kept, TlsSlot(ctx, kGame) + 1184, kind, number, settings)))
            return true;
        if (IsRunning())
            Call(ctx, base, map_variant_remove_scenario_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, kind, number, settings);
        return false;
    };
    // An object could not be made, such as a flag in a match without flags: note in the changed map that it is only missing
    const auto NoteMissing = [&](uint32_t kind, uint32_t number) {
        const bool isOnMap = kind == kVehicle || kind == kWeapon || kind == kEquipment || kind == kScenery || kind == kCrate;
        if (!isOnMap || Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
            return;
        const uint32_t map = TlsSlot(ctx, tls::kGameEngineGlobals) + 120;
        const uint32_t thing = map + 304 + (SignedShort(map + kFirstOfKind + kind * 2) + number) * 84;
        Store16(thing, Load16(thing) | 4 | 8);
    };

    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        // Where the level keeps the objects of this kind {.., +10 the list, +12 the list of the tags, +14 the size of an entry (2 bytes each)}
        const uint32_t about = Load32(kObjectKinds + kind * 4);
        if (Load16(about + 10) == 0xFFFF || Load16(about + 12) == 0xFFFF)
            continue;
        const uint32_t list = scenario + SignedShort(about + 10), tags = scenario + SignedShort(about + 12);
        const uint32_t size = SignedShort(about + 14), firstBit = Load32(kFirstBits + kind * 4);
        for (uint32_t number = 0; int32_t(number) < int32_t(Load32(list)); ++number)
        {
            const uint32_t entry = Load32(list + 4) + number * size, marks = Load32(entry + 4);
            bool isWanted = (marks & kAutomatic) != 0 && (marks & (kNotAutomatic | kNotNow)) == 0;
            // Is it there already?
            if (onlyMissing != 0 && Call(ctx, base, object_find_by_placement, entry + 56) != kNone)
                isWanted = false;
            if (!isWanted || !IsOnChangedMap(kind, number))
                continue;
            const uint32_t object = Call(ctx, base, placed_object_make, kind, Signed16(number), entry, tags, kNone, 1u, 1u, 0u);
            Call(ctx, base, objects_collect_garbage_now);  // if memory is short, throw something away
            if (object != kNone)
            {
                const uint32_t bit = firstBit + number, word = made + uint32_t(int32_t(bit) >> 5) * 4;
                Store32(word, Load32(word) | ShiftBit(bit & 31));
            }
            if (IsMatch() && IsRunning() && object == kNone)
                NoteMissing(kind, number);
        }
    }
    return Call(ctx, base, placements_apply_again, made, scenario);
})

// Another part of the level was loaded: makes the sky, and all objects of the scenario that belong to it and aren't there yet.
//   In:  r3 when: 2: only the sky
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82331DE0, objects_place_for_parts, {
    constexpr uint32_t kOnlyNew = 1, kOnlySky = 2, kMultiplayer = 2, kKinds = 14, kSkySize = 20, kPlacesBytes = 736;
    // How the makers of the level have marked an object: 0, 10: not at the beginning, 11: made by itself (see objects_place_automatic)
    constexpr uint32_t kNotAutomatic = 1 << 0, kNotNow = 1 << 10, kAutomatic = 1 << 11;
    const uint32_t when = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1680);
    const uint32_t scenario = Load32(kScenarioTag), definition = TagData(Load32(kScenarioDatum)), parts = Load32(kLoadedParts);
    // The skies {.., +18 for which parts of the level, one bit each}
    for (uint32_t sky = 0; int32_t(sky) < int32_t(Load32(definition + 48)); ++sky)
        if ((Load16(Load32(definition + 52) + sky * kSkySize + 18) & parts) != 0)
            Call(ctx, base, sky_make_object, sky);
    if (when == kOnlySky)
        return ctx.r3.u32;

    // One bit for each place of the level: which objects exist already, and which ones are made now
    const uint32_t newParts = parts & ~Load32(TlsSlot(ctx, tls::kObjectPlacement));
    const uint32_t search = frame.Address(0), there = frame.Address(48), made = frame.Address(784);
    const auto Word = [](uint32_t bits, uint32_t bit) { return bits + uint32_t(int32_t(bit) >> 5) * 4; };
    Call(ctx, base, memory_fill, there, 0u, kPlacesBytes);
    Call(ctx, base, memory_fill, made, 0u, kPlacesBytes);
    BeginObjectSearch(search, kNone);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        // The object {.., +22 which place, .., +154 its kind, +155 where it comes from: 0 and 1: from the level}
        const uint32_t object = Load32(search);
        if ((ShiftBit(Signed8(Load8(object + 155))) & 3) == 0)
            continue;
        const uint32_t place = SignedShort(object + 22), bit = Load32(kFirstBits + Signed8(Load8(object + 154)) * 4) + place;
        Store32(Word(there, bit), Load32(Word(there, bit)) | ShiftBit(bit & 31));
    }

    // Does the changed map (Forge) still have it? If not, it is noted there
    const auto IsOnChangedMap = [&](uint32_t kind, uint32_t number) {
        if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer || !True(Call(ctx, base, game_engine_is_running)))
            return true;
        // The usual settings of a thing {bits (2 bytes), 12, 9, four bytes, four numbers for its size}
        const uint32_t settings = frame.Address(0);
        Store16(settings, 0);
        Store8(settings + 2, 12);
        Store8(settings + 3, 9);
        for (uint32_t i = 4; i < 8; ++i)
            Store8(settings + i, 0);
        for (uint32_t i = 8; i < 24; i += 4)
            StoreFloat(settings + i, Real(kZero));
        // First the map as it was chosen, then as it is now
        if (True(Call(ctx, base, map_variant_scenario_object_is_kept, TlsSlot(ctx, kGame) + 1184, kind, number, settings)))
            return True(Call(ctx, base, map_variant_scenario_object_is_kept, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, kind, number, 0u));
        Call(ctx, base, map_variant_remove_scenario_object, TlsSlot(ctx, tls::kGameEngineGlobals) + 120, kind, number, settings);
        return false;
    };
    for (uint32_t kind = 0; kind < kKinds; ++kind)
    {
        // Where the level keeps the objects of this kind {.., +10 the list, +12 the list of the tags, +14 the size of an entry (2 bytes each)}
        const uint32_t about = Load32(kObjectKinds + kind * 4);
        if (Load16(about + 10) == 0xFFFF || Load16(about + 12) == 0xFFFF)
            continue;
        const uint32_t list = scenario + SignedShort(about + 10), tags = scenario + SignedShort(about + 12);
        const uint32_t size = SignedShort(about + 14), firstBit = Load32(kFirstBits + kind * 4);
        // Make room first
        Call(ctx, base, objects_collect_garbage_now);
        Call(ctx, base, memory_pool_compact, TlsSlot(ctx, tls::kObjectPool));
        for (uint32_t number = 0; int32_t(number) < int32_t(Load32(list)); ++number)
        {
            const uint32_t bit = firstBit + number;
            if ((Load32(Word(there, bit)) & ShiftBit(bit & 31)) != 0)
                continue;
            // The place {.., +4 marks, .., +80 (2 bytes) in which parts of the level it is, one bit each}
            const uint32_t place = Load32(list + 4) + number * size, marks = Load32(place + 4);
            if ((marks & kNotNow) != 0 || (marks & (kNotAutomatic | kAutomatic)) == kAutomatic)
                continue;
            // What can be damaged comes only with its part: it isn't made a second time when another part is loaded
            const bool isOnlyForNew = when == kOnlyNew && True(Call(ctx, base, placement_can_be_damaged, scenario, place));
            const uint32_t wantedParts = isOnlyForNew ? newParts : parts;
            if ((Load16(place + 80) & wantedParts) == 0 || (marks & kNotAutomatic) != 0 || !IsOnChangedMap(kind, number))
                continue;
            if (Call(ctx, base, placed_object_make, kind, Signed16(number), place, tags, kNone, 1u, 1u, 0u) != kNone)
                Store32(Word(made, bit), Load32(Word(made, bit)) | ShiftBit(bit & 31));
            Call(ctx, base, objects_collect_garbage_now);  // if memory is short, throw something away
        }
    }
    // Objects with a name get back what scripts may have changed
    const uint32_t last = Call(ctx, base, placements_apply_again, made, scenario);
    Store32(TlsSlot(ctx, tls::kObjectPlacement), Load32(TlsSlot(ctx, tls::kObjectPlacement)) | parts);
    return last;
})

// Another part of the level was loaded: gives the lights their place in it, and makes the lights that belong to the part.
//   In:  r3 parts: the new parts, one bit each
//   Out: r3 = a leftover
H3_REPLACE_INT(82333488, lights_connect_to_new_parts, {
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kParts = 16, kPartBytes = 108;
    // Go through all lights
    const uint32_t found = frame.Address(0), iterator = frame.Address(4);
    Store32(iterator + 8, kNone);
    Store32(iterator + 4, kNone);
    Store32(iterator, TlsSlot(ctx, tls::kLights));
    while (true)
    {
        Store32(found, Call(ctx, base, data_iterator_next, iterator));
        const uint32_t light = Load32(found);
        if (light == 0)
            break;
        // This one has no room yet
        if (Load32(light + 68) == kNone && Load32(light + 80) == kNone)
            Call(ctx, base, light_connect_to_map, Load32(iterator + 4));
    }
    // The lights that belong to places of the new parts. The scenario lists its parts {.., +12 the part's tag {.., +344 how many such places}}
    uint32_t last = 0;
    for (uint32_t part = 0; part < kParts; ++part)
    {
        if ((ShiftBit(part) & parts) == 0)
            continue;
        const uint32_t definition = TagData(Load32(Load32(Load32(kScenarioTag) + 24) + part * kPartBytes + 12));
        for (uint32_t marker = 0; int32_t(marker) < int32_t(Load32(definition + 344)); ++marker)
            last = Call(ctx, base, light_new_for_structure_marker, part, marker);
    }
    return last;
})

// Parts of the level are taken out of memory: takes the lights out of their rooms, and deletes those that belong to the parts.
//   In:  r3 parts: the old parts, one bit each
//   Out: r3 = a leftover
H3_REPLACE_INT(82333588, lights_release_old_parts, {
    constexpr uint32_t kPartCount = 16;
    // In a light: bits (2 bytes), the part of the level that it belongs to (1 byte), and two things that it hangs on
    constexpr uint32_t kBits = 2, kPart = 64, kObject = 68, kEffect = 80;
    constexpr uint32_t kIsInRooms = 1 << 3, kBelongsToPart = 1 << 6;
    const uint32_t parts = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Calls something for each light, with its address and its handle. {the light, the list, its handle, ..}
    const uint32_t cursor = frame.Address(0);
    const auto ForEachLight = [&](auto&& what) {
        Store32(cursor + 4, TlsSlot(ctx, tls::kLights));
        Store32(cursor + 8, kNone);
        Store32(cursor + 12, kNone);
        while (const uint32_t light = Call(ctx, base, data_iterator_next, cursor + 4))
        {
            Store32(cursor, light);
            what(light, Load32(cursor + 8));
        }
        Store32(cursor, 0);
    };
    // Lights that hang on nothing: they will look for their rooms again
    ForEachLight([&](uint32_t light, uint32_t handle) {
        if (Load32(light + kObject) == kNone && Load32(light + kEffect) == kNone && (Load16(light + kBits) & kIsInRooms) != 0)
            Call(ctx, base, reference_record_release_list, handle);
    });
    // Those that belong to the old parts
    for (uint32_t part = 0; part < kPartCount; ++part)
        if ((ShiftBit(part) & parts) != 0)
            ForEachLight([&](uint32_t light, uint32_t handle) {
                if (Signed8(Load8(light + kPart)) == part && (Load16(light + kBits) & kBelongsToPart) != 0)
                    Call(ctx, base, light_delete, handle, 1u);
            });
    return 0;
})

// Another part of the level was loaded: makes the small things that its tag places ("widgets" in the game): antennas, flags and other cloth ..
//   In:  r3 parts: the new parts, one bit each
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82335660, level_things_make, {
    constexpr uint32_t kPartCount = 16, kPartSize = 108;  // the parts of a level, in its tag from +24 on
    // In a part's tag: +868 how many things, +872 the things, 20 bytes each {(2 bytes) at which marker, +4 the kind as four letters, .., +16
    // the thing's tag}, and +324 the markers, 60 bytes each {a name, .., +32 how it is turned (a quaternion), +48 the place}
    constexpr uint32_t kPlacedSize = 20, kMarkerSize = 60;
    // Four kinds are known, 64 bytes each {the letters, .., +24 the function that makes one, ..}
    constexpr uint32_t kKindCount = 4, kKindSize = 64;
    const uint32_t parts = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t partsAt = ctx.r1.u32 + 20;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 224);
    Store32(partsAt, parts);

    // Makes one thing, and an entry for it in the table {.., +2 (2 bytes) the kind, +4 the thing itself, +8 kNone}
    const auto Make = [&](uint32_t placed, uint32_t kind, uint32_t marker) {
        const uint32_t matrix = frame.Address(0);  // {the size, +4 how it is turned, +40 the place}
        Call(ctx, base, matrix3x3_from_quaternion, matrix + 4, marker + 32);
        StoreFloat(matrix, Real(kOne));
        Copy(matrix + 40, marker + 48, 12);
        const uint32_t thing = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kWidgets));
        if (thing == kNone)
            return;
        const uint32_t entry = TlsElement(ctx, tls::kWidgets, thing, 12);
        Store16(entry + 2, kind);
        const uint32_t makeIt = Load32(kThingNew + kind * kKindSize);
        if (makeIt == 0)
            return;
        const uint32_t made = CallIndirect(ctx, base, makeIt, Load32(placed + 16), kNone, matrix);
        Store32(entry + 4, made);
        // It couldn't be made: give the entry back
        if (made != kNone)
            Store32(entry + 8, kNone);
        else
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kWidgets), thing);
    };

    // Go through the things of each new part, and look for the kind of each one
    for (uint32_t part = 0; part < kPartCount; ++part)
    {
        if ((ShiftBit(part) & Load32(partsAt)) == 0)
            continue;
        const uint32_t definition = TagData(Load32(Load32(Load32(kScenarioTag) + 24) + part * kPartSize + 12));
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 868)); ++i)
        {
            const uint32_t placed = Load32(definition + 872) + i * kPlacedSize;
            if (Load16(placed) == 0xFFFF)
                continue;
            for (uint32_t kind = 0; kind < kKindCount; ++kind)
                if (Load32(kThingKinds + kind * kKindSize) == Load32(placed + 4))
                    Make(placed, kind, Load32(definition + 324) + SignedShort(placed) * kMarkerSize);
        }
    }
    return ctx.r3.u32;
})

// An explosion near an object: finds out which of the places on it that can be hurt are reached, shares the damage among them, and does the
// same for everything that is attached to it.
//   In:  r3 the hit {+0 its tag, .., +36 place of the explosion, .., +92 how much, .., +128 the material, .., +136}; r5 the object;
//        r6 where to write what it did, 60 bytes; f1 how much
// (name unconfirmed)
H3_REPLACE_INT(823387D0, object_damage_sections_by_blast, {
    constexpr uint32_t kTargetSize = 32, kHealthSize = 68, kMaterialSize = 368;
    constexpr uint32_t kIsAttached = 1u << 26;  // bits of an object at +4
    constexpr uint32_t kCannotBeHurt = 1u << 8;  // at +276
    constexpr uint32_t kIsDestroyed = 4;  // what a hit did, at +48
    const uint32_t damage = ctx.r3.u32, object = ctx.r5.u32, result = ctx.r6.u32;
    double amount = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 528);
    const uint32_t sideCounted = frame.Address(0), way = frame.Address(8);
    const uint32_t reached = frame.Address(32);  // the numbers of the targets that the explosion reaches, one byte each ..
    const uint32_t shares = frame.Address(208);  // .. and how much of it each one gets
    const uint32_t marker = frame.Address(96);  // {.., +60 forward, .., +96 place}
    const uint32_t childResult = frame.Address(32), aftermath = frame.Address(96);  // later, in the same places
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    const uint32_t health = Call(ctx, base, object_get_damage_info, object);
    const uint32_t settings = TagData(Load32(damage));  // of the explosion {+0 full up to here, +4 nothing from here on, ..}

    // Some objects can't be hurt: then the hit counts nothing, for those that are attached to it too
    if ((Load32(data + 276) & kCannotBeHurt) != 0)
    {
        StoreFloat(damage + 92, zero);
        amount = zero;
    }

    // Does the target {+0 name of its marker, +4 radius, +8 angle, +12 its part, .., +20 not from farther away than this} still
    // have a part that isn't broken? A target without one can always be hit
    const auto IsWhole = [&](uint32_t target) {
        const int32_t part = Short(target + 12);
        if (part < 0 || part >= int32_t(Load32(health + 196)))
            return true;
        const uint32_t entry = Load32(health + 200) + uint32_t(part) * kHealthSize;
        return entry == 0 || Real(entry + 8) > zero;
    };
    // How much of the explosion a target gets, 0 to 1; or -1 if it isn't reached
    const auto GetShare = [&](uint32_t target) {
        constexpr double kNotReached = -1;
        if (int16_t(Call(ctx, base, object_markers_get, object, Load32(target), marker, 1u, 0u)) != 1)
            return kNotReached;
        // From the target to the explosion. The target is a ball, and the distance counts from its surface
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(damage + 36 + i) - Real(marker + 96 + i)));
        const double radius = Real(target + 4);
        Call(ctx, base, vector3d_normalize, way);
        double distance = Single(ctx.f1.f64 - radius);
        if (!(distance > zero))
            distance = zero;
        if (const double farthest = Real(target + 20); farthest != zero && farthest < Single(radius + distance))
            return kNotReached;
        if (distance > Real(settings + 4))
            return kNotReached;

        // It can only be hit from the side to which it looks
        const uint32_t forward = marker + 60;
        const double across = Single(Real(forward + 4) * Real(way + 4));
        const double acrossAndUp = Single(Real(forward + 8) * Real(way + 8) + across);
        ctx.f1.f64 = Single(Real(forward) * Real(way) + acrossAndUp);
        Call(ctx, base, arc_cosine_clamped);
        if (!(ctx.f1.f64 < Real(target + 8)))
            return kNotReached;

        // All of it near the explosion, then less and less
        const double full = Real(settings), range = Single(Real(settings + 4) - full);
        if (!(range > zero))
            return one;
        const double share = Single(one - Single(Single(distance - full) / range));
        return !(share > zero) ? zero : share < one ? share : one;
    };

    // First: which targets of the model does it reach?
    int32_t count = 0;
    const uint32_t modelTag = health != 0 ? Load32(definition + 64) : kNone;
    const uint32_t model = modelTag != kNone ? TagData(modelTag) : 0;
    if (modelTag != kNone)
    {
        for (int32_t i = 0; i < int32_t(Load32(model + 148)); ++i)
        {
            const uint32_t target = Load32(model + 152) + uint32_t(i) * kTargetSize;
            if (!IsWhole(target))
                continue;
            const double share = GetShare(target);
            if (share < 0)
                continue;
            StoreFloat(shares + uint32_t(count) * 4, share);
            Store8(reached + uint32_t(count), uint32_t(i));
            ++count;
        }
    }

    // Then: how strong is it? That depends on the material that was hit, too
    double strength = 0;
    if (count > 0)
    {
        Store8(sideCounted, 0);
        Call(ctx, base, damage_get_amount, damage, settings, settings + 16, object, sideCounted);
        strength = ctx.f1.f64;
        const uint32_t globals = Load32(kGameGlobalsTag);
        const int32_t number = Short(damage + 128);
        const bool isKnown = number >= 0 && number < int32_t(Load32(globals + 380));
        const uint32_t material = isKnown ? Load32(globals + 384) + uint32_t(number) * kMaterialSize : 0;
        if (material != 0)
        {
            Call(ctx, base, game_globals_get_damage_scale, Load32(settings + 80), Load32(settings + 84), Load32(material + 12),
                Load32(material + 16));
            strength = Single(ctx.f1.f64 * strength);
        }
    }
    // At last each target that was reached gets its part of that. The strength is a number of points; the parts want to know how
    // much of the health of the whole object it is
    if (count > 0 && strength > zero)
    {
        Call(ctx, base, object_body_vitality_get, object, uint32_t(Load8(sideCounted)));
        const double points = ctx.f1.f64;
        strength = Single((points > zero ? Single(one / points) : zero) * strength);
        double sum = zero;
        for (int32_t i = 0; i < count; ++i)
            sum = Single(Real(shares + uint32_t(i) * 4) + sum);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t target = Load32(model + 152) + Load8(reached + uint32_t(i)) * kTargetSize;
            const double share = sum > Real(kTiny) ? Single(Single(Real(shares + uint32_t(i) * 4) / sum) * strength) : zero;
            const int32_t part = Short(target + 12);
            if (part < 0 || part >= int32_t(Load32(health + 196)))
                continue;
            ctx.f1.f64 = Single(share / Real(Load32(health + 200) + uint32_t(part) * kHealthSize + 8));
            Call(ctx, base, object_damage_part, health, object, damage + 8, uint32_t(Load8(damage + 136)), uint32_t(part), 0u,
                Load32(settings + 88), result);
        }
    }

    // The same for everything that is attached to the object, such as the gun of a vehicle
    uint32_t nextChild = kNone;
    for (uint32_t child = Load32(data + 12); child != kNone; child = nextChild)
    {
        const uint32_t childData = Data(ctx, child);
        if ((Load32(childData + 4) & kIsAttached) != 0 && (Load32(childData + 276) & kCannotBeHurt) == 0)
        {
            for (uint32_t i = 0; i < 60; i += 4)
                Store32(childResult + i, 0);
            ctx.f1.f64 = amount;
            Call(ctx, base, object_damage_sections_by_blast, damage, 0u, child, childResult);
            Call(ctx, base, object_describe_hit, child, damage, childResult, aftermath);
            // On a console that only takes part in a network game the host decides what breaks
            if (True(Call(ctx, base, game_is_network_client)))
                Store32(aftermath + 4, Load32(aftermath + 4) & ~1u);
            Call(ctx, base, object_damage_aftermath, child, aftermath);
            if ((Load32(childResult + 48) & kIsDestroyed) != 0 && !True(Call(ctx, base, game_is_network_client)))
                Call(ctx, base, object_delete, child);
        }
        nextChild = Load32(childData + 8);
    }
    return 0;
})

// Gives an object that flies, such as a grenade, a push and lets it turn: around a direction by chance, or around a given axis.
//   In:  r3 the object
//        r4 push: what is added to its velocity
//        r5 axis: the direction around which it turns, or 0 for one by chance
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82340B20, object_throw, {
    constexpr uint32_t kDirections = 1026, kVelocity = 120, kTurning = 132, kPlace = 28;
    const uint32_t object = ctx.r3.u32, push = ctx.r4.u32, axis = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    // Only something that is free, not something that another object holds
    if (Load32(data + 16) != kNone)
        return object;
    const uint32_t velocity = data + kVelocity, turning = data + kTurning, seed = TlsSlot(ctx, kRandomSeed);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(Real(velocity + i) + Real(push + i)));

    // It turns around a direction by chance: up to a quarter turn per second for each unit per second of the push
    const uint32_t direction = kTurnDirections + Signed16(NextRandomBelow(seed, kDirections)) * 12;
    const double chance = NextRandomUnit(seed);
    const double x = Real(push), y = Real(push + 4), z = Real(push + 8);
    const double length = Single(std::sqrt(Single(x * x + Single(y * y + Single(z * z)))));
    const double strength = Single(Single(length * chance) * Real(kDegrees90));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(turning + i, Single(Real(turning + i) + Single(Real(direction + i) * strength)));

    // Or around the given axis, as fast as its definition says {the least, the most}
    if (axis != 0 && Load32(definition + 636) != 0)
    {
        const uint32_t speeds = Load32(definition + 640);
        // The object's place in the world {scale, +4 forward, +16 left, +28 up, +40 where}
        const uint32_t matrix = frame.Address(16), forward = matrix + 4, up = matrix + 28, where = matrix + 40;
        Call(ctx, base, object_get_world_matrix, object, matrix);
        // Turn it so that forward is square to the axis: take away the part of it that goes along the axis
        const double axisX = Real(axis), axisY = Real(axis + 4), axisZ = Real(axis + 8);
        const double oldX = Real(forward), oldY = Real(forward + 4), oldZ = Real(forward + 8);
        const double along = Single(axisX * oldX + Single(axisZ * oldZ + Single(axisY * oldY)));
        const double newX = Single(oldX - Single(axisX * along));
        const double newY = Single(oldY - Single(axisY * along));
        const double newZ = Single(oldZ - Single(axisZ * along));
        StoreFloat(forward, newX);
        StoreFloat(forward + 4, newY);
        StoreFloat(forward + 8, newZ);
        // And up is square to both
        StoreFloat(up, Single(axisZ * newY - Single(axisY * newZ)));
        StoreFloat(up + 4, Single(axisX * newZ - Single(axisZ * newX)));
        StoreFloat(up + 8, Single(axisY * newX - Single(axisX * newY)));
        if (True(Call(ctx, base, matrix3x3_orthonormalize, forward)))
        {
            Call(ctx, base, object_move_and_tell, object, where, forward, up, data + kPlace, 0u);
            const double least = Real(speeds), range = Single(Real(speeds + 4) - least);
            const double speed = Single(NextRandomUnit(seed) * range + least);
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(turning + i, Single(Real(axis + i) * speed));
        }
    }
    Call(ctx, base, projectile_set_spin, object);
    return Call(ctx, base, object_set_fixed_in_physics, object, 0u);
})

// A projectile that sticks (such as a plasma grenade or a needle) has hit something: stops it and notes the direction of the surface.
//   In:  r3 the projectile
//        r4 place: where it was before
//        r5 way: its way to the wall
//        r8 object: the object that it has hit, or kNone for the level
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82344EA0, projectile_stick_to_wall, {
    const uint32_t projectile = ctx.r3.u32, place = ctx.r4.u32, way = ctx.r5.u32, object = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t data = Data(ctx, projectile);
    uint32_t last = projectile;
    // Only a kind that sticks, and only if it isn't fixed to something yet
    if (((Load32(data + 352) >> 20) & 1) != 0 || Load32(data + 16) != kNone)
        return last;
    const uint32_t tag = Load32(data);
    Store32(frame.Address(0), Load32(way));
    Store32(frame.Address(4), Load32(way + 4));
    Store32(frame.Address(8), Load32(way + 8));
    const uint32_t definition = TagData(tag);
    const uint32_t settings = Load32(definition + 640);
    if (object == kNone)
    {
        Store32(frame.Address(16), Load32(data + 120));
        Store32(frame.Address(20), Load32(data + 124));
        Store32(frame.Address(24), Load32(data + 128));
        // Give the direction a length of 1
        Call(ctx, base, vector3d_normalize, frame.Address(16));
        // Where does it touch the wall?
        Call(ctx, base, ray_plane_intersection, place, way, way);
        const double share = ctx.f1.f64;
        const double wayX = Real(way);
        const double wayY = Real(way + 4);
        const double placeY = Real(place + 4);
        const double wayZ = Real(way + 8);
        const double placeZ = Real(place + 8);
        const double bitMore = Real(kOne4096th);
        StoreFloat(frame.Address(32), Single(wayX * bitMore + Single(wayX * share + Real(place))));
        StoreFloat(frame.Address(36), Single(wayY * bitMore + Single(wayY * share + placeY)));
        StoreFloat(frame.Address(40), Single(wayZ * bitMore + Single(wayZ * share + placeZ)));
        ctx.f1.f64 = Real(settings + 28);
        // Is there ground close by?
        const uint32_t floorNear = Call(ctx, base, level_find_floor_near, frame.Address(32), frame.Address(16), 0u, frame.Address(48));
        if (floorNear != 0)
        {
            Store32(frame.Address(0), Load32(frame.Address(48)));
            Store32(frame.Address(4), Load32(frame.Address(52)));
            Store32(frame.Address(8), Load32(frame.Address(56)));
        }
    }
    const double directionX = Real(frame.Address(0));
    const double minusOne = Real(kMinusOne);
    const double directionY = Real(frame.Address(4));
    const double directionZ = Real(frame.Address(8));
    Store32(data + 132, Load32(kZeroVector));
    Store32(data + 136, Load32(kZeroVectorY));
    Store32(data + 140, Load32(kZeroVectorZ));
    // It doesn't turn any more
    const uint32_t lastNow = Call(ctx, base, projectile_set_spin, projectile);
    StoreFloat(data + 360, Single(Single(directionX * minusOne) * minusOne));
    StoreFloat(data + 364, Single(Single(directionY * minusOne) * minusOne));
    StoreFloat(data + 368, Single(Single(directionZ * minusOne) * minusOne));
    Store32(data + 352, Load32(data + 352) | 0x100000);
    return lastNow;
})

// For a blow at a character with a sword: where the attacker should aim. The body is a capsule, a cylinder with round ends; the place is moved
// to the surface around it, at the height of the attacker, but not above or below the body.
//   In:  r3 unit: the character
//        r4 from: the place of the attacker, is changed
//        f1 radius: how thick the blow is
//   Out: r3 = 1 if the place was changed
// (name unconfirmed)
H3_REPLACE_INT(82348600, biped_get_height_to_attack, {
    const double radius = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32, from = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Only a character that stands by itself, and whose body in physics (+160) is a usual one
    const uint32_t data = Data(ctx, unit), bodyNumber = Load32(data + 160), definition = TagData(Load32(data));
    if (bodyNumber == kNone || Load32(data + 16) != kNone || (Load32(data + 172) >> 7 & 1) == 0 || (Load32(definition + 908) & 1) != 0)
        return unit;
    const uint32_t body = Load32(Load32(kPhysicsObjects) + 68) + (bodyNumber & 0xFFFF) * 144;
    if ((Load32(body + 4) >> 8 & 1) != 0 || int32_t(Load32(body + 36)) <= 0 || (Load8(Load32(body + 32) + 68) & 2) == 0)
        return unit;
    // Which of its two shapes does the body have now? The tag has capsules for standing and crouching, or, without any, balls. The place of
    // its middle is in the shape (+224)
    const bool hasCapsules = Load32(definition + 952) != 0;
    const uint32_t shapes = Load32(definition + (hasCapsules ? 956 : 968));
    const uint32_t standing = shapes + (hasCapsules ? 32 : 64), crouching = shapes + (hasCapsules ? 128 : 176);
    const uint32_t shape = Load32(Load32(body + 32) + 64), kind = Load32(shape + 16);
    const double x = Real(shape + 224), y = Real(shape + 228), z = Real(shape + 232);
    const uint32_t way = frame.Address(0), middle = frame.Address(16);
    StoreFloat(middle, x);
    StoreFloat(middle + 4, y);
    StoreFloat(middle + 8, z);
    // Where do the round ends begin? +912 is the height when it stands, +916 when it crouches, +920 the radius
    const double ownRadius = Real(definition + 920), wanted = radius < ownRadius ? radius : ownRadius;
    double bottom = Real(kSmallest), top = Real(kLargest);
    if (kind == standing || kind == crouching)
    {
        top = Single(Single(Real(definition + (kind == standing ? 912 : 916)) + z) - ownRadius);
        bottom = Single(ownRadius + z);
    }
    // The height of the attacker, but at least that of the lower end and at most that of the upper end
    const double fromZ = Real(from + 8), atLeast = fromZ > bottom ? fromZ : bottom, height = atLeast < top ? atLeast : top;
    StoreFloat(way, Single(Real(from) - x));
    StoreFloat(way + 4, Single(Real(from + 4) - y));
    StoreFloat(way + 8, Single(fromZ - height));
    ctx.f1.f64 = Single(ownRadius - wanted);
    const uint32_t isMoved = Call(ctx, base, vector3d_clamp_length, way);
    if (!True(isMoved))
        return isMoved;
    // The place is in the same direction, but nearer
    StoreFloat(from, Single(Real(way) + x));
    StoreFloat(from + 4, Single(Real(way + 4) + y));
    StoreFloat(from + 8, Single(Real(way + 8) + height));
    return isMoved;
})

// A weapon is loaded: lets the unit that holds it play the animation for that.
//   In:  r3 the weapon
//        r4 part: 0 the first magazine, 1 the second one
//        r5 isCertain: 1 also if another console decides about the player
// (name unconfirmed)
H3_REPLACE_INT(82349BD8, weapon_play_reload_animation, {
    const uint32_t weapon = ctx.r3.u32, part = ctx.r4.u32, isCertain = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    // +353 (byte) is 1 while somebody holds it, +364 is who
    const uint32_t data = Data(ctx, weapon), holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    const uint32_t mode = Load8(TlsSlot(ctx, kGame) + 20);
    if ((mode == simulation::kClient || mode == simulation::kHost) && !True(isCertain))
    {
        // Over a network, each console decides about its own players. Which player holds it?
        constexpr uint32_t kCharacters = 0x1003, kItems = 0xC;
        const uint32_t kindBit = ShiftBit(Signed8(Load8(data + 154)));
        uint32_t player = kNone;
        if ((kindBit & kCharacters) == 0)
        {
            if (const uint32_t holderNow = Load32(data + 364); (kindBit & kItems) != 0 && holderNow != kNone)
                player = Load32(Data(ctx, holderNow) + 380);
        }
        else
        {
            // +380 is the player, or that of the driver (+668)
            player = Load32(data + 380);
            if (const uint32_t rider = Load32(data + 668); player == kNone && rider != kNone)
                player = Load32(Data(ctx, rider) + 380);
        }
        if (player == kNone || !True(Call(ctx, base, player_belongs_to_this_console, player)))
            return 0;
    }
    if (holder == kNone)
        return 0;
    // +602 and +603 say which of the four weapons (+608) are in the hands
    const uint32_t holderData = Data(ctx, holder);
    const auto IsInHand = [&](uint32_t hand)
    {
        const int32_t slot = Byte(holderData + 602 + hand);
        return (slot != -1 ? Load32(holderData + 608 + uint32_t(slot) * 4) : kNone) == weapon;
    };
    const bool isInFirst = IsInHand(0), isInSecond = IsInHand(1);
    const int32_t magazine = int16_t(part);
    if ((!isInFirst && !isInSecond) || (magazine != 0 && magazine != 1))
        return 0;
    // The actions for the second magazine come right after those for the first one
    const uint32_t action = isInFirst ? actions::kPrimaryWeaponPrimaryReload : actions::kSecondaryWeaponPrimaryReload;
    if (!True(Call(ctx, base, unit_begin_plain_task, holder, action + uint32_t(magazine))))
        return 0;
    // Tell the others
    Call(ctx, base, object_tell_consoles_two_bytes, holder, isInFirst ? 1u : 0u, isInSecond ? 1u : 0u);
    return 1;
})

// Lets a character begin to say something, with the animation that belongs to talking.
//   In:  r3 unit: the character
//        r4 speech: what it says
//        r5 fact: one more fact about it, which is kept
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82352730, unit_begin_talk_animation, {
    constexpr uint32_t kHowImportant = 14, kRecordSize = 52;
    const uint32_t unit = ctx.r3.u32, speech = ctx.r4.u32, fact = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + 1022);  // state: what it says and plays now
    // Asks whether it may speak now, but doesn't look at the answer
    const uint32_t speechAt = frame.Address(0);
    Store32(speechAt, speech);
    Call(ctx, base, unit_speech_can_start, unit, kHowImportant, kNone, 0u, speechAt);

    // Describe the animation {+0 (2 bytes) which one or -1, +2 (byte) how important, +8 a sound or -1, +12 the speech, +18 (2 bytes) how
    // many ticks, +20 whom it means {+0 (2 bytes) and +4 or -1, +8 0, +12 -1}}
    const uint32_t record = frame.Address(16), whom = record + 20;
    for (uint32_t at = 0; at < kRecordSize; at += 4)
        Store32(record + at, 0);
    Store16(record, kNone);
    Store8(record + 2, kHowImportant);
    Store32(record + 8, kNone);
    Store32(record + 12, speech);
    // 0.8 seconds, rounded to the next tick
    const double ticksPerSecond = double(int32_t(SignedShort(TlsSlot(ctx, kGameTime) + 4)));
    Store16(record + 18, ToWhole(Single(Single(ticksPerSecond) * Real(kFourFifths) + Real(kHalf))));
    Store16(whom, kNone);
    Store32(whom + 4, kNone);
    Store32(whom + 12, kNone);
    const uint32_t wasPlayed = Call(ctx, base, unit_play_described_animation, unit, record);

    // Only if it really says this now, and not something more important
    if (Load32(state + 24) != speech)
        return wasPlayed;
    Store32(state + 88, fact);
    Store8(state + 76, 1);
    // It looks at whom it speaks to, and the others hear it
    return Call(ctx, base, speech_begun, unit, state + 12);
})

// A unit whose body fell freely becomes a normal one again: gives it a place and a direction from its first part, and begins the
// animation for getting up.
//   In:  r3 the unit
//        r4 graph: the tag with the animations, or kNone
//        r5 name: the name of the animation, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82355F60, biped_stand_up_from_fall, {
    const uint32_t unit = ctx.r3.u32, graph = ctx.r4.u32, name = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t data = Data(ctx, unit);
    const uint32_t model = TagData(Load32(TagData(Load32(data)) + 64)), skeleton = Load32(model + 12);
    // The skeleton in physics has one entry for each part of the body {.., +12 the place, +24 the turn (4 numbers), +40 the matrix, ..}. The
    // first one says where the body lies
    const uint32_t first = Load32((skeleton != kNone ? TagData(skeleton) : 0) + 52);
    const uint32_t direction = frame.Address(16), place = frame.Address(32), turn = frame.Address(48), sum = frame.Address(64),
        body = frame.Address(128);
    Call(ctx, base, memory_copy, body, first + 40, 52u);
    const uint32_t firstX = Load32(first + 12), firstY = Load32(first + 16), firstZ = Load32(first + 20);
    Copy(turn, first + 24, 16);
    // Where is the body now? The place of the unit is on the ground below it
    const uint32_t matrix = data + SignedShort(data + 316);
    Store32(place, Load32(matrix + 40));
    Store32(place + 4, Load32(matrix + 44));
    StoreFloat(place + 8, Single(Real(matrix + 48) - Real(first + 20)));
    // Its direction, but only on the ground: the part up and down (z) is 0
    const double zero = Real(kZero);
    Call(ctx, base, matrix4x3_multiply, matrix, body, sum);
    Store32(direction, Load32(sum + 4));
    Store32(direction + 4, Load32(sum + 8));
    StoreFloat(direction + 8, zero);
    Call(ctx, base, vector3d_normalize, direction);
    if (ctx.f1.f64 == zero)
    {
        // It looks straight up or down, so any direction will do
        Store32(direction, Load32(kForward));
        Store32(direction + 4, Load32(kForwardY));
        Store32(direction + 8, Load32(kForwardZ));
    }
    Call(ctx, base, object_move_and_tell, unit, place, direction, kUp, 0u, 0u);
    // It stands up with an animation
    if (graph != kNone && name != kNone)
    {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = zero;
        Call(ctx, base, unit_request_animation, unit, graph, names::kCurrent, names::kCurrent, name, 0u, 2u, 29u);
    }
    // The first part of the body keeps its place, so that the change can't be seen
    const uint32_t firstTurn = data + SignedShort(data + 308);
    Copy(firstTurn, turn, 16);
    Store32(firstTurn + 16, firstX);
    Store32(firstTurn + 20, firstY);
    Store32(firstTurn + 24, firstZ);
    Call(ctx, base, object_place_with_children, unit);
    return 1;
})

// A device (such as a door or a lift) plays another animation from now on. It is moved so that it doesn't jump. For scripts.
//   In:  r3 the device, or kNone
//        r4 name: the name of the animation
//        f1 seconds: how long the change takes
// (name unconfirmed)
H3_REPLACE_INT(823598C8, device_set_position_track, {
    constexpr uint32_t kDeviceKinds = 400;               // the kinds of objects that are devices, one bit each
    // In a device: what it hangs on, where it is, bits, its two movements, and the channel that plays the animation of its position
    constexpr uint32_t kParent = 16, kPlace = 84, kForward = 96, kUp = 108, kBits = 352, kMovement = 372, kSpeedOfTrack = 388;
    constexpr uint32_t kChannel = 448, kAnimation = 456, kAnimationTicks = 472;
    constexpr uint32_t kIsChanged = 1 << 2, kPlaysTrack = 1 << 3;  // of its bits
    // How something is placed {how large, +4 forward, +16 left, +28 up, +40 where}
    constexpr uint32_t kPlacementSize = 52, kForwardIn = 4, kUpIn = 28, kPlaceIn = 40;
    const double seconds = ctx.f1.f64;
    const uint32_t device = ctx.r3.u32, name = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t data = device != kNone ? Call(ctx, base, object_try_and_get_and_verify_type, device, kDeviceKinds) : 0;
    if (data == 0)
        return 0;
    // It needs a model with animations
    const uint32_t model = Load32(TagData(Load32(data)) + 64);
    if (model == kNone || Load32(TagData(model) + 12) == kNone || Load16(Data(ctx, device) + 336) == 0xFFFF)
        return 0;
    const uint32_t state = data + SignedShort(data + 336);
    const double zero = Real(kZero);
    // Several placements: the one that it has now, the one that it should get, and three to work with
    const uint32_t now = frame.Address(96), wanted = frame.Address(32);
    const uint32_t first = frame.Address(224), last = frame.Address(160), undo = frame.Address(288);

    const auto GetPlacementNow = [&](uint32_t to) {
        Call(ctx, base, matrix4x3_from_forward_and_up, to, data + kForward, data + kUp);
        Copy(to + kPlaceIn, data + kPlace, 12);
    };
    // Where an animation puts the device at one moment
    const auto PictureAt = [&](uint32_t animation, double when, uint32_t to) {
        ctx.f1.f64 = when;
        Call(ctx, base, animation_get_bone_matrix, Load32(state + 124), animation, 0u, 0u, to);
    };
    // The number of the part that marks the origin of the model, or kNone {.., +20 how many parts, +24 the parts: +0 the name}
    const auto FindOrigin = [&]() -> uint32_t {
        const uint32_t animations = TagData(Load32(state + 124)), count = Load32(animations + 20);
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            if (Load32(Load32(animations + 24) + i * 32) == names::kOriginMarker)
                return i;
        return kNone;
    };

    // The old animation: where has it moved the device to, and how fast does it move now?
    GetPlacementNow(now);
    Call(ctx, base, memory_copy, wanted, now, kPlacementSize);
    double speed = zero;
    const bool playsTrack = (Load32(data + kBits) & kPlaysTrack) != 0;
    if (playsTrack)
    {
        const uint32_t animation = Load32(data + kAnimation);
        const double when = Single(Real(data + kAnimationTicks) * Real(kOne30th));
        PictureAt(animation, zero, first);
        PictureAt(animation, when, last);
        if (const uint32_t origin = FindOrigin(); origin != kNone)
        {
            const uint32_t object = Data(ctx, device);
            Call(ctx, base, memory_copy, wanted, object + SignedShort(object + 316) + Signed16(origin) * kPlacementSize, kPlacementSize);
        }
        else
        {
            // From the first picture to this one, and from there on to where it is
            Call(ctx, base, matrix4x3_inverse, first, undo);
            Call(ctx, base, matrix4x3_multiply, last, undo, first);
            Call(ctx, base, matrix4x3_multiply, wanted, first, wanted);
        }
        // How far it was in the last step
        const double step = Real(TlsSlot(ctx, kGameTime) + 8), before = Single(when - step);
        if (step > zero && before > zero)
        {
            PictureAt(animation, before, first);
            const double x = Single(Real(last + 40) - Real(first + 40)), y = Single(Real(last + 44) - Real(first + 44));
            const double z = Single(Real(last + 48) - Real(first + 48));
            if (const double squared = Single(z * z + Single(y * y + Single(x * x))); squared > zero)
                speed = Single(Single(std::sqrt(squared)) / step);
        }
    }

    // The movements that a script or a player has wanted are over
    for (uint32_t i = 0; i < 2; ++i)
        StoreFloat(data + kMovement + i * 4, zero);
    for (uint32_t i = 3; i < 11; ++i)
        StoreFloat(data + kMovement + i * 4, zero);

    // The new animation begins at its own first picture. So that the device doesn't jump, put it itself where the old one has moved it to
    // (unless it hangs on something)
    if (playsTrack && Load32(data + kParent) == kNone)
    {
        const uint32_t forward = frame.Address(0), up = frame.Address(16);
        Copy(forward, wanted + kForwardIn, 12);
        Copy(up, wanted + kUpIn, 12);
        Call(ctx, base, vector3d_normalize, forward);
        Call(ctx, base, vector3d_normalize, up);
        const auto IsNear = [&](uint32_t a, uint32_t b) {
            for (uint32_t i = 0; i < 12; i += 4)
                if (!(std::fabs(Single(Real(a + i) - Real(b + i))) < Real(kTiny)))
                    return false;
            return true;
        };
        if (!IsNear(now + kPlaceIn, wanted + kPlaceIn) || !IsNear(now + kForwardIn, forward) || !IsNear(now + kUpIn, up))
        {
            Call(ctx, base, object_move_and_tell, device, wanted + kPlaceIn, forward, up, 0u, 0u);
            // If it still fades from one pose into another, both poses have to be seen from the new place {.., +308 and +312 where they are}
            const uint32_t object = Data(ctx, device);
            if (const uint32_t second = Load16(object + 312); second != 0xFFFF)
            {
                const uint32_t poses[] = {object + Signed16(second), object + SignedShort(object + 308)}, change = wanted;
                // Out of the old place ..
                Call(ctx, base, matrix4x3_to_orientation, now, change);
                for (const uint32_t pose : poses)
                    Call(ctx, base, placement_multiply, change, pose, pose);
                // .. and into the new one
                GetPlacementNow(last);
                Call(ctx, base, matrix4x3_inverse, last, undo);
                Call(ctx, base, matrix4x3_to_orientation, undo, change);
                for (const uint32_t pose : poses)
                    Call(ctx, base, placement_multiply, change, pose, pose);
            }
        }
    }
    // Change smoothly
    if (seconds > zero && Load16(Data(ctx, device) + 312) != 0xFFFF)
    {
        ctx.f1.f64 = seconds;
        Call(ctx, base, object_update_node_functions, device);
    }

    // Begin the new animation; without one, take the usual one
    const uint32_t wasStarted = Call(ctx, base, device_start_position_animation, device, name);
    if (True(wasStarted))
    {
        if (speed > zero)
        {
            // It goes on with the speed of the old one: how far it goes from the first to the last picture, times that speed
            const uint32_t animation = Load32(data + kAnimation);
            Call(ctx, base, animation_channel_get_length_seconds, data + kChannel);
            if (const double length = ctx.f1.f64; length > zero)
            {
                PictureAt(animation, zero, first);
                PictureAt(animation, length, last);
                const double x = Single(Real(last + 40) - Real(first + 40)), y = Single(Real(last + 44) - Real(first + 44));
                const double z = Single(Real(last + 48) - Real(first + 48));
                if (const double squared = Single(y * y + Single(x * x + Single(z * z))); squared > zero)
                    StoreFloat(data + kSpeedOfTrack, Single(Single(std::sqrt(squared)) * speed));
            }
        }
    }
    else
        Call(ctx, base, device_start_position_animation, device, names::kPosition);
    // Everything that is fixed to it goes along
    Call(ctx, base, object_wake, device);
    Call(ctx, base, object_place_with_children, device);
    const uint32_t bits = Load32(data + kBits) | kIsChanged;
    Store32(data + kBits, True(wasStarted) ? bits | kPlaysTrack : bits & ~kPlaysTrack);
    return wasStarted;
})

// Changes how much health and shield a unit has at most. For scripts.
//   In:  r3 the unit, or kNone
//        f1 the health
//        f2 the shield
//   Out: r3 = a leftover
H3_REPLACE_INT(8235A958, unit_set_maximum_vitality, {
    const double shield = ctx.f2.f64;
    const double health = ctx.f1.f64;
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t home = ctx.r1.u32;  // the caller's part of the stack, where a function can keep its arguments
    GuestFrame frame(ctx, base, 16);
    StoreFloat(home + 28, health);
    StoreFloat(home + 36, shield);
    if (unit == kNone)
        return unit;
    // Mark 2 of +276: not a dead one
    if (((Load32(Data(ctx, unit) + 276) >> 2) & 1) != 0)
        return unit;
    return Call(ctx, base, object_set_damage_reals, unit, home + 28, home + 36);
})

// Changes how much health and shield the units of a list have at most. For scripts.
//   In:  r3 the list, or kNone
//        f1 the health
//        f2 the shield
//   Out: r3 = kNone
H3_REPLACE_INT(8235A9C0, units_set_maximum_vitality, {
    constexpr uint32_t kIsDead = 1 << 2;  // bit of a unit at +276
    const uint32_t list = ctx.r3.u32;
    const double health = ctx.f1.f64, shield = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t healthAt = frame.Address(8), shieldAt = frame.Address(4);
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        // The dead keep what they have
        StoreFloat(shieldAt, shield);
        StoreFloat(healthAt, health);
        if ((Load32(Data(ctx, unit) + 276) & kIsDead) == 0)
            Call(ctx, base, object_set_damage_reals, unit, healthAt, shieldAt);
    });
    return kNone;
})

// Changes how much health and shield the units of a list have now. For scripts.
//   In:  r3 the list, or kNone
//        f1 the health
//        f2 the shield
//   Out: r3 = kNone
H3_REPLACE_INT(8235AC18, units_set_current_vitality, {
    const uint32_t list = ctx.r3.u32;
    const double health = ctx.f1.f64, shield = ctx.f2.f64;
    GuestFrame frame(ctx, base, 64);
    // The numbers are put in the registers again each time, because the function before may have changed them
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        ctx.f1.f64 = health;
        ctx.f2.f64 = shield;
        Call(ctx, base, unit_set_current_vitality, unit);
    });
    return kNone;
})

// Lets the units of a list not react when they are hit, or react again. For scripts.
//   In:  r3 the list, or kNone
//        r4 isImpervious: 1 or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(8235AD08, unit_impervious, {
    constexpr uint32_t kDoesNotReact = 0x40000;  // bit of a unit at +372
    const uint32_t list = ctx.r3.u32, isImpervious = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    uint32_t last = kNone;
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        if (const uint32_t data = UnitData(ctx, unit); data != 0)
        {
            const uint32_t bits = Load32(data + 372);
            Store32(data + 372, True(isImpervious) ? bits | kDoesNotReact : bits & ~kDoesNotReact);
        }
        last = 1;
    });
    return last;
})

// The units of a list don't leave their weapons and grenades behind when they die. For scripts.
//   In:  r3 the list, or kNone
//   Out: r3 = kNone
H3_REPLACE_INT(8235AE78, unit_doesnt_drop_items, {
    constexpr uint32_t kKeepsItems = 0x8000;  // bit of a unit at +372
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        // Gives the object's data, or 0 if it isn't a unit
        if (const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, unit, kUnitKinds); data != 0)
            Store32(data + 372, Load32(data + 372) | kKeepsItems);
    });
    return kNone;
})

// Lets all units of a list play an animation. For scripts.
//   In:  r3 the list, or kNone
//        r4 graph: the tag with the animations
//        r5 name: the name of the animation
//        r6 interpolates: 1: goes over to it smoothly
//   Out: r3 = 1 if all could, else 0
H3_REPLACE_INT(8235B010, custom_animation_list, {
    const uint32_t list = ctx.r3.u32, graph = ctx.r4.u32, name = ctx.r5.u32, interpolates = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    bool canAll = true;
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        // As soon as one can't, the ones behind it aren't asked any more
        if (UnitData(ctx, unit) != 0 && canAll)
            canAll = True(Call(ctx, base, custom_animation, unit, graph, name, interpolates));
    });
    return canAll ? 1 : 0;
})

// Puts the units of a list into some seats of a vehicle at once, without the way there. For scripts.
//   In:  r3 the vehicle, or kNone
//        r4 seats: the name of the seats
//        r5 list: the list of the units, or kNone
//   Out: r3 = how many sit there now
H3_REPLACE_INT(8235B870, vehicle_load_magic, {
    constexpr uint32_t kIsDead = 1 << 2, kFree = 2, kSeatSize = 12;
    const uint32_t vehicle = ctx.r3.u32, seats = ctx.r4.u32, list = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 992);
    if (vehicle == kNone || (Load32(Data(ctx, vehicle) + 276) & kIsDead) != 0)
        return 0;
    // Which seats have that name, and are free? {vehicle, +4 (16 bits) which seat, .. 12 bytes}
    const uint32_t action = frame.Address(16), found = frame.Address(80);
    // (it doesn't use the 4)
    const int32_t seatCount = int32_t(Call(ctx, base, unit_find_near_seats, vehicle, seats, 4u, kFree, found));
    if (seatCount <= 0)
        return 0;

    // Puts a unit into a seat, if it has an animation for it
    const auto SitDown = [&](uint32_t unit, uint32_t data, uint32_t seat) {
        const uint32_t owner = Load32(seat), index = Load16(seat + 4);
        if (owner == kNone || !True(Call(ctx, base, unit_may_use_seat_animations, unit, owner, index)))
            return false;
        // It leaves the seat that it had
        if (Load32(data + 16) != kNone)
            Call(ctx, base, unit_begin_plain_task, unit, actions::kVehicleExitImmediate);
        // The action {17, +4 vehicle, +8 (16 bits) seat, +10 (byte) 0, +11 (byte) 1: at once, .. 52 bytes}
        for (uint32_t i = 0; i < 52; i += 4)
            Store32(action + i, 0);
        Store32(action, actions::kVehicleEnter);
        Store32(action + 4, owner);
        Store16(action + 8, index);
        Store8(action + 11, 1);
        if (!True(Call(ctx, base, object_submit_action, unit, action)))
            return false;
        // A character of the computer must know that it has reached its goal
        if (const uint32_t actor = Load32(data + 364); actor != kNone)
        {
            const uint32_t ownerNow = Load32(seat);
            Call(ctx, base, actor_set_vehicle_to_enter, actor, Call(ctx, base, object_or_carrying_vehicle, ownerNow), 1u);
            ctx.f1.f64 = Real(kZero);
            Call(ctx, base, actor_set_vehicle_seat, actor, ownerNow, uint32_t(Load16(seat + 4)), 0u, 1u);
        }
        Store32(seat, kNone);  // taken
        return true;
    };
    // Each unit takes the first seat that it can
    uint32_t count = 0;
    ForEachInList(ctx, base, list, frame.Address(0), [&](uint32_t unit) {
        const uint32_t data = Data(ctx, unit);
        if ((ShiftBit(Signed8(Load8(data + 154))) & kUnitKinds) == 0)
            return;
        for (int32_t i = 0; i < seatCount; ++i)
        {
            if (SitDown(unit, data, found + uint32_t(i) * kSeatSize))
            {
                count = Signed16(count + 1);
                return;
            }
        }
    });
    return count;
})

// A character that wants to leap: makes a grid of places around the goal, to see where it can land.
//   In:  r3 the character
//        r4 rows: how many rows
//        r5 columns: how many places in a row
//        r6 matrix: where the goal is, and how it is turned
//        f1 firstRow: where the first row is
//        f2 firstColumn: where the first place in a row is
//        f3 rowStep: how far the rows are apart
//        f4 columnStep: how far the places are apart
// (name unconfirmed)
H3_REPLACE_INT(8235FDE8, biped_leap_make_target_grid, {
    // In the character: the size of the grid (2 bytes each) and its places (12 bytes each, 32 rows for each column), how the grid is
    // placed, how high the lowest place is, and the highest and the lowest place
    constexpr uint32_t kRows = 1372, kColumns = 1374, kGrid = 1376, kColumnSize = 32 * 12;
    constexpr uint32_t kMatrix = 13664, kLowestHeight = 13712, kHighest = 13716, kLowest = 13728;
    // In a matrix: scale, ahead, left, up, place
    constexpr uint32_t kScale = 0, kAhead = 4, kLeft = 16, kUp = 28, kPlace = 40, kMatrixSize = 52;
    const double firstRow = ctx.f1.f64, firstColumn = ctx.f2.f64, rowStep = ctx.f3.f64, columnStep = ctx.f4.f64;
    const uint32_t character = ctx.r3.u32, rows = ctx.r4.u32, columns = ctx.r5.u32, matrix = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t data = Data(ctx, character), goal = matrix + kPlace;
    const uint32_t floor = frame.Address(16), wanted = frame.Address(32);
    // Where would the character stand if it came down there? Not everywhere is ground below
    const auto FindFloor = [&](uint32_t place) { return True(Call(ctx, base, unit_find_floor, character, place, 0u, 0u, floor)); };
    const auto SetPlace = [&](uint32_t which, uint32_t place) { Copy(data + which, place, 12); };

    Store16(data + kRows, rows);
    Store16(data + kColumns, columns);
    Call(ctx, base, memory_copy, data + kMatrix, matrix, kMatrixSize);
    // The highest and the lowest so far: the floor below the goal, or else the goal itself
    SetPlace(kHighest, goal);
    SetPlace(kLowest, goal);
    if (FindFloor(goal))
    {
        StoreFloat(data + kLowestHeight, Real(floor + 8));
        SetPlace(kHighest, floor);
        SetPlace(kLowest, floor);
    }
    const double zero = Real(kZero);
    // How far a place is away from the goal, seen from above, squared
    const auto Distance = [&](uint32_t place) {
        const uint32_t middle = data + kMatrix + kPlace;
        const double x = Single(Real(place) - Real(middle)), y = Single(Real(place + 4) - Real(middle + 4));
        return Single(y * y + Single(x * x));
    };
    for (uint32_t row = 0; int32_t(row) < int32_t(rows); ++row)
        for (uint32_t column = 0; int32_t(column) < int32_t(columns); ++column)
        {
            // From its place in the grid to its place in the level
            const double scale = Real(matrix + kScale);
            const double left = Single(scale * Single(ToReal(column) * columnStep + firstColumn));
            const double ahead = Single(scale * Single(ToReal(row) * rowStep + firstRow));
            const double up = Single(scale * zero);
            const auto Axis = [&](uint32_t axis, uint32_t i) { return Real(matrix + axis + i * 4); };
            StoreFloat(wanted, Single(Single(left * Axis(kLeft, 0) + Single(Axis(kAhead, 0) * ahead + Single(up * Axis(kUp, 0)))) + Axis(kPlace, 0)));
            StoreFloat(wanted + 4,
                Single(Single(Axis(kLeft, 1) * left + Single(Axis(kAhead, 1) * ahead + Single(Axis(kUp, 1) * up))) + Axis(kPlace, 1)));
            StoreFloat(wanted + 8,
                Single(Single(ahead * Axis(kAhead, 2) + Single(Axis(kUp, 2) * up + Single(Axis(kLeft, 2) * left))) + Axis(kPlace, 2)));
            // On the floor there, if there is one
            const uint32_t place = data + kGrid + column * kColumnSize + row * 12;
            Copy(place, wanted, 12);
            if (FindFloor(wanted))
                Copy(place, floor, 12);

            // The highest place; of two that are equally high, the one that is nearer to the goal
            const double height = Real(place + 8), highest = Real(data + kHighest + 8);
            if (height > highest || (height == highest && Distance(place) < Distance(data + kHighest)))
                SetPlace(kHighest, place);
            if (height < Real(data + kLowest + 8))
            {
                SetPlace(kLowest, place);
                StoreFloat(data + kLowestHeight, height);
            }
        }
    return 0;
})

// A little thing on a screen begins to drift: in a direction taken by chance.
//   In:  r3 object: the object with the screen
//        f1 seconds: how long it goes on
//        f2 speed: how fast
//        f3 pause: how long it waits before
//   Out: r3 = the object
// (name unconfirmed)
H3_REPLACE_INT(82365EA8, screen_float_begin_drift, {
    const double pause = ctx.f3.f64;
    const double speed = ctx.f2.f64;
    const double seconds = ctx.f1.f64;
    const uint32_t object = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, object);
    // In any direction. The numbers come from the game's own row, which is the same each time a film is played
    const double part = Single(Single(double(NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16)) * Real(kRandomToPart));
    const double angle = Single(part * Real(kFullTurn));
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = ctx.f1.f64;
    ctx.f1.f64 = angle;
    Call(ctx, base, math_cosine);
    StoreFloat(data + 628, Single(Single(sine) * speed));
    StoreFloat(data + 624, Single(Single(ctx.f1.f64) * speed));
    // Where it begins
    Copy(data + 632, data + 580, 8);
    // How many ticks it takes (+620), and how many it waits before (+622), to the nearest whole number
    const auto InTicks = [&](double time) { return ToWhole(Single(ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) * time + Real(kHalf))); };
    Store16(data + 618, 0);
    Store16(data + 620, InTicks(seconds));
    Store8(data + 616, 1);
    Store8(data + 617, 0);
    Store16(data + 622, InTicks(pause));
    Store8(data + 640, 0);
    return object;
})

// A little thing on a screen begins to come back into the picture: works out its way to a place inside, with a speed that gets smaller.
//   In:  r3 object: the object with the screen
//        f1 seconds: how long it goes on
// (name unconfirmed)
H3_REPLACE_INT(82366018, screen_float_begin_return, {
    // In the object's data, each with a number from left to right and one from top to bottom: +580 how fast it moves, +588 where it is,
    // +632 and +644 the same at the beginning of the return, +652 and +660 its curve. And +618 the steps that are done, +620 all steps
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), time = TlsSlot(ctx, kGameTime);
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const double speeds[] = {Real(data + 580), Real(data + 584)};
    Copy(data + 632, data + 580, 8);
    Store64(data + 624, Load64(kZeroVector));
    Store8(data + 617, 0);
    Store16(data + 618, 0);
    Store16(data + 622, 0);
    Store8(data + 640, 1);
    const int16_t steps = int16_t(ppc::Fctiwz(Single(double(Short(time + 4)) * seconds + Real(kHalf))));
    Store16(data + 620, uint32_t(int32_t(steps)));
    Copy(data + 644, data + 588, 8);

    // The curve is place + speed * t + square * t^2 + cube * t^3. It begins with the place and the speed of now, and comes to rest at the
    // goal when the time is over
    const double one = Real(kOne), length = Single(Real(time + 8) * double(steps));
    const double lengthSquare = Single(length * length);
    const double perSecond = Single(one / length), perSquare = Single(one / lengthSquare);
    const double perCube = Single(one / Single(lengthSquare * length));
    for (uint32_t i = 0; i < 2; ++i)
    {
        // The picture repeats itself: the goal is always the same place in it, but as many pictures on as it comes at 3/4 of its speed
        const bool isNegative = speeds[i] < Real(kZero);
        const int16_t moved = int16_t(ppc::Fctiwz(Single(Single(speeds[i] * length) * Real(kThreeQuarters))));
        const int16_t pictures = isNegative ? int16_t(-moved) : moved;
        const double goal = Single(double(pictures) + Real(isNegative ? kUsualPlaceBackwards : kUsualPlace));
        const double way = Single(goal - Real(data + 644 + i * 4)), speed = Real(data + 632 + i * 4);
        const double cube = Single(speed * perSquare - Single(Single(perCube * way) * Real(kTwo)));
        const double square = Single(Single(perSecond * speed) * Real(kMinusHalf) - Single(Single(cube * length) * Real(kOneAndHalf)));
        StoreFloat(data + 660 + i * 4, cube);
        StoreFloat(data + 652 + i * 4, square);
    }
    return ctx.r3.u32;
})

// Draws a cloth, such as a flag: each side with all its triangles, three corners each.
//   In:  r3 the cloth
//        r4 pass: only handed on
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823682E8, cloth_draw, {
    // What is kept about a cloth {.., +4 its tag, +8 the object that it hangs on, .., +32 its points: {the place, .., +24 the direction}}
    constexpr uint32_t kClothSize = 5892, kPoints = 32, kPointSize = 28;
    // Its tag {.., +24 the material, +28 (2 bytes) how many points it is wide, +30 (2 bytes) and high, .., +104 for each point where it is in
    // the picture (20 bytes), .., +112 how many corners the triangles have, +116 for each corner, which point it is (2 bytes)}
    constexpr uint32_t kMaterial = 24, kWidth = 28, kHeight = 30, kPictures = 104, kPictureSize = 20, kCornerCount = 112, kCorners = 116;
    // A corner as the graphics chip gets it {the place, +12 the place in the picture, +20 where it looks to, +24 and +28 two more directions}
    constexpr uint32_t kMostCorners = 726, kCornerSize = 32;
    constexpr uint32_t kWithoutBacks = 6, kWithoutFronts = 2;  // which triangles are left out: those that are seen from behind, or the others
    const uint32_t cloth = ctx.r3.u32, pass = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 23344);
    const uint32_t sideways = frame.Address(0), corners = frame.Address(32);
    const uint32_t data = TlsElement(ctx, tls::kCloth, cloth, kClothSize), definition = TagData(Load32(data + 4));
    const uint32_t renderState = Call(ctx, base, object_get_render_state, Load32(data + 8));
    // Can it be seen, and does it have a material?
    if (renderState == kNone || Load32(definition + kMaterial) == kNone)
        return ctx.r3.u32;
    const uint32_t light = TlsElement(ctx, tls::kObjectRenderStates, renderState, 1228) + 568;

    // First the front, then the back: the same corners, but one of the directions is turned around
    for (uint32_t side = 0; side < 2; ++side)
    {
        const int32_t direction = side == 0 ? 1 : -1;
        const int32_t count = std::min(int32_t(Load32(definition + kCornerCount)), int32_t(kMostCorners));
        Store64(frame.Address(16), uint64_t(int64_t(direction)));  // (only on the way to a real number)
        StoreFloat(sideways, Single(direction * Real(kZero)));
        StoreFloat(sideways + 4, direction);
        StoreFloat(sideways + 8, Single(direction * Real(kZero)));
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t number = SignedShort(Load32(definition + kCorners) + uint32_t(i) * 2);
            const uint32_t point = data + kPoints + number * kPointSize, corner = corners + uint32_t(i) * kCornerSize;
            const uint32_t picture = Load32(definition + kPictures) + number * kPictureSize;
            Copy(corner, point, 12);
            Copy(corner + 12, picture + 12, 8);
            Store32(corner + 20, Load32(point + 24));
            // Two more directions, which the lighting needs, are the same for all
            Store32(corner + 24, Call(ctx, base, vector3d_pack, kForward));
            Store32(corner + 28, Call(ctx, base, vector3d_pack, sideways));
        }
        // Between four points that are next to each other there are two triangles
        const uint32_t triangles = (SignedShort(definition + kHeight) - 1) * 2 * (SignedShort(definition + kWidth) - 1);
        Call(ctx, base, corners_draw_with_material, corners, triangles, Load32(definition + kMaterial),
            side == 0 ? kWithoutBacks : kWithoutFronts, pass, light);
    }
    return ctx.r3.u32;
})

// Says whether a cloth shall be moved in this tick. If all players are far away, that is enough every few ticks.
//   In:  r3 the cloth
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823685A0, cloth_must_move, {
    constexpr uint32_t kClothSize = 5892, kPlace = 16, kMovesAlways = 28, kLastTick = 5888, kUsers = 4;  // the first four: in its data
    constexpr uint32_t kCameraSize = 352, kLook = 124, kViewSize = 968;
    const uint32_t cloth = ctx.r3.u32, number = uint16_t(cloth);
    ppc::FlushModeOff flushModeOff(ctx);
    // The game must run
    const uint32_t game = TlsSlot(ctx, kGame);
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0)
        return 0;
    // Only once for each tick
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, kClothSize), now = Load32(TlsSlot(ctx, kGameTime) + 12);
    const int32_t lastTick = int32_t(Load32(entry + kLastTick)), tick = int32_t(now);
    if (tick <= lastTick)
        return 0;
    // Always in the game's own films, and when this number says so
    if (const uint32_t cinematics = TlsSlot(ctx, tls::kCinematics); cinematics != 0 && Load8(cinematics + 5) != 0)
        return 1;
    if (Real(entry + kMovesAlways) != Real(kZero))
        return 1;

    // How far away is it from the nearest of the players at this console? With a zoom it looks nearer
    double nearest = Real(kLargest);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            continue;
        // The camera is behind the point that it looks at {.., +84 this point, .., +116 how far behind, .., +124 in which direction, ..}
        const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + user * kCameraSize;
        const double behind = -Real(camera + 116), zoom = Real(TlsSlot(ctx, tls::kObservers) + user * kViewSize + 380);
        double way[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            const double eye = Single(Real(camera + kLook + i * 4) * behind + Real(camera + 84 + i * 4));
            way[i] = Single(Real(entry + kPlace + i * 4) - eye);
        }
        const double distance = Single(std::sqrt(Single(way[0] * way[0] + Single(way[2] * way[2] + Single(way[1] * way[1])))));
        if (const double seems = Single(distance * zoom); seems < nearest)
            nearest = seems;
    }

    // Far away only every eighth, fourth or second tick is enough. The cloths take turns; whichever has waited longer than that, moves, too
    const auto HasWaited = [&](int32_t ticks) { return int32_t(now - uint32_t(ticks)) > lastTick; };
    if (nearest > Real(kTwenty))
        return int32_t(number) % 8 == tick % 8 || HasWaited(7) ? 1 : 0;
    if (nearest > Real(kFifteen))
        return int32_t(number) / 2 % 4 == tick % 4 || HasWaited(3) ? 1 : 0;
    if (nearest > Real(kTen))
        return ((now ^ number) & 1) == 0 || HasWaited(1) ? 1 : 0;
    return 1;
})

// Finds the points where a cloth is fixed to its object: puts the object's markers in order from the lowest to the highest, and gives each a
// point of the cloth.
//   In:  r3 the cloth
//   Out: r3 = 1 if there are any
// (name unconfirmed)
H3_REPLACE_INT(82368900, cloth_find_holders, {
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 960);
    constexpr uint32_t kMost = 6, kMarkerBytes = 112, kPlace = 96, kHolders = 3436, kHowMany = 3460;
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, 5892), object = Load32(entry + 8), definition = TagData(Load32(entry + 4));
    const uint32_t pointAt = frame.Address(0), numberAt = frame.Address(8), perRowAt = frame.Address(40);
    const uint32_t order = frame.Address(16), spare = frame.Address(48), markers = frame.Address(160);
    // The object's markers {.., +96 the place}, and their order. (The game counts only to 3 here, so the fifth and the sixth begin as 0)
    for (uint32_t i = 0; i < kMost; ++i)
        Store32(order + i * 4, i < 4 ? i : 0);
    const int32_t count = int16_t(Call(ctx, base, object_markers_get, object, Load32(definition + 4), markers, kMost, 0u));
    Store16(entry + kHowMany, uint32_t(count));
    // From the lowest to the highest one. Bit 2 of the tag: along x in place of z
    const uint32_t axis = (Load32(definition) & 2) != 0 ? 0 : 2;
    for (int32_t i = 0; i < count; ++i)
        for (int32_t j = i + 1; j < count; ++j)
        {
            const uint32_t one = markers + uint32_t(i) * kMarkerBytes, other = markers + uint32_t(j) * kMarkerBytes;
            if (!(Real(one + kPlace + axis * 4) > Real(other + kPlace + axis * 4)))
                continue;
            Call(ctx, base, memory_copy, spare, one, kMarkerBytes);
            Call(ctx, base, memory_copy, one, other, kMarkerBytes);
            Call(ctx, base, memory_copy, other, spare, kMarkerBytes);
            const uint32_t number = Load32(order + uint32_t(i) * 4);
            Store32(order + uint32_t(i) * 4, Load32(order + uint32_t(j) * 4));
            Store32(order + uint32_t(j) * 4, number);
        }
    if (count > 0)
    {
        // The cloth is a net of points: +28 how many in a row, +30 how many rows. Each marker holds one point {which, +2 the marker's number}
        const uint32_t rows = SignedShort(definition + 30);
        Store64(pointAt, uint64_t(int64_t(count)));
        Store64(numberAt, uint64_t(int64_t(int32_t(rows))));
        for (uint32_t i = 0; int32_t(i) < Short(entry + kHowMany); ++i)
        {
            // The first marker holds the first row, the last one the last row, and the others rows between them
            if (i == 0)
                Store32(pointAt, 0);
            else if (i == SignedShort(entry + kHowMany) - 1)
                Store32(pointAt, (SignedShort(definition + 30) - 1) * SignedShort(definition + 28));
            else
            {
                Store64(numberAt, i);
                ctx.f1.f64 = Single(ToReal(i) * Single(ToReal(rows) / Single(double(count))));
                Call(ctx, base, game_ceil);
                const double row = Single(ctx.f1.f64);
                const uint32_t perRow = SignedShort(definition + 28);
                Store64(perRowAt, uint64_t(int64_t(int32_t(perRow))));
                Store32(pointAt, ToWhole(Single(ToReal(perRow) * row)));
            }
            Store16(entry + kHolders + i * 4, Load32(pointAt));
            Store16(entry + kHolders + i * 4 + 2, Load32(order + i * 4));
        }
    }
    // The tag may name a second kind of marker (+8): that one holds the last point of the whole net
    if (const uint32_t holders = SignedShort(entry + kHowMany); int32_t(holders) < int32_t(kMost) && Load32(definition + 8) != 0)
    {
        Store16(entry + kHolders + holders * 4 + 2, Load32(order + holders * 4));
        Store16(entry + kHolders + holders * 4, Load32(definition + 100) - 1);
        Store16(entry + kHowMany, Load16(entry + kHowMany) + 1);
    }
    return Short(entry + kHowMany) > 0 ? 1 : 0;
})

// Lets a cloth hang and wave: pulls its points together again where they are too far apart, several times for each tick.
//   In:  r3 the cloth
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82368E98, cloth_update_points, {
    constexpr uint32_t kClothSize = 5892, kMostRounds = 15;
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The cloth {.., +4 its tag, .., +28 how strongly it is moved, +32 the points (28 bytes each, they begin with the place), .., +3420 which
    // points are fixed (one bit each), .., +3462 the threads that matter most (2 bytes each), .., +5884 (2 bytes) how many}
    const uint32_t data = TlsElement(ctx, tls::kCloth, cloth, kClothSize), definition = TagData(Load32(data + 4));
    const double zero = Real(kZero), shortest = Real(kTiny), half = Real(kHalf), two = Real(kTwo);
    const auto Point = [&](uint32_t number) { return data + 32 + number * 28; };
    const auto IsFixed = [&](uint32_t number) {
        return (Load32(data + 3420 + uint32_t(int32_t(number) >> 5) * 4) & ShiftBit(number & 31)) != 0;
    };
    const auto FollowObject = [&] { Call(ctx, base, cloth_follow_object, cloth); };

    // Pulls the two ends of a thread {+0 and +2 (2 bytes each) the points, +4 how long it should be} together, or pushes them apart: each
    // of them by half of what is wrong. Returns how much was wrong
    const auto Pull = [&](uint32_t thread, bool keepsFixed) {
        const uint32_t first = SignedShort(thread), second = SignedShort(thread + 2);
        const uint32_t from = Point(first), to = Point(second);
        const double wanted = Real(thread + 4);
        const double way[] = {Single(Real(to) - Real(from)), Single(Real(to + 4) - Real(from + 4)), Single(Real(to + 8) - Real(from + 8))};
        // (The order of adding decides about the last bit)
        const double x2 = way[0] * way[0], y2 = way[1] * way[1], z2 = way[2] * way[2];
        const double squared = keepsFixed ? Single(y2 + Single(z2 + Single(x2))) : Single(x2 + Single(z2 + Single(y2)));
        const double length = Single(std::sqrt(squared)), wrong = Single(length - wanted);
        const double part = Single(Single(wrong / (length > shortest ? length : shortest)) * half);
        // If the other end is fixed, this one goes the whole way
        if (!keepsFixed || !IsFixed(first))
            for (uint32_t i = 0; i < 3; ++i)
            {
                const double by = Single(way[i] * part), moved = Single(Real(from + i * 4) + by);
                StoreFloat(from + i * 4, keepsFixed && IsFixed(second) ? Single(moved + by) : moved);
            }
        if (!keepsFixed || !IsFixed(second))
            for (uint32_t i = 0; i < 3; ++i)
            {
                const double by = Single(way[i] * part), moved = Single(Real(to + i * 4) - by);
                StoreFloat(to + i * 4, keepsFixed && IsFixed(first) ? Single(moved - by) : moved);
            }
        return std::fabs(wrong);
    };

    // How often: the more, the stiffer the cloth is. The tag says a number, and more when it is moved strongly
    const double usualRounds = ToReal(SignedShort(definition + 54));
    const int32_t rounds = ppc::Fctiwz(Single(Real(data + 28) * Real(kFive) + usualRounds));
    const uint32_t wantedRounds = uint32_t(std::clamp(rounds, 1, int32_t(kMostRounds)));
    uint32_t done = 0, round = 0;
    do
    {
        FollowObject();
        // The threads that matter most: points that are fixed stay
        double worst = zero;
        for (uint32_t i = 0; int32_t(i) < Short(data + 5884); ++i)
            if (const double wrong = Pull(Load32(definition + 140) + SignedShort(data + 3462 + i * 2) * 8, true); wrong > worst)
                worst = wrong;
        // Then all threads; what is fixed is put back afterwards
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 136)); ++i)
            Pull(Load32(definition + 140) + i * 8, false);
        // It is torn apart: put it where the tag says, and this round doesn't count
        if (worst > two)
        {
            Call(ctx, base, cloth_begin_shape, cloth);
            --done;
        }
        if (round == kMostRounds)
            done = wantedRounds;  // enough in any case
        FollowObject();
        ++round;
        ++done;
    } while (int32_t(done) < int32_t(wantedRounds));
    return 0;
})

// Moves the points of a cloth by the wind and by its own speed.
//   In:  r3 the cloth
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82369CC0, cloth_apply_wind, {
    constexpr uint32_t kPointSize = 28, kIsFixed = 3420;
    const uint32_t cloth = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // The cloth {.., +4 its tag, .., +28 for how long nobody has seen it, +32 its points {where, +12 where it was a tick ago, +24
    // direction, in one number}, .., +3420 one bit for each point that is fixed}
    const uint32_t entry = TlsElement(ctx, tls::kCloth, cloth, 5892), definition = TagData(Load32(entry + 4)), points = entry + 32;
    const uint32_t scratch = frame.Address(16), windAt = frame.Address(48), normal = frame.Address(64), along = frame.Address(80);
    const auto Count = [&] { return int32_t(Load32(definition + 100)); };

    // How does the wind blow here? The definition says how much of it counts
    Call(ctx, base, wind_sample_for_cloth_and_leaves, points, scratch);
    const double age = Real(entry + 28), windShare = Real(definition + 64);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(scratch + i, Single(Real(scratch + i) * windShare));

    // It was not to be seen for a while: every point rests where it is
    if (!(age < Real(kOneAndHalf)))
    {
        for (int32_t i = 0; i < Count(); ++i)
            Copy(points + uint32_t(i) * kPointSize + 12, points + uint32_t(i) * kPointSize, 12);
        return ctx.r3.u32;
    }

    // Each point goes on as it did in the last tick, a little slower, and falls. "Moves" below holds what is added in each tick
    const double ownWeight = Real(definition + 56), slowness = Real(definition + 60);
    const double keepNow = Single(Real(kTwo) - slowness), keepOld = Single(Real(kOne) - slowness);
    const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    const double falls = Single(Single(Single(ownWeight * Real(kClothFalls)) / ticksPerSecond) * Real(kOne32nd));
    const double moves[3] = {Real(kZeroVector), Real(kZeroVectorY), falls};
    const uint32_t wind[3] = {Load32(scratch), Load32(scratch + 4), Load32(scratch + 8)};
    for (int32_t i = 0; i < Count(); ++i)
    {
        const uint32_t point = points + uint32_t(i) * kPointSize;
        if ((Load32(entry + kIsFixed + (uint32_t(i) >> 5) * 4) & ShiftBit(uint32_t(i) & 31)) != 0)
            continue;
        double next[3];
        for (uint32_t k = 0; k < 3; ++k)
        {
            Store32(windAt + k * 4, wind[k]);
            const double goesOn = Single(Single(Real(point + k * 4) * keepNow) - Single(Real(point + 12 + k * 4) * keepOld));
            next[k] = Single(moves[k] + goesOn);
        }
        // Wind that blows along the cloth only slips by: take that part away, as much as the definition says
        Call(ctx, base, packed_normal_unpack_normalize, point + 24, normal);
        Call(ctx, base, vector3d_project, windAt, normal, along, scratch);
        const double slips = Real(definition + 68);
        Copy(point + 12, point, 12);
        for (uint32_t k = 0; k < 3; ++k)
        {
            const double pushes = Single(Real(windAt + k * 4) - Single(Real(scratch + k * 4) * slips));
            StoreFloat(point + k * 4, Single(pushes + next[k]));
        }
    }
    return ctx.r3.u32;
})

// Someone wants to leap at an enemy with a sword: is there a wall in between? Looks at up to three heights of the body.
//   In:  r3 attacker: the one who strikes
//        r4 the enemy
//   Out: r3 = 1 if there is a free way (or it isn't checked), else 0
// (name unconfirmed)
H3_REPLACE_INT(8236F0D0, biped_lunge_way_is_free, {
    const uint32_t attacker = ctx.r3.u32, enemy = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    constexpr uint32_t kBiped = 1, kHasSimpleShape = 1;
    // Only when a player strikes at a character
    if (Load32(Data(ctx, attacker) + 380) == kNone || (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, enemy) + 3))) & kBiped) == 0)
        return 1;
    const uint32_t data = Data(ctx, enemy);
    const uint32_t place = frame.Address(0), height = frame.Address(12), eye = frame.Address(16), width = frame.Address(32), way = frame.Address(40);
    const uint32_t found = frame.Address(64);
    // Three heights of the body, from the lowest one. Mark 0 in the tag's part for the body in physics (+908): one test is enough, at the
    // enemy's own place
    uint32_t heights = 3;
    double length = 0;
    if ((Load32(TagData(Load32(data)) + 908) & kHasSimpleShape) == 0)
    {
        Call(ctx, base, biped_get_melee_pill, enemy, place, height, width);
        length = Real(height);
    }
    else
    {
        Copy(place, data + 32, 12);
        heights = 1;
    }
    Call(ctx, base, unit_get_eye_place, attacker, eye);
    const double x = Real(place), y = Real(place + 4);
    double z = Real(place + 8);
    for (uint32_t which = 0; which < heights; ++which)
    {
        StoreFloat(way, Single(x - Real(eye)));
        StoreFloat(way + 4, Single(y - Real(eye + 4)));
        StoreFloat(way + 8, Single(z - Real(eye + 8)));
        // Is a wall there?
        Store16(found + 32, kNone);
        const h3::native::Whole test{Load64(kLungeTest)};
        if (!True(Call(ctx, base, collision_test_vector, test, 0u, eye, way, attacker, enemy, kNone, found)))
            return 1;
        if (heights > 1)
        {
            const uint32_t steps = heights - 1;
            Store64(frame.Address(32), steps);
            z = Single(Single(length / ToReal(steps)) + z);
        }
    }
    return 0;
})

// Turns a big walking vehicle, such as the Scarab, towards where its driver wants to go.
//   In:  r3 state: the state of the vehicle's steering
//        r4 the vehicle
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823743C0, walker_update_steering, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t settings = Load32(TagData(Load32(Data(ctx, vehicle))) + 860);
    // Which way does it stand?
    const uint32_t matrixFromFeet = Call(ctx, base, mantis_get_matrix_from_feet, settings + 52, vehicle, Signed8(Load8(state + 40)),
        frame.Address(64));
    if (!True(matrixFromFeet))
        Call(ctx, base, object_get_world_matrix, vehicle, frame.Address(64));
    // Which way does the driver want?
    Call(ctx, base, vehicle_turn_wish, state, vehicle, frame.Address(48));
    const double wishY = Real(frame.Address(52));
    const double wishX = Real(frame.Address(48));
    Store32(frame.Address(36), state + 32);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(44), state + 36);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), settings + 36);
    ctx.f1.f64 = wishX;
    ctx.f2.f64 = wishY;
    // Not faster than it can
    const uint32_t last = Call(ctx, base, vehicle_steer_towards, vehicle, frame.Address(68), frame.Address(92), 0u, 0u, settings, 0u,
        settings + 20);
    const double turn = ctx.f1.f64;
    StoreFloat(state + 28, turn);
    const double step = Real(settings + 64);
    if (!(step > Real(kThousandth)))
        return last;
    const double zero = Real(kZero);
    uint32_t direction = 0;
    if (turn != zero)
    {
        direction = !(turn < zero) ? 1u : kNone;
    }
    // Only whole steps of the legs
    ctx.f1.f64 = std::fabs(turn);
    ctx.f2.f64 = step;
    Call(ctx, base, game_fmod);
    const double rest = ctx.f1.f64;
    const double limit = Real(settings + 16);
    Store64(frame.Address(48), uint64_t(int64_t(int32_t(direction))));
    ctx.f1.f64 = -(Single(Single(rest) * ToReal(direction) - turn));
    ctx.f2.f64 = limit;
    ctx.f3.f64 = Real(TlsSlot(ctx, kGameTime) + 8);
    // Go there little by little
    return Call(ctx, base, value_step_toward_target, state + 24, settings + 8);
})

// One tick for a big walking vehicle, such as the Scarab: which feet stand on the ground, where the others go, and how the body moves
// with them.
//   In:  r3 state: the state of the vehicle's legs
//        r4 the vehicle
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(82374528, walker_step, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 304);
    const uint32_t matrix = frame.Address(80), stepAt = frame.Address(56), liftAt = frame.Address(40);
    // The tag's settings for such vehicles ("mantis" in the game's own words): {.., +52 the legs, +108 how many feet must stand, +112 how long
    // they push after that (seconds), +120 and +124 the most and the share forward, +128 and +132 to the side, +136 and +140 for turning}
    const uint32_t data = Data(ctx, vehicle), settings = Load32(TagData(Load32(data)) + 860), legs = settings + 52;
    // The body in physics, and the part of it that counts as the middle
    const uint32_t body = Load32(Load32(kPhysicsObjects) + 68) + (Load32(data + 160) & 0xFFFF) * 144;
    const int32_t mainPart = Byte(body + 12);
    const uint32_t part = mainPart < 0 || mainPart >= int32_t(Load32(body + 36)) ? kNone : uint32_t(mainPart);
    if (Real(data + 684) != 0.0)
        Call(ctx, base, object_set_fixed_in_physics, vehicle, 0u);  // it moves: physics takes over
    // Which foot is lifted, and how far is the step?
    Call(ctx, base, walker_plan_step, state, vehicle, frame.Address(4), stepAt, liftAt, frame.Address(0));
    // Which of the two sides makes a step? The other one stands
    const auto Side = [&] { return Signed8(Load8(state + 40)); };
    const uint32_t isPlaced = Call(ctx, base, mantis_get_matrix_from_feet, legs, vehicle, Side(), matrix);
    if (!True(isPlaced))
        return isPlaced;
    // The direction upwards of the body
    const uint32_t otherSide = Side() == 0 ? 1 : 0;
    Copy(state + 4, matrix + 28, 12);
    // Half the step for the side that stands. The other one goes half a step forward and up, or half a step back
    const bool isLifting = Load8(frame.Address(0)) != 0;
    const double turn = Real(frame.Address(4)), share = isLifting ? 0.5 : -0.5;
    const double stepX = Real(stepAt), stepY = Real(stepAt + 4), stepZ = Real(stepAt + 8);
    const uint32_t otherFeet = frame.Address(8), feet = frame.Address(4);
    Store32(otherFeet, Call(ctx, base, mantis_find_feet_on_ground, legs, vehicle, otherSide));
    const uint32_t itsFeet = Call(ctx, base, mantis_find_feet_on_ground, legs, vehicle, Side());
    const double liftX = Real(liftAt), liftY = Real(liftAt + 4), liftZ = Real(liftAt + 8);
    StoreFloat(stepAt, Single(liftX + Single(stepX * 0.5)));
    StoreFloat(stepAt + 4, Single(liftY + Single(stepY * 0.5)));
    StoreFloat(stepAt + 8, Single(liftZ + Single(stepZ * 0.5)));
    StoreFloat(liftAt, Single(liftX + Single(stepX * share)));
    StoreFloat(liftAt + 4, Single(liftY + Single(stepY * share)));
    StoreFloat(liftAt + 8, Single(liftZ + (isLifting ? Single(stepZ * share) : 0.0)));
    Store32(feet, itsFeet);
    // Turn the legs
    ctx.f1.f64 = Single(turn * 0.5);
    Call(ctx, base, walker_turn_legs, legs, matrix + 4, vehicle, otherSide, Side(), otherFeet, stepAt);
    ctx.f1.f64 = Single(turn * -0.5);
    Call(ctx, base, walker_turn_legs, legs, matrix + 4, vehicle, Side(), Side(), feet, liftAt);
    // If enough feet stand, the legs may push for a certain time. Otherwise only until the time is over that they still have
    const uint32_t standing = Call(ctx, base, bit_count, Load32(feet));
    uint32_t ticksLeft = 0;
    if (standing >= SignedShort(settings + 108))
    {
        const double seconds = Real(settings + 112);
        const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(ticksPerSecond))));
        Store32(frame.Address(4), ToWhole(Single(ToReal(ticksPerSecond) * seconds + 0.5)));
        ticksLeft = Load32(frame.Address(4));
    }
    else
        ticksLeft = uint32_t(std::max(Byte(state + 41) - 1, 0));
    Store8(state + 41, ticksLeft);
    if (part == kNone || int8_t(ticksLeft) <= 0)
        return standing;
    // How the body moves now, seen from the walker
    const uint32_t speed = frame.Address(40), turning = frame.Address(56), push = frame.Address(8), turnPush = frame.Address(24);
    Call(ctx, base, physics_body_part_get_velocity, body, part, speed);
    Call(ctx, base, physics_body_part_get_angular_velocity, body, part, turning);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, speed, push);
    Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, turning, turnPush);
    // How fast it moves is compared with how fast it should be: +32 forward, +36 to the side, +28 turning. What is missing becomes a push, but
    // not more than allowed
    const double secondsPerTick = Real(TlsSlot(ctx, kGameTime) + 8), ticksPerSecond = Single(1.0 / secondsPerTick);
    const auto Missing = [&](uint32_t now, double wanted, uint32_t share, uint32_t mostAt)
    {
        const double missing = Single(Single(Real(share) * wanted) - Real(now)), value = Single(ticksPerSecond * missing), most = Real(mostAt);
        const double atLeast = value > -most ? value : -most;
        return atLeast < most ? atLeast : most;
    };
    StoreFloat(push, Missing(push, Real(state + 32), settings + 124, settings + 120));
    StoreFloat(push + 4, Missing(push + 4, Real(state + 36), settings + 132, settings + 128));
    StoreFloat(push + 8, 0.0);
    // Turning should only be around the upright axis: the other two directions are braked to 0
    const double wantedTurn = Real(state + 28), noTurn = Single(wantedTurn * 0.0), turnShare = Real(settings + 140);
    for (uint32_t i = 0; i < 12; i += 4)
    {
        const double wanted = i == 8 ? wantedTurn : noTurn;
        StoreFloat(turnPush + i, Single(Single(Single(wanted - Real(turnPush + i)) * ticksPerSecond) * turnShare));
    }
    ctx.f1.f64 = Real(settings + 136);
    Call(ctx, base, vector3d_clamp_length, turnPush);
    // Back to the directions of the level, and add one tick of it to the present speed
    Call(ctx, base, matrix4x3_transform_vector, matrix, push, push);
    Call(ctx, base, matrix4x3_transform_vector, matrix, turnPush, turnPush);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speed + i, Single(Real(push + i) * secondsPerTick + Real(speed + i)));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(turning + i, Single(Real(turnPush + i) * secondsPerTick + Real(turning + i)));
    // Push the body
    Call(ctx, base, body_part_set_speed, body, part, speed);
    return Call(ctx, base, body_part_push, body, part, turning);
})

// A big walking vehicle: works out how far through its step it is, how much it turns and moves, and how high a foot is lifted.
//   In:  r3 state: the state of the vehicle's legs
//        r4 the vehicle
//        r5 turn: gets how much it turns
//        r6 move: gets how far it moves
//        r7 lift: gets how far a foot is lifted
//        r8 isLifting: gets 1 while a foot goes up
// (name unconfirmed)
H3_REPLACE_INT(82374A88, walker_plan_step, {
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, turn = ctx.r5.u32, move = ctx.r6.u32, lift = ctx.r7.u32, isLifting = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, vehicle);
    const uint32_t settings = Load32(TagData(Load32(data)) + 860);
    const double zero = Real(kZero);
    const uint32_t stands = (Load32(data + 392) & 1) != 0 || Real(data + 684) == zero ? 1u : 0u;
    Store8(isLifting, 0);

    // A step has three parts: the foot goes up, swings forward, and comes down. Their lengths are written in seconds; count them in ticks
    const double raiseSeconds = Real(settings + 144);
    const double swingSeconds = Real(settings + 152);
    const double lowerSeconds = Real(settings + 156);
    const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
    const double half = Real(kHalf);
    const auto toTicks = [&](double seconds) { return ToWhole(Single(seconds * ticksPerSecond + half)); };
    const uint32_t raiseTicks = toTicks(raiseSeconds);
    const uint32_t swingTicks = toTicks(swingSeconds);
    const uint32_t lowerTicks = toTicks(lowerSeconds);
    // At the beginning of the first part, and at the end of the last one, the foot stays on the ground for a while
    const uint32_t waitTicks = toTicks(Single(Real(settings + 148) * raiseSeconds));
    const uint32_t landedTicks = toTicks(Single(Real(settings + 160) * lowerSeconds));

    // Does the driver want to go?
    const uint32_t wantsToGo = Call(ctx, base, walker_find_move, state, vehicle, turn, move);
    Store32(lift, Load32(kZeroVector));
    Store32(lift + 4, Load32(kZeroVectorY));
    Store32(lift + 8, Load32(kZeroVectorZ));

    // The step begins (state + 44: at which tick)
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    if (True(stands))
    {
        const uint32_t begin = Load32(state + 44);
        const uint32_t ticksSince = now - begin;
        if (begin == kNone)
            Store32(state + 44, now);
        // While the vehicle stands, the step waits at the end of its first part
        else if (ticksSince == raiseTicks)
            Store32(state + 44, begin + 1);
        // This step is over: the next one begins
        else if (int32_t(ticksSince) > int32_t(raiseTicks) && int32_t(ticksSince) > int32_t(lowerTicks + swingTicks + raiseTicks))
            Store32(state + 44, now);
    }
    const uint32_t beginNow = Load32(state + 44);
    if (beginNow == kNone)
        return wantsToGo;

    // How high is the foot at this moment? (up: how high it is lifted; down: how deep it is pushed into the ground when it comes down)
    const double up = Real(settings + 164);
    const double down = Real(settings + 168);
    const double tick = ToReal(now - beginNow);
    const auto asReal = [](uint32_t ticks) { return ToReal(ticks); };
    const uint32_t swingEnd = raiseTicks + swingTicks;
    if (!(tick < zero) && !(tick > asReal(raiseTicks)))
    {
        // The first part: it goes up, after the wait
        if (!(tick > asReal(waitTicks)))
            return wantsToGo;
        const double height = Single(Single(Single(tick - asReal(waitTicks)) / asReal(raiseTicks - waitTicks)) * up);
        StoreFloat(lift, Single(height * zero));
        StoreFloat(lift + 4, Single(height * zero));
        StoreFloat(lift + 8, height);
    }
    else if (!(tick < asReal(raiseTicks)) && !(tick > asReal(swingEnd - 1)))
    {
        // The second part: from the highest place to the lowest one
        const double way = Single(Single(Single(tick - asReal(raiseTicks)) / asReal(swingTicks)) * Single(down + up));
        const double side = Single(Single(way * zero) + Single(up * zero));
        StoreFloat(lift, side);
        StoreFloat(lift + 4, side);
        StoreFloat(lift + 8, -Single(way - up));
    }
    else if (!(tick < asReal(swingEnd)) && !(tick > asReal(swingEnd + lowerTicks - 1)))
    {
        // The third part: from the lowest place back to the ground, where it stays until the step ends
        const uint32_t pushTicks = lowerTicks - landedTicks;
        if (tick > asReal(swingEnd + pushTicks - 1))
            return wantsToGo;
        const double depth = Single(Single(Real(kOne) - Single(Single(tick - asReal(swingEnd)) / asReal(pushTicks))) * down);
        StoreFloat(lift, Single(depth * zero));
        StoreFloat(lift + 4, Single(depth * zero));
        StoreFloat(lift + 8, -depth);
    }
    return wantsToGo;
})

// A unit begins to hold on to something that it climbs: asks for the state that belongs to it.
//   In:  r3 the unit
//        r4 action: what is wanted
//   Out: r3 = 1 if it worked, else 0
H3_REPLACE_INT(82379B10, action_climb_attach_begin, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint64_t where = Load64(action + 16);
    const uint32_t mark = Load8(action + 24);
    Store64(frame.Address(24), where);
    Store8(frame.Address(32), mark);
    Store8(frame.Address(1), 0);
    // The question {(byte) 1, +4 the task: 15 is "perch attach", +8 the action: 22 is "climb attach", +12 what is wanted ..}
    Store32(frame.Address(8), actions::kClimbAttach);
    // The rest is copied from the wish
    Store32(frame.Address(12), Load32(action + 4));
    Store32(frame.Address(4), motor_tasks::kBipedPerchAttach);
    Store32(frame.Address(16), Load32(action + 8));
    Store8(frame.Address(0), 1);
    Store32(frame.Address(20), Load32(action + 12));
    // Its present state decides whether that is possible now
    const uint32_t wasAccepted = Call(ctx, base, motor_submit_task, unit, frame.Address(0));
    return (wasAccepted != 0 ? 1u : 0u);
})

// A character begins to strike. The animation depends on what it is doing and on the kind of blow.
//   In:  r3 the unit
//        r4 action: what is wanted {whom, +4 (2 bytes) the kind of blow, +6 (byte) 1 if there is a goal, +8 the goal, 8 bytes}
//   Out: r3 = 1 if it worked, else 0
// (name unconfirmed)
H3_REPLACE_INT(82379E68, action_melee_ai_begin, {
    constexpr uint32_t kMeleeAirborne = 70;  // "melee_airborne"
    // The kinds of blows from 0 on
    constexpr uint32_t kBlows[] = {names::kMelee, names::kMeleeBack, names::kMeleeOffHand, names::kMeleeTackle, names::kMeleeLeft,
        names::kMeleeRight};
    const uint32_t unit = ctx.r3.u32, action = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Something else keeps it busy, or it can't do anything now (bit 0 of +372)
    if (True(Call(ctx, base, unit_has_active_stimulus, unit)))
        return 0;
    const uint32_t data = Data(ctx, unit);
    if ((Load8(data + 372) & 1) != 0)
        return 0;

    // What does it do at this moment? The place of its animations is noted at +336; bit 6 says that one is chosen
    const uint32_t definition = TagData(Load32(data)), animations = data + SignedShort(data + 336);
    const uint32_t state = (Load16(animations + 128) & 0x40) != 0 ? Load32(animations + 144) : kNone;
    const bool isInAir = True(Call(ctx, base, unit_state_ask_at_28, unit)) || state == names::kAirborne;
    uint32_t animation;
    if ((Load32(definition + 248) & 0x100) == 0)
    {
        if (state == names::kLeapAirborne)
            animation = names::kLeapMelee;  // the leap ends with the blow
        else if (isInAir)
            animation = kMeleeAirborne;
        else
        {
            const uint32_t kind = SignedShort(action + 4);
            animation = kind < std::size(kBlows) ? kBlows[kind] : kNone;
        }
    }
    else
        animation = names::kLandingDead;  // this sort of character has nothing else

    // Ask for the task: {(byte) 1, +1 (byte) 0, +4 which task, +8 whom, +12 the animation, +16 the goal, +24 (byte) whether there is one, +25
    // (byte) 1}
    const uint32_t task = frame.Address(0), hasGoal = Load8(action + 6) != 0 ? 1 : 0;
    Store8(task + 1, 0);
    Store32(task + 12, animation);
    Store32(task + 8, Load32(action));
    Store32(task + 4, motor_tasks::kMelee);
    if (hasGoal != 0)
        Copy(task + 16, action + 8, 8);
    Store8(task + 24, hasGoal);
    Store8(task + 25, 1);
    Store8(task, 1);
    return Call(ctx, base, motor_submit_task, unit, task) != 0 ? 1 : 0;
})

// A player strikes: at the right moment of the animation the blow really hits. For blows with a sword it is also seen whether two swords
// meet.
//   In:  r3 the unit
//   Out: r3 = 1 while it goes on, else 0
// (name unconfirmed)
H3_REPLACE_INT(8237ACB0, action_melee_player_update, {
    const uint32_t unit = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kDash = 604, kDashInAir = 605;  // animations of a blow with a run-up
    constexpr uint32_t kSwordFight = 6, kStrikesBack = 4;
    const uint32_t data = Data(ctx, unit), action = data + SignedShort(data + 362), animation = Load32(action + 60);
    if (animation == kNone)
    {
        Store32(action + 60, kNone);
        return 0;
    }
    // Is this the moment of the hit? Then hurt what is in front
    const int32_t hitTick = std::min(Byte(action + 67), 5);
    if (Byte(action + 66) == hitTick && Load8(action + 70) == 0)
    {
        const uint32_t rest = uint32_t(std::max(Byte(action + 69) - hitTick, 0));
        if (Load8(action + 71) == 0)
        {
            ctx.f1.f64 = Single(Single(double(Load8(action + 65))) * Real(kOne255th));
            Call(ctx, base, unit_melee, unit, animation, Signed8(Load8(action + 64)));
        }
        // How long it takes until the next one
        Call(ctx, base, player_set_least_wait, unit, rest);
        Store8(action + 70, 1);
    }
    // With a sword it is over early if the enemy strikes back at the same time: the shorter time of both counts
    bool isOver = false;
    if (const uint32_t now = Load32(action + 60); now == kDash || now == kDashInAir)
    {
        const auto IsInFight = [&](uint32_t who) { return Load8(who + 1218) == kSwordFight; };
        const auto TicksOf = [&](uint32_t who) { return (Load32(who + 1224) & kStrikesBack) != 0 ? int32_t(Load32(who + 1312)) : 30; };
        const uint32_t own = Data(ctx, unit);
        isOver = !IsInFight(own);
        if (!isOver)
        {
            const uint32_t enemy = Load32(own + 1232);
            int32_t ticks = TicksOf(own);
            if (enemy != kNone && Load8(ObjectEntry(ctx, enemy) + 3) == 0)
            {
                const uint32_t other = Data(ctx, enemy);
                if (IsInFight(other) && Load32(other + 1232) == unit)
                    ticks = std::min(ticks, TicksOf(other));
            }
            const double ticksPerSecond = ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4));
            isOver = ticks < 0 || ticks <= int32_t(ToWhole(Single(ticksPerSecond * Real(kTwoTicks) + 0.5)));
        }
    }
    const int32_t nextTick = int8_t(Load8(action + 66) + 1), length = Byte(action + 69);
    Store8(action + 66, uint32_t(nextTick));
    if (nextTick < length && !isOver)
        return 1;
    // The next strike of the row
    const uint32_t goesOn = Call(ctx, base, unit_begin_melee, unit, 0u, kNone, 0u, Signed8(Load8(action + 64)));
    if (!True(goesOn))
        Store32(action + 60, kNone);
    return goesOn;
})
