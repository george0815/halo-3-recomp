// Medium-sized functions from many places: squads that notice somebody, AI characters that join a group, cameras, lights, sounds
// that fade, small physics tasks, and constants that are sent to the graphics chip.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/graphics_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_820847D0);
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209D590);
PPC_EXTERN_FUNC(sub_8209E7E0);
PPC_EXTERN_FUNC(sub_820A0D80);
PPC_EXTERN_FUNC(sub_820AAE70);  // datum_new
PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth
PPC_EXTERN_FUNC(sub_820AFAF0);  // prop_reference_get_visibility_record
PPC_EXTERN_FUNC(sub_820B7EB8);  // actor_get_destination_radius
PPC_EXTERN_FUNC(sub_820B7FD8);  // ai_point_distance_squared_to_position
PPC_EXTERN_FUNC(sub_820C1E48);
PPC_EXTERN_FUNC(sub_820C51D0);
PPC_EXTERN_FUNC(sub_820CC5B0);
PPC_EXTERN_FUNC(sub_820D4C50);  // ai_handle_get_actor
PPC_EXTERN_FUNC(sub_820D9470);
PPC_EXTERN_FUNC(sub_820EA4F8);  // function_evaluate
PPC_EXTERN_FUNC(sub_820EFBE8);
PPC_EXTERN_FUNC(sub_820F58A8);
PPC_EXTERN_FUNC(sub_820F8B88);  // sound_get_maximum_distance
PPC_EXTERN_FUNC(sub_820F9298);  // sound_get_minimum_distance
PPC_EXTERN_FUNC(sub_820FCF30);  // object_markers_get
PPC_EXTERN_FUNC(sub_82103258);
PPC_EXTERN_FUNC(sub_8211AB20);  // squad_actor_iterator_new
PPC_EXTERN_FUNC(sub_8211AB80);  // squad_actor_iterator_next
PPC_EXTERN_FUNC(sub_8211EAC8);  // destination_initialize
PPC_EXTERN_FUNC(sub_82128430);
PPC_EXTERN_FUNC(sub_8212BC50);  // hud_intro_scale_get
PPC_EXTERN_FUNC(sub_82145ED8);
PPC_EXTERN_FUNC(sub_82147430);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_821479C0);
PPC_EXTERN_FUNC(sub_82148950);
PPC_EXTERN_FUNC(sub_82148C88);
PPC_EXTERN_FUNC(sub_8214BCF0);  // effect_inputs_update
PPC_EXTERN_FUNC(sub_8214C310);
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214C918);
PPC_EXTERN_FUNC(sub_8214D5B0);
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82152328);
PPC_EXTERN_FUNC(sub_82153D28);  // render_state_push
PPC_EXTERN_FUNC(sub_82159F78);
PPC_EXTERN_FUNC(sub_8215FEB8);
PPC_EXTERN_FUNC(sub_821638F8);
PPC_EXTERN_FUNC(sub_821677A0);  // bitmap_get_image_texture
PPC_EXTERN_FUNC(sub_82167948);
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168618);
PPC_EXTERN_FUNC(sub_821689E8);  // device_set_depth_test_enable
PPC_EXTERN_FUNC(sub_82168A20);  // device_set_stencil_enable
PPC_EXTERN_FUNC(sub_82168A58);  // device_set_slope_scaled_depth_bias
PPC_EXTERN_FUNC(sub_82168B00);  // device_set_depth_bias
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_82168D98);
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
PPC_EXTERN_FUNC(sub_82170020);  // render_globals_reset
PPC_EXTERN_FUNC(sub_82170880);
PPC_EXTERN_FUNC(sub_821713F0);
PPC_EXTERN_FUNC(sub_82172E70);  // render_state_pop
PPC_EXTERN_FUNC(sub_82176110);
PPC_EXTERN_FUNC(sub_82177748);
PPC_EXTERN_FUNC(sub_821798D0);
PPC_EXTERN_FUNC(sub_8217A6C0);
PPC_EXTERN_FUNC(sub_8217F810);
PPC_EXTERN_FUNC(sub_8217FE30);
PPC_EXTERN_FUNC(sub_82183938);
PPC_EXTERN_FUNC(sub_82185FF0);  // bitmap_reference_get_image_texture
PPC_EXTERN_FUNC(sub_821929C0);
PPC_EXTERN_FUNC(sub_82192F30);  // packed_counts_get
PPC_EXTERN_FUNC(sub_82192F58);
PPC_EXTERN_FUNC(sub_82195780);
PPC_EXTERN_FUNC(sub_82195E88);
PPC_EXTERN_FUNC(sub_821A35D0);
PPC_EXTERN_FUNC(sub_821BC038);
PPC_EXTERN_FUNC(sub_821DCD40);
PPC_EXTERN_FUNC(sub_821E5040);  // critical_section_scope_enter
PPC_EXTERN_FUNC(sub_821F1FA8);
PPC_EXTERN_FUNC(sub_821F2C60);  // font_letter_is_valid
PPC_EXTERN_FUNC(sub_821FA140);
PPC_EXTERN_FUNC(sub_822058B8);
PPC_EXTERN_FUNC(sub_8221D948);
PPC_EXTERN_FUNC(sub_8223DCF8);
PPC_EXTERN_FUNC(sub_8223DFF8);  // sound_permutation_get_duration
PPC_EXTERN_FUNC(sub_82242710);  // object_get_havok_proxy
PPC_EXTERN_FUNC(sub_82250ED0);
PPC_EXTERN_FUNC(sub_82255000);
PPC_EXTERN_FUNC(sub_8225A988);
PPC_EXTERN_FUNC(sub_822AE850);  // physics_pair_release
PPC_EXTERN_FUNC(sub_822B7830);  // beam_property_evaluate
PPC_EXTERN_FUNC(sub_8231AE90);
PPC_EXTERN_FUNC(sub_8231BB18);
PPC_EXTERN_FUNC(sub_8231CB70);
PPC_EXTERN_FUNC(sub_8232A728);
PPC_EXTERN_FUNC(sub_8234ACB0);  // weapon_has_ammo
PPC_EXTERN_FUNC(sub_8234B158);  // weapon_can_be_dual_wielded
PPC_EXTERN_FUNC(sub_823512D0);  // weapon_battery_is_empty
PPC_EXTERN_FUNC(sub_8235CE28);
PPC_EXTERN_FUNC(sub_8235CE88);
PPC_EXTERN_FUNC(sub_8245BF50);
PPC_EXTERN_FUNC(sub_82469D60);  // mesh_part_set_shader
PPC_EXTERN_FUNC(sub_824FB860);
PPC_EXTERN_FUNC(sub_824FBD30);
PPC_EXTERN_FUNC(sub_824FBE40);
PPC_EXTERN_FUNC(sub_824FCD58);
PPC_EXTERN_FUNC(sub_825006F0);  // actor_set_active
PPC_EXTERN_FUNC(sub_82504C30);  // actor_set_flag_2616_bit_11
PPC_EXTERN_FUNC(sub_825061D8);  // ai_reference_iterator_new
PPC_EXTERN_FUNC(sub_825063C0);  // squad_iterator_next_filtered
PPC_EXTERN_FUNC(sub_825157B0);  // actor_path_direction_update
PPC_EXTERN_FUNC(sub_82515A18);  // actor_path_check_end
PPC_EXTERN_FUNC(sub_82519920);
PPC_EXTERN_FUNC(sub_8251ACF0);
PPC_EXTERN_FUNC(sub_8251AE28);  // actor_forget_target_slot
PPC_EXTERN_FUNC(sub_8251B658);
PPC_EXTERN_FUNC(sub_82521488);
PPC_EXTERN_FUNC(sub_82522430);
PPC_EXTERN_FUNC(sub_8252A068);  // surface_matrix_get
PPC_EXTERN_FUNC(sub_82539020);
PPC_EXTERN_FUNC(sub_8254AFF0);
PPC_EXTERN_FUNC(sub_82557F90);
PPC_EXTERN_FUNC(sub_82564ED8);
PPC_EXTERN_FUNC(sub_8257B688);
PPC_EXTERN_FUNC(sub_8257B8E0);
PPC_EXTERN_FUNC(sub_8257BB58);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825A5420);
PPC_EXTERN_FUNC(sub_825A6730);
PPC_EXTERN_FUNC(sub_825A9928);
PPC_EXTERN_FUNC(sub_825AA6B8);
PPC_EXTERN_FUNC(sub_825AA9D0);
PPC_EXTERN_FUNC(sub_82649B90);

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
    using h3::native::GuestFunction;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;

    constexpr uint32_t kSquads = 132;                // thread slot: the table of all squads (176 bytes each)
    constexpr uint32_t kCommandScripts = 148;        // thread slot: the scripts that tell AI characters what to do (392 bytes each)
    constexpr uint32_t kGlobalLevel = 0x827CFF08;    // the address of the level's own data
    constexpr uint32_t kPlayedSounds = 0x827D1F0C;   // the address of the table of all sounds that are played (192 bytes each)
    constexpr uint32_t kSoundChannels = 0x827E3654;  // the address of the table of what plays them (20 bytes each)
    constexpr uint32_t kBodies = 0x828C425C;         // the address of the table of everything that has physics (144 bytes each)
    constexpr uint32_t kBlendKind = 0x8281DAB8;      // the way colors are mixed at the moment; 0 = not at all

    // An entry in the table of everything that has physics
    uint32_t BodyEntry(uint32_t handle) { return Load32(Load32(kBodies) + 68) + (handle & 0xFFFF) * 144; }

    // Shifts a whole register to the left as the console does: by 64 or more, nothing is left
    uint64_t ShiftLeft64(uint64_t value, uint32_t by) { return by > 63 ? 0 : value << by; }
}

// Wakes a squad's characters up, once: notes whether that has worked, and tells the objective of the level that the squad belongs to.
//   In:  r3 the squad
//   Out: r3 1 if somebody is awake (or this was already worked out)
// (name unconfirmed)
H3_REPLACE_INT(8254D740, squad_wake_up, {
    const uint32_t handle = ctx.r3.u32, squad = TlsElement(ctx, kSquads, handle, 176);
    // Bit 0x80: somebody is awake. It stays until something clears it
    if ((Load16(squad + 2) & 0x80) == 0)
    {
        Store16(squad + 2, Load16(squad + 2) | 0x80);
        // Go through its members, and wake those that aren't awake (+9)
        GuestFrame frame(ctx, base, 48);
        const uint32_t search = frame.Address(0);  // +4 is the character that was found
        Call(ctx, base, sub_8211AB20, search, handle, 0u);
        bool awake = false;
        while (const uint32_t actor = Call(ctx, base, sub_8211AB80, search))
            if (Load8(actor + 9) != 0 || True(Call(ctx, base, sub_825006F0, Load32(search + 4), 1u)))
                awake = true;
        if (awake)
            Store32(squad + 124, Load32(TlsSlot(ctx, kGameTime) + 12));  // when that was
        else
            Store16(squad + 2, Load16(squad + 2) & ~0x80u);
        // The squad's objective has to look again at who does what
        const int32_t objective = Short(squad + 96);
        if (objective >= 0 && objective < int32_t(Load32(Load32(kGlobalLevel) + 1820)))
            Store8(Load32(TlsSlot(ctx, 368) + 68) + uint32_t(objective) * 10 + 8, 1);
    }
    return uint32_t(Load16(squad + 2) >> 7 & 1);
})

// Ends the drawing of a picture: gives the finished picture to the screen, or only waits until the chip has done its work.
//   Out: r3 1
// (name unconfirmed)
H3_REPLACE_INT(82192880, picture_finish, {
    constexpr uint32_t kShowIt = 0x828C4710, kCounting = 0x8273A25C, kCounts = 0x828C46C0, kFinished = 0x828C46BE;
    GuestFrame frame(ctx, base, 48);
    // If the chip is counting how much it draws: end that, and read the two numbers
    auto endCounting = [&](uint32_t place) {
        if (Load32(kCounting) == 0)
            return;
        Store32(kCounts, 0);
        Store32(kCounts + 4, 0);
        Call(ctx, base, sub_8214C310, Load32(kDevice), 0u, 0u, 0u);
        Store32(kCounting, 0);
        Call(ctx, base, sub_82192F30, Load32(kDevice), place, kCounts, kCounts + 4);
    };
    // Copy it out of the chip, and show it
    if (Load8(kShowIt) != 0)
    {
        const uint32_t picture = Load32(Call(ctx, base, sub_8214C918, 0x82832AD8u, 1u) + 4);
        Call(ctx, base, sub_821929C0, Load32(kDevice));
        Call(ctx, base, sub_82177748, surfaces::kDisplay, surfaces::kNone, 0u, 0u, 0u);
        endCounting(frame.Address(0));
        Call(ctx, base, sub_82192F58, Load32(kDevice), picture, 0u);
    }
    else
    {
        endCounting(frame.Address(4));
        Call(ctx, base, sub_825A9928, Load32(kDevice));
    }
    // Say that this picture is done
    Store8(kFinished, 1);
    Call(ctx, base, sub_82195780);
    return 1;
})

// Tells where a sound comes from and how far it can be heard.
//   In:  r3 what plays it; r4 where to put it: {+0 bits, +3 kind, +4 a number, .., +60 near distance, +64 far distance}
// (name unconfirmed)
H3_REPLACE_INT(821FA7D8, sound_channel_get_place, {
    const uint32_t out = ctx.r4.u32, channel = Load32(Load32(kSoundChannels) + 68) + (ctx.r3.u32 & 0xFFFF) * 20;
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t kind = uint32_t(Byte(channel + 3));
    if (kind == 0)
    {
        // It has no place: only how loud it is
        Store8(out + 3, 0);
        StoreFloat(out + 4, Real(channel + 12));
        Store32(out + 8, 0);
        return result;
    }
    // It hangs on an object: another function finds out where that is
    if (kind != 1)
        return Call(ctx, base, sub_82128430, Load32(channel + 12), out);
    // One of the played sounds: copy its place
    const uint32_t sound = Element(Load32(kPlayedSounds), Load32(channel + 12), 192), place = sound + 24;
    if (out == place)
        return result;
    result = Call(ctx, base, sub_8258E090, out, place, 76u);
    uint32_t bits = Load16(out);
    // Without this bit nobody needs the distances
    if ((bits & 0x100) == 0)
        return result;
    // Bits 4 and 8: it has distances of its own. Otherwise the kind of sound tells them
    if ((Load16(place) & 4) != 0)
        ctx.f1.f64 = Real(place + 60);
    else
        result = Call(ctx, base, sub_820F9298, Load32(sound + 12));
    StoreFloat(out + 60, ctx.f1.f64);
    bits |= 4;
    Store16(out, bits);
    if ((Load16(place) & 8) != 0)
        ctx.f1.f64 = Real(place + 64);
    else
        result = Call(ctx, base, sub_820F8B88, Load32(sound + 12));
    StoreFloat(out + 64, ctx.f1.f64);
    Store16(out, bits | 0x208);
    return result;
})

// The box around an object, and which kind of thing it is for the physics.
//   In:  r3 the object; r4 where to put the box: {from x, to x, from y, to y, from z, to z}
//   Out: r3 the kind
// (name unconfirmed)
H3_REPLACE_INT(8225AC50, object_get_box, {
    const uint32_t object = ctx.r3.u32, box = ctx.r4.u32, handle = Load32(Data(ctx, object) + 160);
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t hasBox = 0, kind = 3, which = 0;
    bool known = false;
    // Its body in the physics knows both
    if (handle != kNone)
    {
        const uint32_t body = BodyEntry(handle);
        hasBox = Call(ctx, base, sub_82255000, body, box);
        which = uint32_t(Byte(body + 14));
        if (int32_t(Load32(body + 36)) > 0)
        {
            known = true;
            kind = Load32(Load32(Load32(body + 32) + 64) + 44) & 31;
        }
    }
    // No body, or one without parts: the type of object says which kind it would be
    if (!known)
        kind = Call(ctx, base, sub_8225A988, object, which);
    if (!True(hasBox))
    {
        // Without a body: a box around its sphere (+32 the middle, +44 the radius)
        const uint32_t data = Data(ctx, object);
        const double radius = Real(data + 44), x = Real(data + 32), y = Real(data + 36), z = Real(data + 40);
        StoreFloat(box + 4, Single(x + radius));
        StoreFloat(box, Single(x - radius));
        StoreFloat(box + 12, Single(y + radius));
        StoreFloat(box + 8, Single(y - radius));
        StoreFloat(box + 16, Single(z - radius));
        StoreFloat(box + 20, Single(z + radius));
    }
    return kind;
})

// Lets an AI character follow a command script: a script of the level that says step by step what it does.
//   In:  r3 the character; r4 which script; r5 the script that asked for this
//   Out: r3 the new entry, or NONE
// (name unconfirmed)
H3_REPLACE_INT(824FBB30, actor_begin_command_script, {
    const uint32_t handle = ctx.r3.u32, script = ctx.r4.u32, above = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, handle), running = Load32(0x82897E18);
    // The character's own script asks for this, and that can't be ended while it runs: mark all its scripts, and let the new one wait
    if (running != kNone && Call(ctx, base, sub_820D4C50, running) == handle)
    {
        for (uint32_t one = Load32(actor + 2688); one != kNone;)
        {
            const uint32_t entry = TlsElement(ctx, kCommandScripts, one, 392);
            one = Load32(entry + 16);
            Store8(entry + 21, 1);
        }
        return Call(ctx, base, sub_824FBD30, handle, script, above);
    }
    const uint32_t made = Call(ctx, base, sub_824FB860, handle, uint32_t(int32_t(int16_t(script))), above);
    if (made == kNone)
        return made;
    // End all scripts that it followed before
    while (Load32(actor + 2688) != kNone)
        Call(ctx, base, sub_824FBE40, handle, Load32(actor + 2688));
    Store32(actor + 2688, made);
    Store32(actor + 2692, made);
    Call(ctx, base, sub_824FCD58, handle, 7u, 0x824FCF80u, made);
    // And forget where it wanted to go: the script decides that now
    Store8(actor + 1836, 0);
    Store32(actor + 1892, kNone);
    Store16(actor + 1896, 0);
    Store16(actor + 2012, 0);
    Store16(actor + 2014, 0);
    Store16(actor + 1828, 0);
    Call(ctx, base, sub_8211EAC8, actor + 1724);
    return made;
})

// Of all characters of a group: whose weapon does the most here?
//   In:  r3 and r5 what is asked for; r4 the search (+48 the character that asks)
//        r6 where to put a number of the choice, r7 which way of it, r8 and r9 its two values
//   Out: r3 the character's object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82522DC8, group_choose_best_attacker, {
    const uint32_t asked = ctx.r3.u32, search = ctx.r4.u32, target = ctx.r5.u32;
    const uint32_t numberOut = ctx.r6.u32, wayOut = ctx.r7.u32, valueOut = ctx.r8.u32, weightOut = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t value = frame.Address(0), number = frame.Address(4);
    const double zero = Real(kZero);
    double best = zero, bestValue = zero, bestWeight = zero;
    uint32_t bestObject = kNone, bestWay = kNone, bestNumber = kNone;
    const uint32_t asking = Load32(search + 48);
    if (asking != 0 && Load32(asking + 108) != kNone)
    {
        // +112 leads from one member to the next
        uint32_t next = Load32(TlsElement(ctx, kActorSquads, Load32(asking + 108), 264) + 32);
        // Go through the others of the same group
        while (next != kNone)
        {
            const uint32_t actor = Actor(ctx, next), object = Load32(actor + 20);
            next = Load32(actor + 112);
            if (object == kNone)
                continue;
            // Could it hit from where it is? And how well?
            const uint32_t way = Call(ctx, base, sub_82521488, asked, search, target, object, number, value);
            if (int16_t(way) == -1)
                continue;
            const double its = Real(value);
            if (!(its > zero))
                continue;
            Call(ctx, base, sub_82522430, Load32(actor + 20));
            // How much it matters to the players counts, too
            const double weight = ctx.f1.f64, both = Single(weight * its);
            if (!(both > best))
                continue;
            bestObject = Load32(actor + 20);
            best = both;
            bestNumber = Load32(number);
            bestWay = way;
            bestValue = its;
            bestWeight = weight;
        }
    }
    StoreFloat(valueOut, bestValue);
    StoreFloat(weightOut, bestWeight);
    Store32(numberOut, bestNumber);
    Store16(wayOut, bestWay);
    return bestObject;
})

// Where an actor looks that avoids an enemy with its vehicle: at a place that it chooses itself.
//   In:  r3 actor
//   Out: r3 is a leftover
// (name from the game's own list of behaviors: "vehicle_avoid")
H3_REPLACE_INT(8252BCF8, behavior_vehicle_avoid_act, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // How sure is it where its target is? 7 and more: it knows
    int32_t sure = 0;
    if (Load32(actor + 1196) != kNone)
        if (const uint32_t tracking = Call(ctx, base, sub_820AFAF0, Load32(actor + 1196)))
            sure = Short(tracking + 2);
    if (sure >= 7)
        Store8(actor + 1636, 1);
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);
    ctx.f1.f64 = Real(0x82026484);
    // Find a place that is worth looking at
    uint32_t result = Call(ctx, base, sub_820C1E48, handle, ctx.r4.u32, place);
    if (True(result))
    {
        Store8(actor + 1568, 1);
        Copy(actor + 1576, place, 12);
    }
    else if (Short(actor + 2102) < 5)
        Store16(actor + 2102, 5);
    // Turn its head there, unless it does something else with it
    if (Load16(actor + 908) != 3)
    {
        Store16(actor + 1512, 4);
        Store32(actor + 1516, 5);
        Copy(actor + 1520, place, 12);
    }
    // If that is in front of it, it can aim there, too
    double front = Single(Real(actor + 948) * Real(place + 8));
    front = Single(Real(actor + 944) * Real(place + 4) + front);
    front = Single(Real(actor + 940) * Real(place) + front);
    if (front > Real(0x82022510))
        result = Call(ctx, base, sub_82504C30, handle, 1u);
    return result;
})

// Updates the way that an AI character follows, and notes when it is nearly there.
//   In:  r3 the character
// (name unconfirmed)
H3_REPLACE_INT(820B7C88, actor_update_way, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // +1836 it has a way, +1828 what that way needs: 1 = it is ready, 3 = work it out again
    auto isReady = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };
    // Look for a new way, if it thinks in this tick and nothing speaks against it
    if (Load8(actor + 60) != 0 && Load8(actor + 1830) == 0 && (isReady() || Load16(actor + 1828) == 3))
        Call(ctx, base, sub_820CC5B0, handle, 0u, 0u);
    // Has it come to the end?
    uint32_t result = Call(ctx, base, sub_82515A18, handle);
    if (!isReady())
    {
        // There is none: it doesn't move
        Store8(actor + 1836, 0);
        Store32(actor + 1720, Load32(actor + 1720) & ~1u);
        return result;
    }
    // Which way to go right now
    result = Call(ctx, base, sub_825157B0, handle);
    if (Load8(actor + 1446) == 0)
        return result;
    // How far is it (squared), and is that less than it needs to stop?
    Call(ctx, base, sub_820B7FD8, actor + 1856, actor + 856);
    const double far = ctx.f1.f64, more = Real(0x820242D4);
    Call(ctx, base, sub_820B7EB8, handle);
    const double first = Single(ctx.f1.f64 * more);
    result = Call(ctx, base, sub_820B7EB8, handle);
    const double second = Single(ctx.f1.f64 * more);
    if (far < Single(first * second))
        Store16(actor + 1448, 3);
    return result;
})

// Sets the number that is written to the stencil (a second picture that marks what is where) with everything that is drawn.
//   In:  r3 a number, of which bits 3 to 7 are used; r4, r5, r6 three marks (0 or not) for bits 6, 5 and 7
// (name unconfirmed)
H3_REPLACE_INT(82170DE8, stencil_set_marks, {
    constexpr uint32_t kMode = 0x8281DAAC, kLast = 0x828086B7;
    // The stencil is in use for something else now
    if (Load8(0x828C484E) != 0)
        return ctx.r3.u32;
    // Put the number together from its parts
    const uint32_t number = (ctx.r3.u32 >> 3 & 31) | (ctx.r4.u32 != 0 ? 0x40 : 0) | (ctx.r5.u32 != 0 ? 0x20 : 0) |
                            (ctx.r6.u32 != 0 ? 0x80 : 0);
    if (Load32(kMode) != 16)
    {
        // The stencil was used for something else: set up everything
        Store32(kMode, 16);
        Store8(kLast, number);
        struct Setting
        {
            GuestFunction set;
            uint32_t value;
        };
        const Setting settings[] = {{sub_82168A20, 1}, {sub_8216FA20, 6}, {sub_8216FAC8, 31}, {sub_8216FAE0, 224},
                                    {sub_8216FA80, 2}, {sub_8216FAA0, 0}, {sub_8216FA58, 0},  {sub_8216FAF8, 0},
                                    {sub_8216ED90, 0}};
        for (const Setting& setting : settings)
            Call(ctx, base, setting.set, Load32(kDevice), setting.value);
    }
    else
    {
        // Only the number can be new
        if (Load8(kLast) == number)
            return ctx.r3.u32;
        Store8(kLast, number);
    }
    return Call(ctx, base, sub_8216FA40, Load32(kDevice), number);
})

// Finds or makes the entry of a sound that a script of the level plays (32 of them, 16 bytes each).
//   entry {+0 which sound, +4 since when, +8 what plays it, +12 which recording, +14 it is needed}
//   In:  r3 the sound's tag
//   Out: r3 which entry, or NONE if none is free
// (name unconfirmed)
H3_REPLACE_INT(821FD940, scripted_sound_begin, {
    const uint32_t sound = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    auto entryAt = [&](uint32_t index) { return TlsSlot(ctx, 448) + index * 16; };
    uint32_t found = kNone, free = kNone;
    for (uint32_t i = 0; i < 32; ++i)
    {
        const uint32_t entry = entryAt(i), its = Load32(entry);
        if (its == sound)
        {
            // It has one already. End what still plays, if nobody needs it
            if (Load8(entry + 14) == 0 && Load32(entry + 8) != kNone)
            {
                Call(ctx, base, sub_821A35D0, Load32(entry + 8));
                Store32(entry + 8, kNone);
            }
            found = i;
        }
        else if (free == kNone)
        {
            if (its != kNone)
            {
                // Another sound's entry can be taken when that sound is over
                Call(ctx, base, sub_8223DFF8, its, entry + 12);
                const uint32_t clock = TlsSlot(ctx, kGameTime);
                const int32_t ticks = TruncateToInt32(Single(Single(double(Short(clock + 4))) * ctx.f1.f64 + Real(kHalf)));
                if (int32_t(uint32_t(ticks) + Load32(entry + 4)) > int32_t(Load32(clock + 12)))
                    continue;
            }
            free = i;
        }
    }
    if (found == kNone)
        found = free;
    if (found == kNone)
        return kNone;
    // Choose a recording, and begin anew
    const uint32_t entry = entryAt(found);
    Call(ctx, base, sub_8223DCF8, sound, entry + 12, 0u);
    Store8(entry + 14, 0);
    Store32(entry, sound);
    Store32(entry + 8, kNone);
    Store32(entry + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    return found;
})

// Moves a player's camera to the near side of a wall that is between it and the player.
//   In:  r3 the player; r4 the camera's position; r5 and r6 what to leave out; r7 the position that it looks from
// (name unconfirmed)
H3_REPLACE_INT(82204AF8, camera_keep_before_wall, {
    const uint32_t position = ctx.r4.u32, leaveOut = ctx.r5.u32, leaveOut2 = ctx.r6.u32, from = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    // What counts as a wall: two words of bits in one register. Bit 1 of the first one doesn't count here
    Call(ctx, base, sub_822058B8, ctx.r3.u32);
    const uint64_t walls = ctx.r3.u64 & ~(uint64_t(2) << 32);
    Store64(frame.Address(0), walls);
    uint32_t result = Call(ctx, base, sub_8209E7E0, Whole{walls}, position, leaveOut, leaveOut2, frame.Address(0));
    if (!True(result))
        return result;
    // The place where the line from there to the camera meets the wall
    const uint32_t hit = frame.Address(32), way = frame.Address(8);
    Store16(hit + 32, kNone);
    result = Call(ctx, base, sub_8209D590, Whole{walls}, from, position, leaveOut, leaveOut2, hit);
    if (!True(result))
        return result;
    const double x = Single(Real(from) - Real(position)), y = Single(Real(from + 4) - Real(position + 4));
    const double z = Single(Real(from + 8) - Real(position + 8));
    // Put the camera there
    Copy(position, hit + 8, 12);
    StoreFloat(way, x);
    StoreFloat(way + 4, y);
    StoreFloat(way + 8, z);
    // Go a little way back from the wall
    if (Single(z * z + Single(x * x + Single(y * y))) > Real(0x82000CF8))
    {
        result = Call(ctx, base, sub_8209B308, way);
        if (ctx.f1.f64 != Real(kZero))
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(position + i, Single(Real(way + i) * Real(0x82022838) + Real(position + i)));
    }
    return result;
})

// Draws one part of a level's geometry, which may be cut off by up to six planes.
//   In:  r3 what to draw {+4 its model, +12 and +14 which part}; r4 and r6 for the called functions
// (name unconfirmed)
H3_REPLACE_INT(82469E98, level_part_draw, {
    const uint32_t item = ctx.r3.u32, how = ctx.r4.u32;
    const uint32_t tag = TagData(Load32(Load32(item + 4) + 4)), meshes = tag + 100;
    const uint32_t mesh = Load32(meshes + 8) + uint32_t(Load16(item + 14)) * 76;
    // Choose the shader
    Call(ctx, base, sub_82469D60, item, ctx.r6.u32);
    // One bit for each plane that cuts it. The chip has room for six
    if (Load32(Load32(item + 4) + 68) != 0)
    {
        uint32_t used = 0, usedBits = 0;
        for (uint32_t i = 0; i < 32; ++i)
            if ((Load32(Load32(item + 4) + 68) >> i & 1) != 0 && used < 6)
            {
                Call(ctx, base, sub_825A6730, Load32(kDevice), used, 0x82825DA0 + i * 16);
                usedBits |= 1u << used;
                ++used;
            }
        Call(ctx, base, sub_825A5420, Load32(kDevice), usedBits);
    }
    if (int32_t(Load32(tag + 72)) > 0)
    {
        // A key that is the same only for the same part: which model, which mesh, and the address of all meshes
        const uint32_t part = (uint32_t(Load16(item + 12)) << 16) + uint32_t(Short(item + 14));
        const uint64_t key = (uint64_t(part) << 32) + uint64_t(int64_t(int32_t(meshes)));
        Call(ctx, base, sub_821713F0, Whole{key}, meshes, mesh, uint32_t(Load16(item + 12)) * 16 + Load32(mesh + 4), how, 0u,
             Load32(tag + 76));
    }
    // No planes for whatever comes next
    Call(ctx, base, sub_825A5420, Load32(kDevice), 0u);
    Store8(0x828C46EB, 0);
    return Call(ctx, base, sub_82170020);
})

// Looks for everything near a player that it can touch, including what lies on it.
//   In:  r3 the player
// (name unconfirmed)
H3_REPLACE_INT(821DC728, player_touch_near_objects, {
    constexpr uint32_t kRoom = 64;
    const uint32_t player = ctx.r3.u32, unit = Load32(TlsElement(ctx, kPlayers, player, 880) + 40);
    if (unit == kNone)
        return player;
    // Not while it sits in something
    const uint32_t data = Data(ctx, unit);
    if (Load32(data + 16) != kNone)
        return player;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t list = frame.Address(0);
    ctx.f1.f64 = Single(Real(data + 44) + Real(0x82022DB8));  // a bit further than itself
    uint32_t result = Call(ctx, base, sub_820A0D80, 0u, 5326u, data + 28, data + 32, ctx.r7.u32, list, kRoom);
    // Up to 64 things. The list can grow while we go through it
    int32_t count = int16_t(result);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(list + uint32_t(i) * 4), its = Data(ctx, object);
        const int32_t type = Byte(its + 154);
        if (type == 2 || type == 3)  // a weapon or equipment: take it, or say that one can
            result = Call(ctx, base, sub_821DCD40, player, object);
        // Of these types, everything that is attached to it goes into the list, too
        if ((ShiftBit(uint32_t(type)) & 5314) != 0)
            for (uint32_t child = Load32(its + 12); child != kNone && count < int32_t(kRoom); ++count)
            {
                Store32(list + uint32_t(count) * 4, child);
                child = Load32(Data(ctx, child) + 8);
            }
    }
    return result;
})

// Where an actor looks that follows its enemy: where that one is, or where it thinks that it is.
//   In:  r3 actor
// (name from the game's own list of behaviors: "pursuit")
H3_REPLACE_INT(8253C248, behavior_pursuit_act, {
    const uint32_t actor = Actor(ctx, ctx.r3.u32), target = Load32(actor + 1196);
    // What to look at: +1512 how much it matters, +1516 the kind, +1520 the place or direction
    if (target == kNone)
    {
        // Nobody: straight on
        Store16(actor + 1512, 2);
        Store32(actor + 1516, 5);
        Copy(actor + 1520, actor + 940, 12);
        return ctx.r3.u32;
    }
    const uint32_t tracking = Load32(TlsElement(ctx, kProps, target, 60) + 20);
    if (tracking == kNone)
        return ctx.r3.u32;
    const uint32_t entry = TlsElement(ctx, kTrackings, tracking, 256);
    if (entry == 0)
        return ctx.r3.u32;
    if (Load16(entry + 192) == 0)
    {
        // It sees it: the kind "my target" is enough
        Store16(actor + 1512, 4);
        Store32(actor + 1516, 2);
        return ctx.r3.u32;
    }
    // It lost it: look at the place where it should be
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, sub_820C51D0, entry + 200, frame.Address(0));
    Store16(actor + 1512, 4);
    Store32(actor + 1516, 3);
    Copy(actor + 1520, frame.Address(0), 12);
    return result;
})

// Prepares a camera for drawing: how wide it sees on this screen, and all matrices that the chip needs.
//   In:  r3 the camera's drawing state (+4 a copy of the camera, +468 the matrices, +660 the camera); r4 1 = change +92, too
// (name unconfirmed)
H3_REPLACE_INT(82170730, camera_prepare_drawing, {
    const uint32_t state = ctx.r3.u32, camera = state + 4;
    const bool scaleDepth = (ctx.r4.u32 & 0xFF) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    // Work with a copy, because it is changed here
    Call(ctx, base, sub_8258E090, camera, Load32(state + 660), 136u);
    // The part of the screen: +48 left, +50 top, +52 right, +54 bottom
    const double nothing = Real(kAlmostNothing);
    const int32_t left = Short(camera + 48);
    const double width = Single(double(Short(camera + 52) - left));
    double scale = Real(0x8273A1A8);
    if (width > nothing)
    {
        const double height = Single(double(Short(camera + 54) - Short(camera + 50)));
        // Much higher than wide: one half of a screen that is divided from top to bottom
        if (Single(height / width) > Real(0x82024B48))
            scale = left > 0 ? Real(0x820226CC) : Real(0x820254D0);
    }
    StoreFloat(camera + 40, Single(Real(camera + 40) * scale));
    // How much is it zoomed? Never divide by 0
    Call(ctx, base, sub_8212BC50);
    if (ctx.f1.f64 > nothing)
        Call(ctx, base, sub_8212BC50);
    else
        ctx.f1.f64 = nothing;
    StoreFloat(camera + 40, Single(Real(camera + 40) / ctx.f1.f64));
    if (scaleDepth)
        StoreFloat(camera + 92, Single(Real(camera + 92) * Real(0x827C61E0)));
    // The borders of what it sees, then the matrices, then send them to the chip
    GuestFrame frame(ctx, base, 64);
    const uint32_t borders = frame.Address(0), matrices = state + 468;
    Call(ctx, base, sub_82148950, camera, borders);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, sub_82148C88, camera, borders, matrices);
    return Call(ctx, base, sub_82152328, camera, matrices);
})

// Which of the bodies that lie around should disappear first?
//   In:  r3 which ones count: bit 0 also those that are still new, bit 1 also those that somebody sees, bit 2 only those with
//        bit 0 of their entry; r4 the list {+2 how many, +4 the first}; r5 from when on one counts as new
//   Out: r3 the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82363D40, garbage_choose_oldest, {
    const uint32_t which = ctx.r3.u32, list = ctx.r4.u32;
    const int32_t newSince = int32_t(ctx.r5.u32);
    int32_t oldest = 0x7FFFFFFF;
    uint32_t chosen = kNone;
    // Nothing lies around
    if (Load16(list + 2) == 0)
        return chosen;
    // +288 since when it lies there, +296 the next one, +282 bits: 8 = the others are known, 16 = new, 32 = seen
    uint32_t next = 0;
    for (uint32_t object = Load32(list + 4); object != kNone; object = next)
    {
        const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12), bits = data + 282;
        const int32_t since = int32_t(Load32(data + 288));
        // Only one that lies there longer than the best so far can be better
        if (since < oldest)
        {
            // Is it new, and does somebody see it? That takes time to find out, so the answer is kept in its bits
            if ((Load8(bits) & 8) == 0)
            {
                Store8(bits, Load8(bits) | 8);
                Store8(bits, since >= newSince ? Load8(bits) | 16 : Load8(bits) & ~16);
                const bool seen = True(Call(ctx, base, sub_8231CB70, object));
                Store8(bits, seen ? Load8(bits) | 32 : Load8(bits) & ~32);
            }
            // Does the caller want this kind at all?
            const bool leaveOut = ((which & 4) != 0 && (Load8(entry + 2) & 1) == 0) || ((which & 1) == 0 && (Load8(bits) & 16) != 0) ||
                                  ((which & 2) == 0 && (Load8(bits) & 32) != 0);
            if (!leaveOut)
            {
                oldest = since;
                chosen = object;
            }
        }
        next = Load32(data + 296);
    }
    return chosen;
})

// Has an actor look around after a fight, and say after eight seconds how many of its group are left.
//   In:  r3 actor; r4 at which level of its behaviors this one is, 0 to 7
//   Out: r3 is what sub_82539020 answers
// (name from the game's own list of behaviors: "postcombat")
H3_REPLACE_INT(82539698, behavior_postcombat_decide, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    const int32_t slot = int16_t(ctx.r4.u32);
    // This behavior's state {+40 how long already, +42 how long still, +44 it said so, +47 it is over}
    uint32_t memory = 0;
    if (slot >= 0 && slot < 8)
        memory = actor + uint32_t(Short(actor + 628 + uint32_t(slot) * 2)) + 116;
    const uint32_t already = Load16(memory + 40), still = Load16(memory + 42);
    Store16(memory + 40, already + 1);
    Store16(memory + 42, still - 1);
    const uint32_t result = Call(ctx, base, sub_82539020, handle);
    if (Short(memory + 42) <= 0)
    {
        Store16(memory + 42, 0);
        if (int16_t(Call(ctx, base, sub_820AE5E0, handle, behaviors::kGuard)) != -1)
            Store8(memory + 47, 1);
    }
    // After eight seconds, once
    if (Short(memory + 40) < Short(TlsSlot(ctx, kGameTime) + 4) * 8 || Load8(memory + 44) != 0)
        return result;
    const uint32_t clump = Load32(actor + 108);
    if (clump == kNone)
        return result;
    // Which sentence: 0, 1 or 2 others. For more, the original uses a number that it never set
    GuestFrame frame(ctx, base, 64);
    const uint32_t others = uint32_t(int32_t(int16_t(Call(ctx, base, sub_82557F90, clump))));
    const uint32_t sentence = others == 0 ? 52 : others == 1 ? 50 : others == 2 ? 51 : Load16(frame.Address(0));
    Call(ctx, base, sub_82564ED8, handle, sentence, kNone, 1u, 0u);
    Store8(memory + 44, 1);
    return result;
})

// Puts an entry into a sorted list, before another one or at its end.
//   list {+68 a number for new entries, +72 the last one, +76 the first one, +112 the table (24 bytes each), +124 its lock}
//   entry {.., +4 what it is, +8 its place in the order, +12 the one before, +16 the one behind, +20 the list's number}
//   In:  r3 the list; r4 where {+0 behind which one, or NONE, +8 its place}; r5 what it is; r6 the entry
// (name unconfirmed)
H3_REPLACE_INT(82101748, sorted_list_insert, {
    const uint32_t list = ctx.r3.u32, where = ctx.r4.u32, what = ctx.r5.u32, handle = ctx.r6.u32;
    if (handle == kNone)
        return list;
    // Only one thread at a time. lock {+0 which one, +4 we have it}
    GuestFrame frame(ctx, base, 48);
    const uint32_t lock = frame.Address(0);
    const uint32_t result = Call(ctx, base, sub_821E5040, lock, Load32(list + 124));
    auto entryOf = [&](uint32_t which) { return Element(Load32(list + 112), which, 24); };
    const uint32_t entry = entryOf(handle), behind = Load32(where);
    // First one direction...
    if (behind == kNone)
    {
        const uint32_t last = Load32(list + 72);
        Store32(entry + 16, kNone);
        Store32(last == kNone ? list + 76 : entryOf(last) + 16, handle);
    }
    else
    {
        const uint32_t before = Load32(entryOf(behind) + 12), link = before == kNone ? list + 76 : entryOf(before) + 16;
        Store32(entry + 16, Load32(link));
        Store32(link, handle);
    }
    // ...then the other
    const uint32_t link = behind == kNone ? list + 72 : entryOf(behind) + 12;
    Store32(entry + 12, Load32(link));
    Store32(link, handle);
    const uint32_t place = Load32(where + 8);
    Store32(entry + 4, what);
    const bool locked = Load8(lock + 4) != 0;
    Store32(entry + 8, place);
    Store32(entry + 20, Load32(list + 68));
    return locked ? Call(ctx, base, sub_820847D0, Load32(lock)) : result;
})

// Ends all contacts of one body, in both directions.
//   In:  r3 all contacts; r4 the body
// (name unconfirmed)
H3_REPLACE_INT(8221D6C0, contacts_end_for_body, {
    const uint32_t contacts = ctx.r3.u32, offset = (ctx.r4.u32 << 3) & 0x7FFF8;
    // For each body: +2 its first place in the list of numbers, +4 how many
    auto bodyAt = [&] { return Load32(Load32(contacts + 292) + 68) + offset; };
    uint32_t result = contacts;
    const uint32_t count = Load16(bodyAt() + 4);
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t number = Load32(Load32(contacts + 288) + (Load16(bodyAt() + 2) + i) * 4);
        if (int32_t(number) >= 0)
        {
            // The contact's own handle is packed into it. Bit 0 only says which of its two bodies this is
            const uint32_t handle = 0x80000000 | (number & 0x7FFFFFFE), table = Load32(contacts + 116), index = handle & 0xFFFF;
            // Does it still exist?
            if (handle != kNone && int32_t(index) < int32_t(Load32(table + 56)))
            {
                const int32_t salt = Short(Load32(table + 68) + Load32(table + 36) * index);
                if (salt != 0 && salt == int32_t(handle) >> 16)
                    Call(ctx, base, sub_8221D948, contacts, handle);
            }
        }
        // Give the entry of this pair back
        result = Call(ctx, base, sub_822AE850, contacts + 108, number, contacts + 208);
        // Its bit in the list of used numbers
        const uint32_t bits = Load32(contacts + 144) + ((number & 0xFFFF) >> 5) * 4;
        Store32(bits, Load32(bits) & ~(1u << (number & 31)));
    }
    return result;
})

// Gives an object a stand-in in the physics (a "proxy", made by Havok) at the place where its body is.
//   In:  r3 the object; r4 1 = make a new one, 0 = put back the one it has (such as after loading a saved game)
//   Out: r3 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(822420E0, object_make_havok_proxy, {
    constexpr uint32_t kProxies = 416;  // {+4 what Havok made, +8 where, +60 the object, +64 since when}
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    const bool make = (ctx.r4.u32 & 0xFF) != 0;
    if (Load32(data + 160) == kNone)
        return 0;
    // Which of its rigid bodies is the main one?
    const uint32_t body = BodyEntry(Load32(data + 160));
    const int32_t part = Byte(body + 12);
    if (part < 0 || part >= int32_t(Load32(body + 36)))
        return 0;
    const uint32_t handle = make ? Call(ctx, base, sub_820AAE70, TlsSlot(ctx, kProxies)) : Call(ctx, base, sub_82242710, object);
    if (handle == kNone)
        return 0;
    const uint32_t proxy = TlsElement(ctx, kProxies, handle, 68);
    // A new one: note where the body is, and since when it is there
    if (make)
    {
        Call(ctx, base, sub_820EFBE8, body, uint32_t(part), proxy + 8);
        Store32(proxy + 64, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    // Make it and give it to the physics
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, sub_82103258, frame.Address(0), proxy + 8);
    Store32(proxy + 4, 0);
    Store32(proxy + 60, object);
    const uint32_t made = Call(ctx, base, sub_82250ED0, body, uint32_t(part));
    Store32(proxy + 4, made);
    Call(ctx, base, sub_82649B90, made, frame.Address(0));
    // The object remembers it (bit 0x4000)
    const uint32_t bits = Load32(data + 172) | 0x4000;
    Store32(data + 172, bits);
    Call(ctx, base, sub_821BC038, Load32(proxy + 4), bits >> 9 & 1);
    return 1;
})

// Puts a weapon into a character's hand: fixes the weapon's grip to the bone of that hand.
//   In:  r3 the weapon; r4 the character; r5 0 = the right hand, else the left one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232D1D8, weapon_attach_to_hand, {
    const uint32_t gun = ctx.r3.u32, unit = ctx.r4.u32, gunData = Data(ctx, gun);
    auto unitTag = [&] { return TagData(Load32(Data(ctx, unit))); };
    const uint32_t tag = unitTag(), gunTag = TagData(Load32(gunData));
    const uint32_t hand = Load32(tag + (ctx.r5.u32 != 0 ? 464 : 460));
    // The place on the weapon: the one that the character likes best, if the weapon has it; otherwise its usual grip
    uint32_t grip = Load32(tag + 468);
    GuestFrame frame(ctx, base, 208);
    if (grip == kNone || grip == 0 || int16_t(Call(ctx, base, sub_820FCF30, gun, grip, frame.Address(0), 1u, 1u)) == 0)
        grip = Load32(gunTag + 1016);
    // In state 3, another function does it
    if (Load8(gunData + 353) == 3)
        return Call(ctx, base, sub_8235CE88, gun, unit, hand, grip);
    Call(ctx, base, sub_8235CE28, gun, unit);
    Store8(Data(ctx, gun) + 353, 1);
    const uint32_t result = Call(ctx, base, sub_8231AE90, unit, hand, gun, grip);
    // Some characters' weapons can't be seen
    if ((Load32(unitTag() + 248) >> 5 & 1) != 0)
        return Call(ctx, base, sub_8231BB18, gun, 1u);
    return result;
})

// For the level's scripts: makes AI characters appear.
//   In:  r3 which ones: the upper three bits are the kind (1 and 2 = everybody of a squad or group, 4 = one starting place);
//        r4 for the called function
// (name unconfirmed)
H3_REPLACE_INT(8250AFA8, script_place_characters, {
    const uint32_t who = ctx.r3.u32, how = ctx.r4.u32, kind = who >> 29;
    if (who == kNone)
        return who;
    if (kind == 1 || kind == 2)
    {
        GuestFrame frame(ctx, base, 80);
        const uint32_t search = frame.Address(0);  // +24 is the squad that was found
        Call(ctx, base, sub_825061D8, who, search);
        while (Call(ctx, base, sub_825063C0, search) != 0)
            Call(ctx, base, sub_8254AFF0, Load32(search + 24), kNone, kNone, kNone, 0u, 1u, how);
        Store32(TlsSlot(ctx, 112) + 1004, who);
        return 0;
    }
    if (kind != 4)
        return who;
    // One starting place: the squad, its cell and the place in it. All three have to exist in the level
    const uint32_t squad = who >> 16 & 0x1FFF, cell = who >> 8 & 0xFF, place = who & 0xFF, level = Load32(kGlobalLevel);
    if (int32_t(squad) >= int32_t(Load32(level + 908)))
        return squad;
    const uint32_t squadData = Load32(level + 912) + squad * 64;
    if (int32_t(cell) >= int32_t(Load32(squadData + 48)) ||
        int32_t(place) >= int32_t(Load32(Load32(squadData + 52) + cell * 96 + 84)))
        return squad;
    // Make just this one, and note which squad it was, so that the script can ask for it
    const uint32_t result = Call(ctx, base, sub_8254AFF0, squad, cell, place, 1u, 0u, 1u, how);
    Store32(TlsSlot(ctx, 112) + 1004, squad | 0x20000000);
    return result;
})

// Works out a player's experience and skill (the levels from 1 to 50) from the numbers that were kept online.
//   In:  r3 the experience and r4 the skill (first byte 0 = not known); r5 where to put the results (+0 and +16: they are valid)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8257B530, skill_values_update, {
    constexpr uint32_t kTable = 0x8315FC60;  // the address of a table with 50 limits, one for each level
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t result = first;
    ppc::FlushModeOff flushModeOff(ctx);
    // The experience
    if (Load8(first) != 0)
    {
        result = Call(ctx, base, sub_8257B8E0, Load32(first + 4), Load32(first + 8), Load32(first + 12), out + 4, out + 8, out + 12);
        Store8(out, 1);
    }
    // The skill. The table must be the one that belongs to this playlist
    if (Load8(second) == 0)
        return result;
    const uint32_t table = Load32(kTable);
    if (table == 0 || Load16(table + 52) != Load16(second + 2))
        return result;
    // Which level belongs to these two numbers (a value, and how unsure it is)?
    auto findLevel = [&] {
        ctx.f1.f64 = Real(second + 4);
        ctx.f2.f64 = Real(second + 8);
        ctx.r5.u64 = Load32(second + 24);
        return Call(ctx, base, sub_8257B688);
    };
    const uint32_t now = findLevel();
    Store32(out + 20, now);
    const int32_t before = int32_t(Load32(second + 12));
    int32_t level = -1;
    if (const uint32_t limits = Load32(kTable); limits != 0)
    {
        level = int32_t(findLevel());
        // One level lower than before: only if it is clearly below the limit, so that it doesn't jump to and fro
        if (level == before - 1)
        {
            const double value = Single(-(Real(limits + 480) * Real(second + 8) - Real(second + 4)));
            const double scaled = Single(value * Real(0x820266E8));
            const double low = Real(before == 50 ? limits + 424 : limits + uint32_t(level + 57) * 4);
            const double high = Real(before == 50 ? limits + 420 : limits + uint32_t(before + 57) * 4);
            if (!(scaled < Single(Single(high - low) * ppc::LoadDouble(0x82000CE0) + low)))
                level = before;
        }
        level = level < 1 ? 1 : level > 50 ? 50 : level;
    }
    Store32(out + 24, uint32_t(level));
    // And another number between 0 and 100, changed by a table with a few steps
    result = Call(ctx, base, sub_8257BB58, Load32(second + 16));
    Store32(out + 28, result);
    Store8(out + 16, 1);
    return result;
})

// A unit lets go of one of its weapons, and takes another one into that hand.
//   In:  r3 the unit; r4 which of its weapons; r5 1 = it disappears instead of falling down; r6 1 = choose another one
// (name unconfirmed)
H3_REPLACE_INT(820D84B0, unit_drop_weapon, {
    const uint32_t unit = ctx.r3.u32, which = ctx.r4.u32, data = Data(ctx, unit);
    const int32_t slot = int16_t(which);
    const uint32_t weapon = Load32(data + 608 + uint32_t(slot) * 4), game = TlsSlot(ctx, kGame);
    const bool chooseAnother = (ctx.r6.u32 & 0xFF) != 0;
    uint32_t disappears = ctx.r5.u32;
    if (weapon == kNone)
        return unit;
    // Always where another console decides (that one makes it fall), with an empty battery, and in multiplayer with no ammunition left
    if (Load8(game + 20) == 4 || True(Call(ctx, base, sub_823512D0, weapon)))
        disappears = 1;
    else if (Load32(game + 16) == 2 && !True(Call(ctx, base, sub_8234ACB0, weapon)) && !True(Call(ctx, base, sub_8234B158, weapon)))
        disappears = 1;
    // Take it away
    uint32_t result = Call(ctx, base, sub_8232A728, unit, which, kNone, disappears);
    // Both hands (+606): which weapon is in it now? +602 the one before
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const uint32_t place = data + 606 + hand;
        if (Byte(place) != slot)
            continue;
        if (chooseAnother)
        {
            result = Call(ctx, base, sub_820D9470, unit, kNone, uint32_t(Byte(data + 602 + hand)), 0u);
            Store8(place, result);
        }
        else
            Store8(place, 0xFF);
    }
    return result;
})

// Moves on the two sound effects that change what a player hears (such as the ringing after an explosion), and ends them when they are over.
//   entry {+0 it is used, +4 what plays it, +8 since when, +12 the tag of the damage, +16 which of its responses}
//   In:  f1 how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821281D0, player_sound_effects_update, {
    uint32_t result = ctx.r3.u32;
    const double passed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    double loud = 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        // There is room for two: the first follows a curve of the damage's tag, the second stays equally loud
        const uint32_t entry = TlsSlot(ctx, 616) + i * 20;
        if (Load8(entry) == 0)
            continue;
        bool over = false;
        if (i == 0)
        {
            // How far along is it, and how loud is it there? A curve in the tag tells it
            const uint32_t part = Load32(TagData(Load32(entry + 12)) + 124) + Load32(entry + 16) * 112;
            const double shortest = Real(0x8203AA78), its = Real(part + 88);
            ctx.f1.f64 = Single(Real(entry + 8) / (its > shortest ? its : shortest));
            ctx.f2.f64 = Real(kZero);
            result = Call(ctx, base, sub_820EA4F8, part + 92);
            loud = ctx.f1.f64;
            over = Real(entry + 8) > Real(part + 88);
        }
        else
            loud = Real(entry + 16);  // the second one doesn't change
        // Tell the sound that plays it how loud it is now
        if (const uint32_t channel = Load32(entry + 4); channel != kNone)
            StoreFloat(Load32(Load32(kSoundChannels) + 68) + (channel & 0xFFFF) * 20 + 12, loud);
        // Count the time. When it is over, stop the sound, and free the entry
        StoreFloat(entry + 8, Single(Real(entry + 8) + passed));
        if (!over)
            continue;
        if (Load32(entry + 4) != kNone)
            result = Call(ctx, base, sub_821FA140, Load32(entry + 4));
        Store8(entry, 0);
    }
    return result;
})

// Works out the four values of one profile of a light volume (the cone of light of a lamp in fog): how long, how wide, how bright and so on.
//   In:  r3 the profile {+12 which part of the tag, +16 its light volume, +24 four values, NONE = not known yet}; r5 the inputs for the curves
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214BDD8, light_volume_profile_get_values, {
    const uint32_t profile = ctx.r3.u32, inputs = ctx.r5.u32;
    uint32_t result = profile;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Load32(inputs + 8) != profile)
    {
        // The inputs still belong to another profile: what depends on that one has to be worked out again
        Store32(inputs + 8, profile);
        Store32(inputs + 52, Load32(inputs + 52) & ~0x30u);
        result = Call(ctx, base, sub_8214BCF0, inputs, 48u);
    }
    // From the profile to its profile volume, to the system that this belongs to, to the tag
    const uint32_t volume = TlsElement(ctx, 500, Load32(profile + 16), 44), system = TlsElement(ctx, 400, Load32(volume + 8), 44);
    const uint32_t part = Load32(TagData(Load32(system + 16)) + 4) + Load32(profile + 12) * 380;
    for (uint32_t i = 0; i < 4; ++i)
    {
        // Each value has its own curve in the tag. Bit 0x80: it never changes, so once is enough
        const uint32_t value = profile + 24 + i * 4, curve = part + 76 + i * 32;
        if (Load32(value) != kNone && (Load8(curve + 28) & 0x80) != 0)
            continue;
        result = Call(ctx, base, sub_822B7830, curve, inputs);
        StoreFloat(value, ctx.f1.f64);
    }
    return result;
})

// Reads a color from a picture at a place, or gives a middle gray if there is no picture.
//   In:  r3 where to put it (four numbers); r4 the picture's tag; r5 which picture in it; r6 to r9 for the called function
//   Out: r3 as given
// (name unconfirmed)
H3_REPLACE_INT(8215FD00, picture_read_color, {
    const uint32_t out = ctx.r3.u32, tag = ctx.r4.u32, which = ctx.r5.u32;
    const uint32_t a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32, d = ctx.r9.u32, tagData = TagData(tag);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t found = frame.Address(0), entryAt = frame.Address(4), color = frame.Address(16);
    // The picture's memory. Bit 16 of the tag: it is loaded piece by piece, so somebody else has to look for it
    uint32_t memory = kNone;
    Store32(found, kNone);
    if ((Load16(tagData + 4) & 16) != 0)
    {
        Call(ctx, base, sub_821677A0, tag, which, found, entryAt, 0u);
        memory = Load32(found);
    }
    else if (const int32_t index = int16_t(which); tagData != 0 && index >= 0 && index < int32_t(Load32(tagData + 96)))
        if (const uint32_t entry = Load32(tagData + 100) + uint32_t(index) * 48; entry != 0)
        {
            memory = Load32(entry + 40);
            Store32(entryAt, entry);
        }
    // Read the color, or take the gray one
    if (memory != 0 && memory != kNone)
        Copy(out, Call(ctx, base, sub_8215FEB8, color, Load32(entryAt), memory, a, b, c, d), 16);
    else
    {
        // (the first number is how solid it is: 1, and then half of each color)
        for (uint32_t i = 4; i < 16; i += 4)
            StoreFloat(out + i, Real(kHalf));
        StoreFloat(out, Real(kOne));
    }
    return out;
})

// Gets a new piece of memory for commands to the graphics chip.
//   In:  r3 the chip's state; r4 how many words are needed at least
//   Out: r3 the memory, or 0. Then a small reserve is used, so that the game can go on
// (name unconfirmed)
H3_REPLACE_INT(82172D18, command_memory_get, {
    const uint32_t device = ctx.r3.u32, words = ctx.r4.u32, bits = device + 10941;  // bit 32: the reserve is used
    // From where to where to write. The last 160 bytes are for commands that belong together
    auto use = [&](uint32_t from, uint32_t to) {
        Store32(device + 48, from);
        Store32(device + 52, to);
        Store32(device + 56, to - 160);
    };
    auto useReserve = [&] {
        const uint32_t reserve = Load32(device + 16712);
        Store8(bits, Load8(bits) | 32);
        use(reserve, reserve + 4800);
    };
    if ((Load8(bits) & 32) != 0)
    {
        useReserve();
        return 0;
    }
    // How large? At least as asked, but if there is a list that is recorded, take what is usual there
    GuestFrame frame(ctx, base, 48);
    const uint32_t size = frame.Address(0), recorder = Load32(device + 13500);
    uint32_t bytes = words == 0 ? 0 : (words + 14) * 4;
    if (recorder != 0 && Load32(recorder + 172) != 0 && bytes <= Load32(device + 14896))
        bytes = Load32(device + 14896);
    Store32(size, bytes);
    // Get it: from the usual ring, or from where the list is recorded
    uint32_t memory;
    if (recorder == 0)
        memory = Call(ctx, base, sub_821479C0, device, 2u, size, 32u);
    else if (Load32(recorder + 152) != 0)
        memory = Call(ctx, base, sub_825AA6B8, device, 2u, size, 32u);
    else
        memory = Call(ctx, base, sub_825AA9D0, recorder, 2u, size, 32u);
    if (memory == 0)
        useReserve();
    else
    {
        const uint32_t place = memory - 4;  // commands are written behind the last word
        Store32(device + 14912, memory);
        Store32(device + 14900, 0);
        Store32(device + 14916, 0);
        use(place, place + ((Load32(size) >> 2) - 14) * 4);
    }
    // Something was waiting for new memory
    if ((Load32(device + 22280) & 1) == 0 && Load32(device + 14924) != 0)
    {
        Call(ctx, base, sub_82145ED8, device, Load32(device + 14924), 3u, 0u);
        Store32(device + 14924, 0);
    }
    return memory;
})

// Lens flares (the glow around bright lights) are only drawn as strongly as their light can be seen. This draws a small shape at the place of each
// light, so that the graphics chip counts how many of its points aren't hidden. lens_flares_draw uses that number later.
//   In:  r3 for the called function; r4 0 = the first kind of drawing, else the second
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82178C38, lens_flares_draw_tests, {
    constexpr uint32_t kFlares = 0x82836EC8;  // a list {.., +4 the entries (80 bytes each), .., +21508 the number of this picture}
    const uint32_t view = ctx.r3.u32, way = ctx.r4.u32 == 0 ? 1 : 2;
    Call(ctx, base, sub_8216D438, shaders::kWriteDepth, vertex_types::kWorld, 0u, entry_points::kDefault);
    Copy(0x830F5D20, 0x8273A160, 16);
    Call(ctx, base, sub_8214D5B0, Load32(kDevice), 0u);
    // Don't mix colors, compare depths
    if (Load32(kBlendKind) != 0)
    {
        Store32(kBlendKind, 0);
        Call(ctx, base, sub_82168B98, Load32(kDevice), 0u);
    }
    Call(ctx, base, sub_82168258, 1u);
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 6u);
    for (uint32_t i = Call(ctx, base, sub_82147430, kFlares, kNone); i != kNone; i = Call(ctx, base, sub_82147430, kFlares, i))
    {
        const uint32_t entry = kFlares + 4 + i * 80;
        // Not those of an older picture, nor those that are always seen in full (bit 1)
        if (Load32(kFlares + 21508) != Load32(entry + 44) || (Load16(TagData(Load32(entry)) + 48) & 2) != 0)
            continue;
        // Draw the shape, and let the chip count
        Call(ctx, base, sub_82183938, 0u, way, i, view, 0x8245ACE0u);
    }
    return Call(ctx, base, sub_8245BF50);
})

// Finds a letter in the game's file of fonts (font_package.bin), which is loaded in blocks.
//   In:  r3 the letter and its font; r4 how to load the block; r5 where to put the letter's measures; r6 where to put its picture
//   Out: r3 0 = there is none, 1 = its block isn't loaded yet, 2 = here it is
// (name unconfirmed)
H3_REPLACE_INT(821F1CB0, font_file_find_letter, {
    constexpr uint32_t kFonts = 0x8293DDF0, kCompareBlock = 0x821F2650, kCompareLetter = 0x821F2678;
    const uint32_t name = ctx.r3.u32, how = ctx.r4.u32, headOut = ctx.r5.u32, pictureOut = ctx.r6.u32, file = Load32(kFonts + 344);
    if (Load8(kFonts + 2) != 0 || file == 0)
        return 0;
    // Which block? They are sorted, so it can be found quickly
    const uint32_t which = Call(ctx, base, sub_820F58A8, name, file + Load32(file + 272), Load32(file + 276), 8u, kCompareBlock, 0u);
    if (which == kNone)
        return 0;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(0), 0);
    const uint32_t state = Call(ctx, base, sub_821F1FA8, which, how, name, frame.Address(0));
    if (state != 3)
        return state != 0 ? 1 : 0;
    // block {+0 where its list begins, +2 how many, +4 where the letters begin, +6 how long they are}
    const uint32_t block = Load32(frame.Address(0)), list = block + Load16(block);
    const uint32_t index = Call(ctx, base, sub_820F58A8, name, list, uint32_t(Load16(block + 2)), 8u, kCompareLetter, 0u);
    if (index == kNone)
        return 0;
    // Everything has to lie inside the block, in case the file is broken
    const uint32_t at = Load16(list + index * 8 + 4), from = Load16(block + 4), end = Load16(block + 6) + from;
    if (at < from || at + 12 > end)
        return 0;
    const uint32_t head = at + block;
    if (!True(Call(ctx, base, sub_821F2C60, head)) || Load16(head + 2) + at + 12 > end)
        return 0;
    Store32(headOut, head);
    Store32(pictureOut, head + 12);
    return 2;
})

// Chooses in which seat of which vehicle an AI character should sit.
//   In:  r3 the character; r4 the vehicle and r5 the seat, or NONE; f1 how good it is; r7 1 = it has to go there
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251A178, actor_set_vehicle_seat, {
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, actor = Actor(ctx, handle);
    const int32_t number = int16_t(seat);
    const bool mustGo = (ctx.r7.u32 & 0xFF) != 0;
    const double good = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const bool isNew = vehicle != Load32(actor + 1364) || number != Short(actor + 1374);
    uint32_t result = handle;
    if (isNew)
    {
        // Leave the old one and take the new one
        result = Call(ctx, base, sub_8251AE28, handle);
        Store32(actor + 1364, kNone);
        Store16(actor + 1374, kNone);
        if (number == -1)
            return result;
        ctx.f1.f64 = good;
        result = Call(ctx, base, sub_8251ACF0, handle, vehicle, uint32_t(number));
    }
    else if (vehicle == kNone || number == -1)
        return result;
    // Bit 4 of +1372: it has to go there
    if (!mustGo)
    {
        Store16(actor + 1372, Load16(actor + 1372) & ~4u);
        return result;
    }
    // For a vehicle, more has to change (such as its squad)
    result = Call(ctx, base, sub_82519920, handle, vehicle, seat);
    StoreFloat(actor + 1368, Real(kLargest));
    Store16(actor + 1376, 3);
    if (isNew)
        Store16(actor + 1380, 0);
    Store16(actor + 1372, Load16(actor + 1372) | 4);
    return result;
})

// Sends the wind that moves grass and leaves to the graphics chip: a picture with its strength, and two rows of numbers.
//   In:  r3 the grass (+116 its picture), or 0
// (name unconfirmed)
H3_REPLACE_INT(8216F8C0, decorator_wind_send, {
    constexpr uint32_t kSampler = 20, kSamplerKinds = 0x827C6178, kWind = 0x8281DC34, kLevelLook = 0x827CF604;
    const uint32_t grass = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t picture = frame.Address(0), more = frame.Address(4);
    Store32(picture, kNone);
    if (grass != 0 && Load32(grass + 116) != kNone)
        Call(ctx, base, sub_821677A0, Load32(grass + 116), 0u, picture, more, 0u);
    else
    {
        // It has none: the level's own one
        const uint32_t tag = Load32(Load32(kLevelLook) + 1272);
        Store32(picture, Load32(Call(ctx, base, sub_82185FF0, more, tag != kNone ? TagData(tag) : 0u, 10u)));
    }
    // Give the chip the picture
    Call(ctx, base, sub_82167948, kSampler, picture);
    uint32_t result = Call(ctx, base, sub_82167BE0, kSampler, 0u, 0u, 0u);
    // How it is read between its points
    if (Load32(kSamplerKinds + kSampler * 4) != 2)
    {
        Store32(kSamplerKinds + kSampler * 4, 2);
        result = Call(ctx, base, sub_82195E88, Load32(kDevice), kSampler, 2u, 2u);
    }
    // Constants 243 and 244 of the vertex shaders. The bit says that a row has changed
    for (uint32_t row = 0; row < 2; ++row)
    {
        const uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + 5808 + row * 16 + i, Real(kWind + 16 + row * 16 + i));
        Store64(device, Load64(device) | (row == 0 ? 8 : 4));
    }
    return result;
})

// Draws what can be seen from another place, for example a mirror or the picture for a shadow. While it does so, the lists of
// visible things are kept, because the drawing makes new ones.
//   In:  r3 what to draw: 0 = only depths, 1 = everything solid, 2 = with lights; r4 from where
// (name unconfirmed)
H3_REPLACE_INT(82175FB0, view_draw_nested, {
    constexpr uint32_t kDepth = 0x82730E4C, kKeptCounts = 0x82865334, kCount = 0x827BF2C8, kSharedCount = 0x828C4844;
    // The thread's own lists: three numbers, and room to keep two of them for each level of drawing in drawing
    constexpr uint32_t kFirst = 0x4000, kSecond = 0x3C004, kLevel = 0x3C00C, kKeptFirst = 0x3C014, kKeptSecond = 0x3C02C;
    const uint32_t kind = ctx.r3.u32, from = ctx.r4.u32;
    uint32_t lists = TlsSlot(ctx, 740);
    const uint32_t count = Load32(kSharedCount), depth = Load32(kDepth) + 1;
    Store32(kDepth, depth);
    const uint32_t level = Load32(lists + kLevel) + 1;
    Store32(lists + kLevel, level);
    // Note how long the lists are now, so that they can be cut back to that
    Store32(lists + kKeptFirst - 4 + level * 4, Load32(lists + kFirst));
    Store32(lists + kKeptSecond - 4 + level * 4, Load32(lists + kSecond));
    Store16(kKeptCounts + depth * 2, count);
    Store16(kCount, count);
    // Find out what can be seen, and draw it
    Call(ctx, base, sub_82153D28);
    Call(ctx, base, sub_82176110, from);
    Call(ctx, base, sub_821638F8, kind == 2 ? 1u : 0u);
    if (kind == 0)
        Call(ctx, base, sub_82170880, 1u);
    else if (kind == 1)
        Call(ctx, base, sub_821798D0, 1u);
    else if (kind == 2)
    {
        Call(ctx, base, sub_8217FE30);
        Call(ctx, base, sub_8217F810, 1u);
    }
    const uint32_t result = Call(ctx, base, sub_82172E70);
    // Everything back as it was
    const uint32_t depthNow = Load32(kDepth);
    lists = TlsSlot(ctx, 740);
    Store32(kDepth, depthNow - 1);
    const uint32_t kept = Load16(kKeptCounts + depthNow * 2);
    Store16(kCount, kept);
    Store32(kSharedCount, kept);
    const uint32_t levelNow = Load32(lists + kLevel) - 1;
    Store32(lists + kLevel, levelNow);
    Store32(lists + kFirst, Load32(lists + kKeptFirst + levelNow * 4));
    Store32(lists + kSecond, Load32(lists + kKeptSecond + levelNow * 4));
    return result;
})

// Puts an object that only one player sees (such as the own weapon) into the list of what is drawn.
//   In:  r3 the object; r4 for the called function; r5 1 = bit 0 of its entry; r6 1 = bit 1, and it is drawn at full strength
//   Out: r3 its entry in the list, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8217D318, visible_add_own_object, {
    constexpr uint32_t kVisible = 0x8276155C, kMarkPages = 0x827F4310;
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // The color and four more values go on the stack, because the registers are full
    const uint32_t color = frame.Address(32), middle = frame.Address(40);
    Store32(frame.Address(28), kNone);
    Store8(color, 255);
    Store8(color + 1, 255);
    Store8(color + 3, 255);
    Store8(color + 2, (second & 0xFF) != 0 ? 255 : 0);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    Store32(frame.Address(4), Load32(color));
    const uint32_t data = Data(ctx, object);
    ctx.f1.f64 = Real(data + 44);
    Copy(middle, data + 32, 12);
    // A page of marks for each thread: a new number means that nothing is marked
    auto page = [&] { return kMarkPages + (TlsSlot(ctx, 116) - 1) * 16392; };
    Store8(page(), 1);
    const uint32_t number = Load32(page() + 4) + 1;
    Store32(page() + 4, number);
    // Put it on the list, without a test whether it can be seen
    const uint32_t result = Call(ctx, base, sub_82159F78, object, middle, number, how, first, second, 1u, kNone);
    if (result != kNone)
    {
        // Bits 4 and 8 always, and the two that were asked for
        const uint32_t entry = kVisible + result * 16;
        uint32_t bits = Load16(entry);
        Store16(entry + 2, kNone);
        bits = (bits | 12) & ~3u;
        bits |= ((first & 0xFF) != 0 ? 1 : 0) | ((second & 0xFF) != 0 ? 2 : 0);
        Store16(entry, bits);
    }
    Store8(page(), 0);
    return result;
})

// Empties a part of the picture "distortion", in which hot air and explosions say by how much they bend what is behind them.
//   In:  r3 the part {top, left, bottom, right}; r4 1 = compare with the depths of the scene, 0 = without depths
// (name unconfirmed)
H3_REPLACE_INT(82449068, distortion_clear, {
    constexpr uint32_t kBias = 0x828C46AF, kBiasKind = 0x8281DAB0;
    const uint32_t part = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    if ((ctx.r4.u32 & 0xFF) != 0)
        Call(ctx, base, sub_82168618, surfaces::kDepthStencilMultisample);
    else
    {
        Call(ctx, base, sub_82168618, surfaces::kNone);
        // Move it a little towards the camera, by an amount that depends on how depths are stored
        const uint32_t storedOtherWay = Load8(0x828C46BC);
        const double amount = Real(0x828C46D0), scale = storedOtherWay != 0 ? Real(0x82032938) : Real(kOne);
        if (Load32(kBiasKind) != 2 || storedOtherWay != Load8(kBias))
        {
            Store8(kBias, storedOtherWay);
            Store32(kBiasKind, 2);
            Call(ctx, base, sub_821689E8, Load32(kDevice), 0u);
            // Both functions want the float's bits in a whole number's register
            const uint32_t bits = frame.Address(0);
            StoreFloat(bits, Single(amount * scale));
            StoreFloat(bits + 4, Single(amount * scale));
            Call(ctx, base, sub_82168A58, Load32(kDevice), Load32(bits));
            Call(ctx, base, sub_82168B00, Load32(kDevice), Load32(bits + 4));
        }
    }
    // Only one picture to draw into
    Call(ctx, base, sub_8214C8A8, 0u, surfaces::kDistortion);
    for (uint32_t i = 1; i < 4; ++i)
        Call(ctx, base, sub_8214C8A8, i, surfaces::kNone);
    // The middle of the values is "nothing is bent". Then the rectangle
    const uint32_t color = frame.Address(16);
    StoreFloat(color, Real(0x82022BA0));
    StoreFloat(color + 4, Real(0x82022BA0));
    StoreFloat(color + 8, Real(kZero));
    StoreFloat(color + 12, Real(kZero));
    ctx.f1.f64 = Real(kZero);
    // Fill it, and tell the chip about the rectangle
    Call(ctx, base, sub_82168D98, 1u, color, ctx.r5.u32, 0u);
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, sub_82151DF0, part);
    return Call(ctx, base, sub_82152178, part);
})

// Where would an AI character stand and look if it used a place, and how well could it shoot from there?
//   In:  r3 the character, or NONE for just the place; r4 how; r6 the place; r7 for the called function; r8 where to put the
//        eyes' position, or 0; r9 where to put the direction, or 0; on the stack where to put how good it is, or 0
//   Out: r3 1 if it can stand there
// (name unconfirmed)
H3_REPLACE_INT(8252A1E8, actor_test_place, {
    const uint32_t handle = ctx.r3.u32, how = ctx.r4.u32, place = ctx.r6.u32, more = ctx.r7.u32;
    const uint32_t eyesOut = ctx.r8.u32, directionOut = ctx.r9.u32, goodOut = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 288);
    uint32_t eyes = place, room = frame.Address(160);
    if (handle != kNone)
    {
        // Where will its eyes be? The unit knows, with all its parts
        if (!True(Call(ctx, base, sub_8252A068, Load32(Actor(ctx, handle) + 20), how, 84u, place, more, frame.Address(0))))
            return 0;
        eyes = frame.Address(40);
        room = frame.Address(64);
    }
    if (eyesOut != 0)
        Copy(eyesOut, eyes, 12);
    if (directionOut == 0 && goodOut == 0)
        return 1;
    // What is there in front of it?
    Store16(room + 32, kNone);
    ctx.f1.f64 = Real(kHalf);
    const uint32_t good = Call(ctx, base, sub_8251B658, eyes, 0x8203AAE4u, directionOut, room);
    if (goodOut != 0)
        Store32(goodOut, good);
    return 1;
})

// Sends all texture settings that have changed to the graphics chip. Settings that lie side by side go into one command.
//   In:  r3 the chip's state (+48 where the next command goes, +52 and +56 where the room ends); r4 one bit for each texture that
//        has changed, from the highest bit on
// (name unconfirmed)
H3_REPLACE_INT(8214FCC8, device_send_texture_settings, {
    constexpr uint32_t kWords = 6;  // a texture's settings
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    uint32_t result = device, place = Load32(device + 48), settings = device + 1148, chipRegister = 0x4800;
    bool byCall;
    do
    {
        // Go to the next one that has changed, and count how many follow directly
        const uint32_t skip = uint32_t(std::countl_zero(changed));
        changed = ShiftLeft64(changed, skip);
        chipRegister += skip * kWords;
        settings += skip * kWords * 4;
        const uint32_t run = uint32_t(std::countl_zero(~changed)), words = run * kWords;
        byCall = place + (words + 5) * 4 >= Load32(device + 52);
        if (byCall)
        {
            // Not enough room: this function gets more
            place = result = Call(ctx, base, sub_8217A6C0, device, place, chipRegister, settings, words, kWords);
            settings += words * 4;
            changed = ShiftLeft64(changed, run);
        }
        else
        {
            // An empty command, if needed, so that the settings begin at a multiple of 8
            Store32(place + 4, 0x80000000);
            place += place & 7;
            // How many words, and where in the chip they go
            place += 4;
            Store32(place, (words - 1) << 16 | chipRegister);
            for (uint32_t i = 0; i < run; ++i)
            {
                for (uint32_t k = 4; k < 28; k += 8)
                    Store64(place + k, Load64(settings + k));
                settings += kWords * 4;
                place += kWords * 4;
                changed <<= 1;
            }
        }
        chipRegister += words;
    } while (changed != 0);
    // At the end a command that makes the chip read them again
    if (byCall)
    {
        Store32(device + 48, place);
        if (place > Load32(device + 56))
            place = result = Call(ctx, base, sub_82147618, device);
        Store32(place + 4, 0x25000);
        for (uint32_t i = 8; i < 20; i += 4)
            Store32(place + i, 0);
        Store32(device + 48, place + 16);
    }
    else
    {
        Store32(device + 48, place + 16);
        for (uint32_t i = 4; i < 20; i += 8)
        {
            Store32(place + i, 0x25000);
            Store32(place + i + 4, 0);
        }
    }
    return result;
})
