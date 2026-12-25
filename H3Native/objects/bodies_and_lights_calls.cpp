// Medium-sized functions from many places: objects that are switched on and off, weapons and vehicles in the hands of characters,
// the physics' lists, and the graphics chip's commands and states.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/depth_drawing.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/graphics_names.h"
#include "types/motor_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82082070);  // csstrncpy
PPC_EXTERN_FUNC(sub_82089550);  // user_interface_shared_globals_get
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209A6A8);
PPC_EXTERN_FUNC(sub_8209E200);  // material_flags_get_stages
PPC_EXTERN_FUNC(sub_820A5A00);
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
PPC_EXTERN_FUNC(sub_820B0D20);
PPC_EXTERN_FUNC(sub_820BAB88);
PPC_EXTERN_FUNC(sub_820BF368);  // unit_get_head_position
PPC_EXTERN_FUNC(sub_820C04A8);
PPC_EXTERN_FUNC(sub_820CA7F0);
PPC_EXTERN_FUNC(sub_820D4F60);
PPC_EXTERN_FUNC(sub_820D5040);  // squad_actors_iterator_next
PPC_EXTERN_FUNC(sub_820D5140);  // actor_find_command_script
PPC_EXTERN_FUNC(sub_820E3120);  // object_header_block_allocate
PPC_EXTERN_FUNC(sub_820E9AD8);  // body_store_positions
PPC_EXTERN_FUNC(sub_820F83A8);
PPC_EXTERN_FUNC(sub_820FC560);
PPC_EXTERN_FUNC(sub_820FC768);  // object_root_has_flag_40
PPC_EXTERN_FUNC(sub_820FC838);  // object_refresh_clusters
PPC_EXTERN_FUNC(sub_82100858);
PPC_EXTERN_FUNC(sub_82104E40);  // havok_body_get_index
PPC_EXTERN_FUNC(sub_82106B50);
PPC_EXTERN_FUNC(sub_82112470);  // object_is_affected_by_phantom_volumes
PPC_EXTERN_FUNC(sub_82122D90);  // structure_summary_get
PPC_EXTERN_FUNC(sub_82138C90);
PPC_EXTERN_FUNC(sub_82138CA0);
PPC_EXTERN_FUNC(sub_82138D20);
PPC_EXTERN_FUNC(sub_82138F38);  // slot_clear
PPC_EXTERN_FUNC(sub_82139010);
PPC_EXTERN_FUNC(sub_8213D038);
PPC_EXTERN_FUNC(sub_82145ED8);
PPC_EXTERN_FUNC(sub_82147618);
PPC_EXTERN_FUNC(sub_82147718);
PPC_EXTERN_FUNC(sub_821478D8);
PPC_EXTERN_FUNC(sub_82147C60);
PPC_EXTERN_FUNC(sub_82147FD0);
PPC_EXTERN_FUNC(sub_8214A218);  // particle_get_distance_fade
PPC_EXTERN_FUNC(sub_8214A410);
PPC_EXTERN_FUNC(sub_8214BC18);
PPC_EXTERN_FUNC(sub_8214BCF0);  // effect_inputs_update
PPC_EXTERN_FUNC(sub_8214BDD8);
PPC_EXTERN_FUNC(sub_8214C5C8);
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214CE18);  // device_set_color_write_mask_0
PPC_EXTERN_FUNC(sub_8214D878);
PPC_EXTERN_FUNC(sub_8214EA28);
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_821538E0);
PPC_EXTERN_FUNC(sub_82153E00);
PPC_EXTERN_FUNC(sub_82160D08);
PPC_EXTERN_FUNC(sub_82160E98);
PPC_EXTERN_FUNC(sub_821655F0);
PPC_EXTERN_FUNC(sub_82168258);
PPC_EXTERN_FUNC(sub_82168618);
PPC_EXTERN_FUNC(sub_82168B98);  // device_set_blend_enable
PPC_EXTERN_FUNC(sub_8216CA48);
PPC_EXTERN_FUNC(sub_8216DCB0);
PPC_EXTERN_FUNC(sub_8216E020);
PPC_EXTERN_FUNC(sub_8216EC10);
PPC_EXTERN_FUNC(sub_8216EDB0);
PPC_EXTERN_FUNC(sub_82170020);  // render_globals_reset
PPC_EXTERN_FUNC(sub_82170958);
PPC_EXTERN_FUNC(sub_82170A18);
PPC_EXTERN_FUNC(sub_82172B88);  // render_reset_debug_state
PPC_EXTERN_FUNC(sub_82172C48);
PPC_EXTERN_FUNC(sub_82175948);
PPC_EXTERN_FUNC(sub_82180618);  // shader_constants_reset_fog
PPC_EXTERN_FUNC(sub_821BB850);  // object_update_fixed_state
PPC_EXTERN_FUNC(sub_821BBF08);  // object_take_out_of_physics
PPC_EXTERN_FUNC(sub_821F7DF8);  // looping_sound_chain_next
PPC_EXTERN_FUNC(sub_821FDA88);
PPC_EXTERN_FUNC(sub_821FE310);
PPC_EXTERN_FUNC(sub_822210E8);  // bitstream_reset
PPC_EXTERN_FUNC(sub_822420E0);
PPC_EXTERN_FUNC(sub_82242238);
PPC_EXTERN_FUNC(sub_82250708);
PPC_EXTERN_FUNC(sub_82250980);
PPC_EXTERN_FUNC(sub_82250AC0);
PPC_EXTERN_FUNC(sub_82251170);
PPC_EXTERN_FUNC(sub_82251BE0);
PPC_EXTERN_FUNC(sub_82259970);
PPC_EXTERN_FUNC(sub_8227F118);  // file_stream_read_all
PPC_EXTERN_FUNC(sub_8228DBC0);
PPC_EXTERN_FUNC(sub_8228DC28);
PPC_EXTERN_FUNC(sub_822B1610);
PPC_EXTERN_FUNC(sub_82318760);
PPC_EXTERN_FUNC(sub_8231A950);
PPC_EXTERN_FUNC(sub_8231ABC8);
PPC_EXTERN_FUNC(sub_8231AC78);
PPC_EXTERN_FUNC(sub_8231ACF8);  // object_wake_physics
PPC_EXTERN_FUNC(sub_8231C2A0);
PPC_EXTERN_FUNC(sub_8231FBA0);
PPC_EXTERN_FUNC(sub_823322B0);  // definition_block_element_get
PPC_EXTERN_FUNC(sub_823459E8);  // biped_launch_point_get
PPC_EXTERN_FUNC(sub_8234AC10);  // weapon_tick_byte_set
PPC_EXTERN_FUNC(sub_8234BA40);  // object_get_model_source
PPC_EXTERN_FUNC(sub_8234E188);
PPC_EXTERN_FUNC(sub_8234E2F8);  // weapon_trigger_reset
PPC_EXTERN_FUNC(sub_823503E8);
PPC_EXTERN_FUNC(sub_82350F90);  // weapon_has_infinite_ammo
PPC_EXTERN_FUNC(sub_82353C28);
PPC_EXTERN_FUNC(sub_82354EE0);
PPC_EXTERN_FUNC(sub_82362988);
PPC_EXTERN_FUNC(sub_82362A08);
PPC_EXTERN_FUNC(sub_8236D508);
PPC_EXTERN_FUNC(sub_82380C30);
PPC_EXTERN_FUNC(sub_82380DA8);
PPC_EXTERN_FUNC(sub_823A9FD8);
PPC_EXTERN_FUNC(sub_823AA930);  // unit_mark_parent_weapon_slot
PPC_EXTERN_FUNC(sub_824116C0);
PPC_EXTERN_FUNC(sub_82469638);
PPC_EXTERN_FUNC(sub_82477D50);
PPC_EXTERN_FUNC(sub_82477E90);
PPC_EXTERN_FUNC(sub_824A0C28);
PPC_EXTERN_FUNC(sub_825129A0);
PPC_EXTERN_FUNC(sub_8251E3B0);
PPC_EXTERN_FUNC(sub_8251E920);
PPC_EXTERN_FUNC(sub_82524D80);
PPC_EXTERN_FUNC(sub_82564510);
PPC_EXTERN_FUNC(sub_8258E5C0);
PPC_EXTERN_FUNC(sub_825A4E88);
PPC_EXTERN_FUNC(sub_825A7860);
PPC_EXTERN_FUNC(sub_8260C210);

namespace
{
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kScriptThreads = 108;    // slot: the threads that run the level's scripts, 1316 bytes each
    constexpr uint32_t kObjectState = 176;       // slot: {something runs, .., +4 how many objects count as active}
    constexpr uint32_t kLevel = 0x827CFF08;      // the address of the level's main data
    constexpr uint32_t kTargetKind = 0x828C46AC; // {the light is split into two pictures, .., +3 what was set up last, ...}
    constexpr uint32_t kPhysicsBodies = 0x828C425C;  // the address of the table of all bodies that the physics know, 144 bytes each

    // Milliseconds since the console was switched on, or a time that was set by hand
    uint32_t Milliseconds(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kSetByHand = 0x828C447C;  // {whether, .., +4 the time}
        return Load8(kSetByHand) != 0 ? Load32(kSetByHand + 4) : Call(ctx, base, sub_82080608);
    }

    // The script functions unit_lower_weapon and unit_raise_weapon: a character lowers or raises its weapon.
    //   The arguments are {the character, how many ticks that takes}. `tellObject` does it for the character that others see. `view`
    //   does it for the weapon that the player sees in front of the eyes, when the character is a player on this console
    template <typename View>
    uint32_t MoveWeaponForScript(PPCContext& ctx, uint8_t* base, GuestFunction tellObject, View view)
    {
        constexpr uint32_t kTicksToSeconds = 0x8202AED4;
        const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
        // The arguments aren't ready: the thread works them out first, and then comes back here
        if (arguments == 0)
            return 0;
        const uint32_t object = Load32(arguments);
        const int32_t ticks = Short(arguments + 4);
        if (object != kNone)
        {
            // Scripts count in ticks, the animation in seconds
            ctx.f1.f64 = Single(Single(double(ticks)) * Real(kTicksToSeconds));
            Call(ctx, base, tellObject, object);
            constexpr uint32_t kViews = 728, kViewSize = 9264;  // one for each of the four who can play on one console
            const uint32_t views = TlsSlot(ctx, kViews);
            for (uint32_t i = 0; i < 4; ++i)
                if (Load32(views + i * kViewSize + 4) == object)
                {
                    view(i, uint32_t(ticks), views + i * kViewSize);
                    break;
                }
        }
        return Call(ctx, base, sub_820AB8A0, threadId, 0u);
    }
}

// Reads one tick from a saved film: what every player did in it (see player_action_is_valid) and what else came from outside. The
// game
// works out all the rest again.
//   In:  r3 the film: +0x1000C how many ticks were read; r4 the piece of it {.., +4 how many bytes}; r5 where to put the tick,
//        5288 bytes
//   Out: r3 = 1 it was all right
// (name unconfirmed)
H3_REPLACE_INT(8227E590, saved_film_read_tick, {
    const uint32_t film = ctx.r3.u32, piece = ctx.r4.u32, out = ctx.r5.u32, size = Load32(piece + 4);
    // Never believe a size that comes from a file: too much would write over other things
    if (int32_t(size) <= 0 || size > 0x10000)
        return 0;
    GuestFrame frame(ctx, base, 65744);
    const uint32_t reader = frame.Address(0), bytes = frame.Address(160);
    // Collect the bytes, in the right order
    if (!True(Call(ctx, base, sub_8227F118, film, bytes, size)))
        return 0;
    // Prepare to read them bit by bit
    Store32(reader + 12, 1);
    Store32(reader + 8, size);
    Store32(reader + 4, bytes + size);
    Store32(reader, bytes);
    Call(ctx, base, sub_822210E8, reader, 0u);
    Call(ctx, base, sub_8258E5C0, out, 0u, 5288u);
    Call(ctx, base, sub_822210E8, reader, 3u);  // from now on it is read
    // The tick itself. It may still make no sense
    if (!True(Call(ctx, base, sub_820A5A00, reader, out)))
        return 0;
    const uint32_t count = film + 0x1000C;
    Store32(count, Load32(count) + 1);
    return 1;
})

// Hides an object or shows it again, for the game and for the picture.
//   In:  r3 object; r4 = 1 hide
//   Out: r3 is what the last function leaves, or the object when nothing changes
// (name unconfirmed)
H3_REPLACE_INT(8231BB18, object_set_hidden, {
    constexpr uint32_t kIsHidden = 1;
    const uint32_t object = ctx.r3.u32, bits = Data(ctx, object) + 4;
    const bool hide = True(ctx.r4.u32);
    // It is so already
    if (((Load32(bits) & kIsHidden) != 0) == hide)
        return object;
    // When it is shown, the bit goes first; when it is hidden, the bit comes last
    if (!hide)
        Store32(bits, Load32(bits) & ~kIsHidden);
    // Can it be seen at all? Then the picture must know: its lights and shadows go or come as well
    if (True(Call(ctx, base, sub_820FC768, object)))
        Call(ctx, base, sub_8231FBA0, object, hide ? 1u : 0u, hide ? 0u : 1u, 0u, 0u);
    if (hide)
        Store32(bits, Load32(bits) | kIsHidden);
    return Call(ctx, base, sub_820FC838, object);
})

// Finds what a character could take or use: something that the look from the eyes hits.
//   In:  r3 character: +1124 where it is; r4 to r6 are passed on; r7 to r10 and the ninth value where to put what was found: a small
//        number and four handles
//   Out: r3 = 1 something was found
// (name unconfirmed)
H3_REPLACE_INT(82345C58, unit_find_usable, {
    constexpr uint32_t kReach = 0x820242D8;
    const uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32, kindOut = ctx.r7.u32, out1 = ctx.r8.u32,
                   out2 = ctx.r9.u32, out3 = ctx.r10.u32, out4 = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 176);
    const uint32_t from = frame.Address(48), to = frame.Address(64);
    Copy(from, Data(ctx, object) + 1124, 12);
    uint32_t found = 0;
    // From the eyes to where the character looks
    if (True(Call(ctx, base, sub_823459E8, object, from, to)))
    {
        // Values nine to thirteen go on the stack
        Store32(frame.Address(36), out4);
        Store32(frame.Address(28), out3);
        Store32(frame.Address(20), out2);
        Store32(frame.Address(12), out1);
        Store32(frame.Address(4), kindOut);
        ctx.f1.f64 = Real(kReach);
        found = Call(ctx, base, sub_820CA7F0, object, a, b, 0u, from, to, c, 0u);
    }
    // The called function has stored what it is
    if (True(found))
        return found;
    // Nothing: say so in every one of them
    Store16(kindOut, 0xFFFF);
    Store32(out1, kNone);
    Store32(out3, kNone);
    Store32(out4, kNone);
    Store32(out2, kNone);
    return found;
})

// A weapon stops all that it does, and plays the animation for "put away".
//   In:  r3 weapon; r5 is passed on
//   Out: r3 = 1 there is such an animation
// (name unconfirmed)
H3_REPLACE_INT(8234A880, weapon_begin_put_away, {
    const uint32_t weapon = ctx.r3.u32, how = ctx.r5.u32, data = Data(ctx, weapon), kind = TagData(Load32(data));
    // All its triggers, then all its barrels
    for (int32_t i = 0; i < int32_t(Load32(kind + 1104)); ++i)
        Call(ctx, base, sub_8234E2F8, weapon, uint32_t(int32_t(int16_t(i))), 0u);
    for (int32_t i = 0; i < int32_t(Load32(kind + 1116)); ++i)
        Call(ctx, base, sub_82100858, weapon, uint32_t(int32_t(int16_t(i))), 0u);
    // Not every weapon has this animation
    if (!True(Call(ctx, base, sub_823503E8, weapon, 10u, how)))
        return 0;
    Store16(data + 386, Call(ctx, base, sub_821538E0, weapon, 39u, 1u));  // how long that takes
    return 1;
})

// Shows how many seconds are left before a match begins, and counts them down.
//   In:  r3 the part of the menu: +12 whose, +40 when the last second began, +44 how many are shown
//   Out: r3 is what the last function leaves, or the time
// (name unconfirmed)
H3_REPLACE_INT(823DF5B8, menu_countdown_update, {
    const uint32_t menu = ctx.r3.u32, lobby = Load32(Load32(menu + 12) + 80) + 0x60000 + 22404;
    const uint32_t beganAt = menu + 40, shown = menu + 44;
    // -1 = nothing is being counted
    const bool counts = (Load32(lobby + 40) & 1) != 0 && Load8(lobby + 64) != 0;
    const int32_t left = counts ? int32_t(Load32(lobby + 44)) : -1;
    uint32_t result = menu;
    // The count has changed (or begun): a new second begins now
    if (left != int32_t(Load32(shown)))
    {
        result = Milliseconds(ctx, base);
        Store32(beganAt, result);
        Store32(shown, uint32_t(left));
    }
    // Nothing to count
    if (left < 0)
        return result;
    const uint32_t began = Load32(beganAt);
    result = Milliseconds(ctx, base);
    // This second isn't over yet, or it was the last one
    if (int32_t(result - began) < 1000 || left <= 0)
        return result;
    // A second is over
    Store32(beganAt, Milliseconds(ctx, base));
    Store32(shown, uint32_t(left - 1));
    // Tell the lobby, so that all players see the same number
    return Call(ctx, base, sub_824116C0, lobby, 1u, uint32_t(left - 1), 0u, 0u);
})

// Lets a sound begin or end that goes on while something in the menu is so, but not too soon after the last change.
//   In:  r3 {what is now, what shall be: 1 = it sounds, .., +12 when it changed, +16 the sound, +20 when it ended}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208E108, menu_loop_sound_update, {
    constexpr uint32_t kTimes = 0x827BF87C;  // {.., +8 now}
    constexpr uint32_t kSounds = 4, kShallEnd = 2;
    const uint32_t state = ctx.r3.u32, sound = state + 16;
    // It is as it shall be
    if (Load32(state) == Load32(state + 4))
        return state;
    const uint32_t now = Load32(kTimes + 8);
    uint32_t result = state;
    // Not too soon: otherwise it would crackle when the player moves through the menu quickly
    if (Load32(state + 12) != 0)
    {
        result = Call(ctx, base, sub_824A0C28);  // how long to wait
        if (int32_t(now - Load32(state + 12)) <= int32_t(result))
            return result;
    }
    // It shall sound: which sound does the level have for this? Then start it
    if (Load32(state + 4) == 1)
    {
        result = Call(ctx, base, sub_82089550);
        if (result != 0)
            result = Load32(result + 60);
        if (result != 0 && result != kNone)
        {
            ctx.f1.f64 = Real(kOne);
            result = Call(ctx, base, sub_821FE310, result, kNone);
            Store32(sound, result);
        }
    }
    else if (Load32(sound) != kNone)
    {
        // It shall end. The sound itself fades out and goes
        const uint32_t bits = TlsElement(ctx, kSounds, Load32(sound), 28) + 4;
        Store16(bits, Load16(bits) | kShallEnd);
        Store32(sound, kNone);
        result = Call(ctx, base, sub_82080608);
        Store32(state + 20, result);
    }
    // Now it is so
    const uint32_t wanted = Load32(state + 4);
    Store32(state + 12, now);
    Store32(state, wanted);
    return result;
})

// A new vehicle: it has nobody inside, and its animations begin.
//   In:  r3 vehicle
//   Out: r3 = 1 it could be done
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(820DB830, vehicle_new, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), kind = TagData(Load32(data));
    // Without animations it can't be used
    if (Load32(TagData(Load32(kind + 64)) + 60) == kNone)
        return 0;
    // Nobody inside, nothing is happening
    Store32(data + 1280, kNone);
    Store32(data + 1284, kNone);
    Store32(data + 1276, kNone);
    Store32(data + 1288, 0);
    Store32(data + 1296, 0);
    Store32(data + 1300, 0);
    Call(ctx, base, sub_8258E5C0, data + 1304, kNone, 512u);
    // Its animations, and how it moves
    Call(ctx, base, sub_82353C28, object);
    Call(ctx, base, sub_8236D508, data + uint32_t(Short(data + 358)), object, h3::native::motor_states::kVehicle);
    // How much room its physics need: 44 bytes for each part
    const uint32_t size = uint32_t(int32_t(int16_t(Load32(kind + 976) * 44)));
    return True(Call(ctx, base, sub_820E3120, object, 1920u, size, 4u)) ? 1 : 0;
})

// Freezes an object, so that nothing moves it any more, or lets it go again.
//   In:  r3 object; r4 = 1 freeze
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(820FC388, object_set_frozen, {
    // Bits of +4 and of +172 of its data
    constexpr uint32_t kIsFrozen = 0x80, kIsAttached = 0x100, kHasPhysics = 0x80;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), bits = data + 4;
    uint32_t result = object;
    // Freeze: let it sleep, and take away all that could move it
    if (True(ctx.r4.u32))
    {
        result = Call(ctx, base, sub_82318760, object, 0u);
        if ((Load32(bits) & kIsAttached) != 0)
            result = Call(ctx, base, sub_8231ABC8, object, 1u);
        if ((Load32(data + 172) & kHasPhysics) != 0)
            result = Call(ctx, base, sub_8231AC78, object);
        Store32(bits, Load32(bits) | kIsFrozen);
        return result;
    }
    // Let it go again
    Store32(bits, Load32(bits) & ~kIsFrozen);
    if ((Load32(bits) & kIsAttached) != 0)
        return result;
    const uint32_t state = TlsSlot(ctx, kObjectState);
    // The level is just being loaded or ended
    if (state == 0 || Load8(state) == 0)
        return result;
    // Give it back to the physics, and wake it
    Call(ctx, base, sub_8231A950, object, 1u, 0u);
    return Call(ctx, base, sub_8231ACF8, object);
})

// Sends what is in the graphics chip's list of commands, and begins with a new part of the list.
//   In:  r3 device
//   Out: r3 where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(82147618, device_begin_command_part, {
    constexpr uint32_t kIsRecording = 0x80, kWasSent = 2;  // bits of +10940 and +10941
    constexpr uint32_t kSendEarly = 0x827C8F88;
    const uint32_t device = ctx.r3.u32, recording = device + 10940, sent = device + 10941;
    // When the commands are recorded for later, nothing is sent
    if (Load32(device + 13216) == 0 && (Load8(recording) & kIsRecording) == 0)
    {
        GuestFrame frame(ctx, base, 32);
        // Is there anything new? Then tell the chip to run that part
        const uint32_t sizeOut = frame.Address(0), startOut = frame.Address(4);
        Call(ctx, base, sub_82147718, device, startOut, sizeOut);
        const uint32_t size = Load32(sizeOut);
        const uint32_t place = size != 0 ? Call(ctx, base, sub_821478D8, device, 4u, 4u) : 0;
        if (place != 0)
            Call(ctx, base, sub_82147C60, device, place, Load32(startOut), size, 0u, device + 13352);
    }
    // Now a new part of the list
    Call(ctx, base, sub_82147FD0, device);
    // Let the chip begin before the picture is complete, once per picture: then it needn't wait at the end
    if ((Load8(recording) & kIsRecording) == 0 && Load32(kSendEarly) != 0 && (Load8(sent) & kWasSent) == 0)
    {
        Call(ctx, base, sub_82145ED8, device, Load32(device + 10908) - 2, 0u, 0u);
        Store8(sent, Load8(sent) | kWasSent);
    }
    return Load32(device + 48);
})

// Draws all parts of an effect: each emitter, and all particles of each.
//   In:  r3 effect: +20 the first emitter, +24 bits; f1 how much time has passed
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8214BB18, effect_draw_particles, {
    constexpr uint32_t kEmitters = 500, kParticles = 532, kWasDrawn = 8;
    constexpr uint32_t kFrameNumber = 0x828C4428;
    const uint32_t effect = ctx.r3.u32;
    const double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 128);
    const uint32_t state = frame.Address(0);  // {effect, emitter, particle, .., +48 a time, +52 what must be set anew, +56 picture}
    StoreFloat(state + 48, Real(kZero));
    for (uint32_t i = 0; i < 12; i += 4)
        Store32(state + i, 0);
    // Nothing is set yet, so all of it has to be set the first time
    Store32(state + 52, 512);
    Store32(state + 56, Load32(kFrameNumber));
    uint32_t result = Call(ctx, base, sub_8214BC18, state, effect);
    for (uint32_t next = Load32(effect + 20); next != kNone;)
    {
        const uint32_t emitter = TlsElement(ctx, kEmitters, next, 44);
        // Another emitter: other textures and numbers
        if (emitter != Load32(state + 4))
        {
            Store32(state + 4, emitter);
            result = Call(ctx, base, sub_8214BCF0, state, 0u);
        }
        for (uint32_t i = Load32(emitter + 12); i != kNone;)
        {
            const uint32_t particle = TlsElement(ctx, kParticles, i, 52);
            ctx.f1.f64 = seconds;
            result = Call(ctx, base, sub_8214BDD8, particle, 0u, state);
            i = Load32(particle + 4);
        }
        next = Load32(emitter + 4);
    }
    // Remember that it could be seen. Effects that nobody sees may take fewer steps
    Store16(effect + 24, Load16(effect + 24) | kWasDrawn);
    return result;
})

// Says outside of which area nothing is drawn.
//   In:  r3 device: +12640 the window {left, top, width, height}, +11848 = 1 the area counts; r4 the area {left, top, right, bottom}
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82152228, device_set_scissor, {
    const uint32_t device = ctx.r3.u32, area = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t left = int32_t(Load32(area)), top = int32_t(Load32(area + 4)), right = int32_t(Load32(area + 8)),
                  bottom = int32_t(Load32(area + 12));
    // The window itself, in whole points
    int32_t x = int32_t(Real(device + 12640)), y = int32_t(Real(device + 12644));
    int32_t x2 = int32_t(uint32_t(int32_t(Real(device + 12648))) + uint32_t(x));
    int32_t y2 = int32_t(uint32_t(int32_t(Real(device + 12652))) + uint32_t(y));
    // Remember the area, even if it doesn't count now
    Copy(device + 12668, area, 16);
    if (Load32(device + 11848) != 0)
    {
        // Only what is inside of both
        x = std::max(x, left);
        y = std::max(y, top);
        x2 = std::min(x2, right);
        y2 = std::min(y2, bottom);
    }
    // Two numbers of 15 bits in each word; the other two bits stay
    constexpr uint32_t kOthers = 0x80008000;
    const auto Pack = [](uint32_t old, int32_t low, int32_t high) {
        return (old & kOthers) | (uint32_t(high) << 16 & 0x7FFF0000) | (uint32_t(low) & 0x7FFF);
    };
    // Tell the chip the two corners
    const uint32_t from = Pack(Load32(device + 10436), x, y), to = Pack(Load32(device + 10440), x2, y2);
    Store32(device + 10436, from);
    Store32(device + 10440, to);
    return Call(ctx, base, sub_8214C5C8, device, uint32_t(x), uint32_t(y), uint32_t(x2), uint32_t(y2));
})

// Draws the models with their light: everything that isn't transparent.
//   In:  r3 is passed on
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821798D0, scene_draw_solid, {
    constexpr uint32_t kUseDepthFirst = 0x8272CD3A, kHidesByDepth = 0x8272CB03, kKeepDepth = 0x828C482D,
                       kSavedDepth = 0x8281DAB8, kNoSecond = 0x828C482E, kHasSecond = 0x828C482F, kQueries = 0x830F5D70;
    const uint32_t view = ctx.r3.u32;
    Call(ctx, base, sub_82168258, Load8(kUseDepthFirst) != 0 ? 1u : 0u);
    // Numbers for the shaders that are the same for all models
    Call(ctx, base, sub_82175948, 1u);
    Call(ctx, base, sub_82175948, 2u);
    // Points that lie behind others needn't be drawn: set the chip up for that
    if (Load8(kHidesByDepth) != 0)
    {
        if (Load8(kKeepDepth) == 0 && Load32(kSavedDepth) != 0)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kSavedDepth, 0);
            Call(ctx, base, sub_82168B98, device, 0u);
        }
        Call(ctx, base, sub_82170958, kQueries);
    }
    // Compare with what is there, and write colors
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 2u);
    Call(ctx, base, sub_8214CE18, Load32(kDevice), 15u);
    Store8(kHasSecond, Load8(kNoSecond) == 0 ? 1 : 0);
    // Now draw them: the first call does most of them, the others what is left
    Call(ctx, base, sub_82170A18, 8u, view);
    Call(ctx, base, sub_82172B88);
    Call(ctx, base, sub_82172C48, 5u);
    return Call(ctx, base, sub_82469638, 5u);
})

// Chooses the colors that the whole picture is changed with, for example for the night or for a cutscene.
//   In:  r3 which one of the level's
//   Out: r3 is what the last function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8217BD18, screen_choose_colors, {
    constexpr uint32_t kChosen = 0x82745CB4, kView = 0x828C46DC;
    const uint32_t which = ctx.r3.u32;
    // They are chosen already
    if (Load32(kChosen) == which)
        return which;
    const uint32_t tag = Load32(Load32(kLevel) + 1756), all = tag != kNone ? TagData(tag) : 0;
    const int32_t count = tag != kNone ? int32_t(Load32(all + 52)) : 0;
    const uint32_t colors = int32_t(which) >= 0 && int32_t(which) < count ? Load32(all + 56) + which * 164 : 0;
    // The level has no such colors: back to the usual ones
    if (colors == 0)
        return Call(ctx, base, sub_82180618);
    GuestFrame frame(ctx, base, 160);
    const uint32_t cluster = frame.Address(0), settings = frame.Address(16);
    Store32(kChosen, which);
    // Begin with nothing, then take the level's colors for the place where the camera is
    Store8(settings, 0);
    Call(ctx, base, sub_8258E5C0, settings + 4, 0u, 120u);
    Call(ctx, base, sub_82153E00, Load32(kView), cluster);
    const uint32_t where = Load16(cluster);
    ctx.f1.f64 = Real(kOne);
    Call(ctx, base, sub_821655F0, where, colors, settings);
    return Call(ctx, base, sub_8216CA48, settings, 1u, 1u);
})

// Prepares a store that hands out pieces of one large block of memory, and forgets what was in it.
//   In:  r3 store: +0 its name, +32 how many pieces, +36 how large each, +42 bits, +64 a number, +68 the pieces, +72 one bit for each
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821EC580, piece_store_reset, {
    constexpr uint32_t kFillWithRubbish = 8, kRubbish = 186;  // so that a mistake is found sooner
    const uint32_t store = ctx.r3.u32, mark = store + 64;
    // Nothing is in use
    for (const uint32_t i : {56, 60, 52})
        Store32(store + i, 0);
    // The first two letters of the name are the number that new handles begin with
    Call(ctx, base, sub_82082070, mark, store, 2u);
    // Turned around, and with the highest bit set, so that it is never 0
    const uint32_t letters = Load16(mark), number = (letters >> 8 | letters << 8) | 0x8000;
    Store16(mark, number);
    Store16(mark + 2, ~number | 0x8000);
    if ((Load16(store + 42) & kFillWithRubbish) != 0)
        Call(ctx, base, sub_8258E5C0, Load32(store + 68), kRubbish, Load32(store + 36) * Load32(store + 32));
    // 0 at the beginning of a piece means that it is free
    for (int32_t i = 0; i < int32_t(Load32(store + 32)); ++i)
        Store16(Load32(store + 68) + Load32(store + 36) * uint32_t(i), 0);
    // The bits as well, rounded up to whole words
    const uint32_t words = uint32_t(int32_t(Load32(store + 32) + 31) >> 5);
    return Call(ctx, base, sub_8258E5C0, Load32(store + 72), 0u, words * 4);
})

// Lets a sound and all that belong to it fade away.
//   In:  f1 how long, in seconds; r6 the first sound
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821F8D30, sounds_begin_fade, {
    constexpr uint32_t kSounds = 0x827D1F0C;       // the address of the table of all sounds, 192 bytes each
    constexpr uint32_t kSecondsToTime = 0x820336F0;
    constexpr uint32_t kIsFading = 0x80, kSilence = 0xC2800000;  // -64 decibels, as a float's bits
    const uint32_t first = ctx.r6.u32;
    const double seconds = ctx.f1.f64;
    if (first == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);  // {the first, this one, how many}
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(search, first);
    Store32(search + 4, first);
    Store32(search + 8, 0);
    uint32_t more;
    // Go through the first sound and all that hang on it
    while (True(more = Call(ctx, base, sub_821F7DF8, search)))
    {
        const uint32_t sound = Load32(search + 4), entry = Element(Load32(kSounds), sound, 192);
        // It isn't playing yet
        if (Load8(entry + 2) != 2 || sound == kNone)
            continue;
        // One that fades already goes on from how loud it is now
        Store32(entry + 180, (Load16(entry + 4) & kIsFading) != 0 ? Call(ctx, base, sub_8213D038, sound) : kSilence);
        Store8(entry + 178, 1);
        Store32(entry + 184, kNone);
        Store32(entry + 188, uint32_t(int32_t(Single(seconds * Real(kSecondsToTime)))));
        Store16(entry + 4, Load16(entry + 4) | kIsFading);
    }
    return more;
})

// Goes on with the lines that are said one after the other: when the pause is over, the next one begins.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8228DD08, announcer_update, {
    constexpr uint32_t kQueue = 0x827F1958;  // {which line, its sound, .., +12 it was said, +14 how long until then, .., +176 how many}
    constexpr uint32_t kNoPlace = 0x8203602C;
    // First throw away what is too old
    const uint32_t result = Call(ctx, base, sub_8228DC28);
    // Nothing waits
    if (Load32(kQueue + 176) == 0)
        return result;
    const int32_t wait = Short(kQueue + 14);
    // The first one has begun: when it is said, the next one moves up
    if (wait < 0)
        return Load8(kQueue + 12) == 0 ? Call(ctx, base, sub_8228DBC0, 0u) : result;
    Store16(kQueue + 14, uint32_t(wait - 1));
    // The pause isn't over
    if (wait != 0)
        return result;
    uint32_t sound = kNone;
    if (const uint32_t line = Load32(kQueue); line != kNone)
    {
        GuestFrame frame(ctx, base, 128);
        const uint32_t how = frame.Address(0);  // {two bytes, two bits, how loud, a place, ...}
        Store32(how + 80, kNone);
        Store32(how + 76, kNone);
        Store32(how + 84, kNoPlace);
        StoreFloat(how + 4, Real(kOne));
        Store32(how + 96, 0);
        Store8(how + 2, 0);
        Store16(how, 0);
        Store8(how + 3, 0);
        for (const uint32_t i : {8, 88, 92})
            Store32(how + i, 0);
        sound = Call(ctx, base, sub_821FDA88, line, how);
    }
    // Remember the sound, and that this line was said
    Store32(kQueue + 4, sound);
    if (sound != kNone)
        Store8(kQueue + 12, 1);
    return sound;
})

// Each tick while a character uses its equipment (a bubble shield, for example): goes on to the next step, when this one is over.
//   In:  r3 character: +362 where that part of its data is {.., +6 which step, .., +8 how many ticks, +9 how many it takes}
//   Out: r3 = 1 it still goes on
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(82381688, action_equipment_update, {
    constexpr int32_t kWaits = 1, kMoves = 2, kEnds = 3;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), state = data + uint32_t(Short(data + 362));
    const int32_t ticks = int8_t(Load8(state + 8) + 1), step = Byte(state + 6);
    Store8(state + 8, uint32_t(ticks));
    // Each step has its own length: first two ticks, then as many as the way takes, then until the animation is over
    if (step == kWaits && ticks >= 2)
        Call(ctx, base, sub_82380C30, object, 0u);
    else if (step == kMoves && ticks >= Byte(state + 9))
        Call(ctx, base, sub_82380DA8, object, 0u, 0u, 0u);
    else if (step == kEnds && !True(Call(ctx, base, sub_82354EE0, object, 35u)))  // the animation is over
    {
        Call(ctx, base, sub_82380DA8, object, 1u, 0u, 0u);
        Store8(state + 6, 0);
        return 0;
    }
    return 1;
})

// Draws triangles that only change how far away the picture's points are.
//   In:  r3 the points, 20 bytes each; r4 how many triangles
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82459950, device_draw_depth_triangles, {
    const uint32_t points = ctx.r3.u32, count = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_825A4E88, Load32(kDevice), 0u);
    // Write only how far away things are: no colors
    PrepareDepthDrawing(ctx, base);
    Call(ctx, base, sub_8214EA28, Load32(kDevice), 0u);
    Call(ctx, base, sub_8216E020, Load32(kDevice), 4u, count * 3, points, 20u);
    // Compare with what is there again, as usual
    return Call(ctx, base, sub_825A4E88, Load32(kDevice), 2u);
})

// Gives an AI character a vehicle to think of as its own, and tells everything that hangs on that vehicle.
//   In:  r3 character: +24 its vehicle; r4 the vehicle {.., +4 whose, .., +24 the first object}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82524C80, actor_claim_vehicle, {
    constexpr uint32_t kVehicles = 292;
    const uint32_t actor = ctx.r3.u32, vehicle = ctx.r4.u32, own = Actor(ctx, actor) + 24;
    const uint32_t owner = TlsElement(ctx, kVehicles, vehicle, 52) + 4;
    // It has this one already
    if (Load32(own) == vehicle)
        return actor;
    // It gives up its old one, and the vehicle's old owner gives up this one
    if (Load32(own) != kNone)
        Call(ctx, base, sub_82524D80, actor);
    uint32_t result = Load32(owner);
    if (result != kNone)
        result = Call(ctx, base, sub_82524D80, result);
    // Both know each other now
    Store32(own, vehicle);
    Store32(owner, actor);
    // The objects that belong to it are in a list: each has to know whose it is
    for (uint32_t object = Load32(TlsElement(ctx, kVehicles, vehicle, 52) + 24); object != kNone;)
    {
        const uint32_t data = Data(ctx, object), offset = uint32_t(Short(data + 374)), part = offset + data;
        const bool counts = Load32(data + 368) == 0 && part != 0;
        object = counts ? Load32(part + 12) : kNone;
        if (counts)
            Store32(part + 4, actor);
    }
    return result;
})

// Where does an AI character's shot go, if it shoots now?
//   In:  r3 character: +20 its body, +844 where it looks, +912 a vehicle's gun; r5 where to put the direction
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(820BF268, actor_get_shot_direction, {
    const uint32_t data = Actor(ctx, ctx.r3.u32), out = ctx.r5.u32, body = data + 20;
    GuestFrame frame(ctx, base, 48);
    const uint32_t direction = frame.Address(0);
    uint32_t result = Call(ctx, base, sub_820BF368, Load32(body), direction);
    // An animation can say it; otherwise it is where the character looks
    Copy(out, True(result) ? direction : data + 844, 12);
    const uint32_t up = Load32(True(result) ? direction + 8 : data + 852);
    const uint32_t vehicle = Load32(data + 912);
    // It doesn't use a vehicle's gun
    if (vehicle == kNone)
        return result;
    if (const uint32_t object = Load32(body); object != kNone)
        if (const uint32_t bodyData = Data(ctx, object); bodyData != 0 && Load32(bodyData + 16) == vehicle)
        {
            // The body sits in it: the direction turns with the vehicle, but not up or down
            result = Call(ctx, base, sub_8209A080, vehicle, out);
            Store32(out + 8, up);
            return result;
        }
    // It isn't inside: ask the gun itself, or else take the character's eyes
    result = Call(ctx, base, sub_820C04A8, vehicle, 1u, out);
    return True(result) ? result : Call(ctx, base, sub_8209A6A8, Load32(body), out);
})

// Tells the physics that two bodies touch, for the part of a body that keeps a list of such contacts.
//   In:  r3 where to put the answer {which list, which contact}; r4 body {.., +4 bits, +8 object, .., +32 the lists, 72 bytes each}; r5
//        and r7 to r10, f1, f2 what touches where; then on the stack: the other body, a handle, .., two numbers
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82106A50, body_add_contact, {
    constexpr uint32_t kNoAnswer = 0x82033794, kKeepsContacts = 1, kIsQuiet = 0x100;
    const uint32_t out = ctx.r3.u32, body = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32,
                   e = ctx.r9.u32, f = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t bits = Load32(body + 4);
    // "No contact", until there is one
    Store32(out, Load32(kNoAnswer));
    // This body doesn't want to know
    if ((bits & kKeepsContacts) == 0)
        return out;
    const uint32_t other = Load32(stack + 84), handle = Load32(stack + 92), number1 = Load16(stack + 118),
                   number2 = Load16(stack + 126);
    // Each kind of other body has its own list
    const uint32_t which = Call(ctx, base, sub_82104E40, other);
    // Only characters are heard when they touch something
    const uint32_t type = Load8(ObjectEntry(ctx, Load32(body + 8)) + 3);
    const bool isHeard = (type & 63) == 0 && (bits & kIsQuiet) == 0;
    GuestFrame frame(ctx, base, 128);
    Store32(frame.Address(4), other);
    Store16(frame.Address(46), number2);
    Store16(frame.Address(38), number1);
    Store32(frame.Address(12), handle);
    const uint32_t list = Load32(body + 32) + which * 72;
    const uint32_t contact = Call(ctx, base, sub_82106B50, list, a, isHeard ? 1u : 0u, b, c, d, e, f);
    if (contact != kNone)
    {
        Store16(out, which);
        Store16(out + 2, contact);
    }
    return out;
})

// Works on what a sound device has done since the last time, and lets it go on.
//   In:  r3 device: +56 how many voices, +184 the console's own state for it, +296 a lock
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82138B90, sound_device_update, {
    const uint32_t device = ctx.r3.u32, lock = device + 296, console = device + 184;
    TakeSharedLock(ctx, base, lock);
    // Is the console done with something?
    if (Call(ctx, base, sub_82138C90, Load32(console)) != 0)
    {
        Call(ctx, base, sub_82138CA0, Load32(console));
        Call(ctx, base, sub_82138D20, Load32(console));  // waits until the console is done
        for (uint32_t i = 0; i < Load8(device + 56); i = (i + 1) & 0xFF)
            Call(ctx, base, sub_82138F38, Load32(console), i);
    }
    Store8(device + 292, 0);
    // Everything that needed the lock is done
    GiveSharedLockBack(ctx, base, 0, lock);
    return Call(ctx, base, sub_82139010, device + 16);
})

// Describes a texture: its size and how its points are kept.
//   In:  r3 texture: +28 to +40 how the graphics chip reads it; r4 which of its smaller versions; r5 where to put the description
//   Out: r3 which kind it is
// (name unconfirmed)
H3_REPLACE_INT(82160D98, texture_describe, {
    const uint32_t texture = ctx.r3.u32, level = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t width = frame.Address(0), height = frame.Address(4);
    Call(ctx, base, sub_82160E98, texture, level, width, height, frame.Address(16), frame.Address(12), frame.Address(8));
    // The chip has the format's parts in three words; the game has all of them in one
    const uint32_t numbers = Load32(texture + 40), signs = Load32(texture + 28), format = Load32(texture + 32);
    const auto Bits = [](uint32_t word, uint32_t from, uint32_t count) { return word >> from & ((1u << count) - 1); };
    uint32_t packed = 0;
    const auto Add = [&](uint32_t value, uint32_t count) { packed = packed << count | value; };
    Add(Bits(numbers, 10, 3), 3);  // where each color comes from: blue ...
    Add(Bits(numbers, 7, 3), 3);
    Add(Bits(numbers, 4, 3), 3);
    Add(Bits(numbers, 1, 3), 3);   // ... red
    Add(Bits(numbers, 0, 1), 1);   // whole numbers, or 0 to 1
    Add(Bits(signs, 8, 2), 2);     // whether each color can be below 0
    Add(Bits(signs, 6, 2), 2);
    Add(Bits(signs, 4, 2), 2);
    Add(Bits(signs, 2, 2), 2);
    Add(Bits(signs, 31, 1), 1);    // whether neighbours lie close to each other
    Add(Bits(format, 6, 2), 2);    // the order of the bytes
    Add(Bits(format, 0, 6), 6);
    Store32(out, packed);
    const uint32_t kind = Call(ctx, base, sub_82160D08, texture);
    Store32(out + 4, kind);
    for (const uint32_t i : {8, 12, 20})
        Store32(out + i, 0);
    Store32(out + 24, Load32(width));
    Store32(out + 28, Load32(height));
    Store32(out + 16, 0);
    return kind;
})

// Notes for which object the next models are drawn, so that they can be found again in the next picture.
//   In:  r3 object; r4 what is known about it, or 0 = nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821711D0, models_set_object, {
    constexpr uint32_t kIsKnown = 0x828C46EB, kObject = 0x82738D1C, kColor = 0x82825FA0;
    const uint32_t object = ctx.r3.u32, known = ctx.r4.u32;
    // Then the next models belong to nothing that could be found again
    if (known == 0)
    {
        Store8(kIsKnown, 0);
        return Call(ctx, base, sub_82170020);
    }
    // Remember the object, and forget the numbers of the one before it
    Store8(kIsKnown, 1);
    Store32(kObject, object);
    Store16(0x827BBAA4, 0xFFFF);
    Store32(0x82737704, kNone);
    // What was noted about it when it was collected for drawing, among it the color that the shaders use for it
    Store16(0x827BBAA8, Load16(known + 532));
    Store16(0x827BBAAC, Load16(known + 538));
    Store32(0x828C4708, Load32(known + 544));
    Store32(0x828C470C, Load32(known + 4));
    Store32(0x8273A154, uint32_t(Short(known + 542)));
    Store32(0x8273A150, uint32_t(Short(known + 536)));
    Store32(0x8273A158, Load32(known));
    Copy(kColor, known + 552, 16);
    // (the first half of an address, which the original has in this register at the end)
    return 0x82730000;
})

// Two bodies begin to touch: adds that to the list, and tells what may want to make a sound or a mark of it.
//   In:  r3 list {.., +4 bits, +8 object, .., +32 the contacts: address, how many, room for how many}, 72 bytes each; r4 the other
//        body; r5 to r9 are passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82250FD0, contacts_add, {
    constexpr uint32_t kTouchesMoving = 1024, kRoomBits = 0x3FFFFFFF;
    const uint32_t list = ctx.r3.u32, body = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32,
                   e = ctx.r9.u32, contacts = list + 32;
    const uint32_t which = Load32(contacts + 4), data = Data(ctx, Load32(list + 8));
    if (which == (Load32(contacts + 8) & kRoomBits))
        Call(ctx, base, sub_8260C210, contacts, 72u);  // get twice as much room
    const uint32_t count = Load32(contacts + 4), entry = Load32(contacts) + count * 72;
    Store32(contacts + 4, count + 1);
    if (entry != 0)
        Call(ctx, base, sub_82259970, entry, body, a, b, c, d, e);
    // Tell this body, the other one, and whoever wants to hear of it
    Call(ctx, base, sub_820E9AD8, list, which);
    Call(ctx, base, sub_82250980, body, Load32(data + 160));
    const uint32_t result = Call(ctx, base, sub_82250AC0, body, which);
    // 6 and 7: the other one never moves
    if (const uint32_t motion = Load8(body + 168); motion != 7 && motion != 6)
        Store32(list + 4, Load32(list + 4) | kTouchesMoving);
    return result;
})

// Changes how much a player can take, and tells the other consoles.
//   In:  r3 player; r4 the new rules, one byte each, 0 = leave it
//   Out: r3 is what the called function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(82267380, player_change_health_traits, {
    // How large each number may be: damage taken, shields, how fast they come back, ...
    static constexpr uint8_t kMost[5] = {12, 9, 5, 2, 5};
    const uint32_t player = ctx.r3.u32, traits = ctx.r4.u32, data = TlsElement(ctx, kPlayers, player, 880) + 720;
    bool changed = false;
    for (uint32_t i = 0; i < 5; ++i)
    {
        const uint32_t wanted = Load8(traits + i);
        if (Load8(data + i) == wanted)
            continue;
        // A number that is out of range, or 0, isn't taken. But the original still says that something has changed
        changed = true;
        if (wanted <= kMost[i] && wanted != 0)
            Store8(data + i, wanted);
    }
    return changed ? Call(ctx, base, sub_823A9FD8, uint32_t(int32_t(int16_t(player))), 2u) : player;
})

// Does a projectile hit something on its way?
//   In:  r3 projectile; r4 and r5 what it can hit; r6 where from; r7 the way; r8 where to put what was hit {.., +4 after which part of
//        the way, +8 the place, +20 and more: handles}; r10 what to answer when nothing was hit
//   Out: r3 = 1 it hits, or r10
// (name unconfirmed)
H3_REPLACE_INT(8228AC38, projectile_test_way, {
    const uint32_t mask = ctx.r4.u32, bits = ctx.r5.u32, from = ctx.r6.u32, way = ctx.r7.u32, out = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t shape = frame.Address(0);
    ppc::FlushModeOff flushModeOff(ctx);
    // Nothing was hit, all of the way is free
    StoreFloat(out + 4, Real(kOne));
    Store32(out, 0);
    Store32(out + 28, 0);
    for (const uint32_t i : {20, 24, 52, 56, 60, 68, 80, 76, 72})
        Store32(out + i, kNone);
    Store8(out + 92, 0xFF);
    // How large is it?
    Call(ctx, base, sub_82122D90, ctx.r3.u32, shape);
    const uint32_t how = Call(ctx, base, sub_8209E200, bits);
    const bool hit = True(Call(ctx, base, sub_820B0D20, shape, mask, bits, how, from, way, out));
    // Where it ends is written in both cases: +4 is still 1.0, the whole way, when nothing is hit
    const double part = Real(out + 4);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(out + 8 + i, Single(Real(way + i) * part + Real(from + i)));
    Call(ctx, base, sub_820BAB88, out + 24, out + 8);  // in which cluster that is
    return hit ? 1u : 0u;
})

// Creates the effect of something that flies: the faster, the stronger.
//   In:  r3 what flies: +44 where, +56 how fast; r4 its kind: +12 the effect
//   Out: r3 the new effect
// (name unconfirmed)
H3_REPLACE_INT(822B3B50, flight_effect_create, {
    constexpr uint32_t kForward = 0x8203AA90, kNoColor = 0x8203AAA8, kSlowest = 0x82022DC0;
    const uint32_t thing = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);  // {where, a turn: four numbers, a movement, .., the cluster}
    ppc::FlushModeOff flushModeOff(ctx);
    Copy(place, thing + 44, 12);
    Copy(place + 12, kNoColor, 16);
    Copy(place + 28, kForward, 12);
    Call(ctx, base, sub_820BAB88, place + 40, place);
    // How fast is it? Below a certain speed there is no effect at all
    const double x = Real(thing + 56), y = Real(thing + 60), z = Real(thing + 64);
    const double square = Single(z * z + Single(x * x + Single(y * y)));
    ctx.f1.f64 = ClampToUnit(Single(Single(std::sqrt(square)) - Real(kSlowest)));
    return Call(ctx, base, sub_820F83A8, Load32(kind + 12), place);
})

// An object isn't one of those any more that are looked at in every tick.
//   In:  r3 object; r4 = 1 without telling anybody
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(82318760, object_deactivate, {
    // Bits of +2 of the object's entry, of +282 of its data, and of +4 of its place in the level's list
    constexpr uint32_t kIsActive = 1, kIsNew = 4, kWasCounted = 4, kGoesWhenFar = 0x400;
    const uint32_t object = ctx.r3.u32, entry = ObjectEntry(ctx, object), bits = Load8(entry + 2);
    const bool quiet = True(ctx.r4.u32);
    // It sleeps already
    if ((bits & kIsActive) == 0)
        return object;
    const uint32_t data = Load32(entry + 12), counted = data + 282;
    uint32_t result = object, place = 0;
    // Was it put into the level by its makers? Then its place says what happens now
    if (const int32_t which = Short(data + 22); which != -1)
    {
        place = Call(ctx, base, sub_823322B0, Load32(kLevel), uint32_t(Load8(entry + 3)), uint32_t(which));
        result = place;
    }
    Store8(entry + 2, bits & ~(kIsActive | kIsNew) & 0xFF);
    // Tell the others: what hangs on it sleeps, too
    if (!quiet)
    {
        result = Call(ctx, base, sub_82112470, object, Load32(data));
        if (True(result))
            result = Call(ctx, base, sub_821BBF08, object);
    }
    // One less that has to be moved in every tick
    if ((Load8(counted) & kWasCounted) != 0)
    {
        const uint32_t count = TlsSlot(ctx, kObjectState) + 4;
        Store32(count, Load32(count) - 1);
        Store8(counted, Load8(counted) & ~kWasCounted & 0xFF);
    }
    // One of the level's own that shall go when nobody is near
    if (place != 0 && !quiet && (Load32(place + 4) & kGoesWhenFar) != 0)
        return Call(ctx, base, sub_820FC560, object);
    return result;
})

// Uses up some of a weapon's battery. When it is empty, the weapon stops shooting.
//   In:  r3 weapon: +352 bits, +400 how much is used up ("age"), 0 to 1; f1 how much more
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8234B940, weapon_add_age, {
    constexpr uint32_t kHasBattery = 2;
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), kind = TagData(Load32(data)), age = data + 400;
    const double more = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t endless = Call(ctx, base, sub_82350F90, weapon);  // has the player infinite ammunition?
    if ((Load8(data + 352) & kHasBattery) == 0 || !(Real(age) < Real(kOne)) || True(endless))
        return endless;
    // Some more is used up
    const double now = Single(Real(age) + more);
    StoreFloat(age, now);
    // Almost 1 counts as empty, because sums of such numbers are never quite exact
    if (!(Single(now + Real(kAlmostNothing)) < Real(kOne)))
    {
        StoreFloat(age, Real(kOne));
        ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
        Call(ctx, base, sub_8234E188, weapon, kNone, Load32(kind + 1196));  // the effect for an empty battery
        // It stops shooting
        Call(ctx, base, sub_8234BA40, weapon);
        Call(ctx, base, sub_8231C2A0, weapon, kNone, 3u, kNone, 0u);
    }
    // The other consoles must know it, too
    Call(ctx, base, sub_8234AC10, weapon);
    return Call(ctx, base, sub_823AA930);
})

// A character gets onto the ground: it stands still, and nothing pushes it.
//   In:  r3 character: +358 where the motor's part of its data is, +1218 how its body is supported
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82382E48, motor_ground_enter, {
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), movement = data + uint32_t(Short(data + 358));
    ppc::FlushModeOff flushModeOff(ctx);
    // Everything as in the first moment
    Store16(movement + 8, 0);
    Store16(movement + 4, 0);
    Store8(movement + 37, 0);
    Store8(movement + 10, 0);
    Store16(movement + 14, 0);
    Copy(movement + 16, kZeroVector, 12);
    StoreFloat(movement + 52, Real(kZero));
    StoreFloat(movement + 56, Real(kZero));
    Store8(movement + 29, 0);
    Store8(movement + 30, 127);
    Store8(movement + 34, 0);
    Store8(movement + 35, 0);
    Store16(movement + 32, 0xFFFF);
    Store8(movement + 38, 0);
    Copy(movement + 40, kZeroVector, 12);
    if (const uint32_t way = Load8(data + 1218); way == 2 || way == 3)  // it falls, or is dead
        Call(ctx, base, sub_822B1610, Data(ctx, object) + 1216, 1u);
    return 1;
})

// Lets the graphics chip read from a picture that it has just drawn: it must first finish drawing.
//   In:  r3 device; r4 which place for textures; r5 the picture; r6 how it was drawn
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8214D770, device_wait_and_set_texture, {
    constexpr uint32_t kSetRegister = 1480, kWaitUntilIdle = 0x20000, kEvent = 0xC0004600, kFlushAll = 15;
    const uint32_t device = ctx.r3.u32, which = ctx.r4.u32, picture = ctx.r5.u32, how = ctx.r6.u32;
    const uint32_t waits = device + 13488, waited = device + 13492;  // how often it had to wait, and whether it did already
    uint32_t place = CommandPlace(ctx, base, device);
    uint32_t result = Call(ctx, base, sub_8214D878, picture);
    Store32(device + (which + 2598) * 4, result);
    const uint32_t bit = which + 12;  // of the 64 that say what the chip doesn't know yet, from the highest on
    // The chip must be told about this texture
    Store64(device + 16, Load64(device + 16) | (bit < 64 ? uint64_t(1) << 63 >> bit : 0));
    const auto Write = [&](uint32_t word) { Store32(place += 4, word); };
    // "Wait until everything before this is drawn"
    Write(kSetRegister);
    Write(kWaitUntilIdle);
    if (Load32(waits) == 0 && (how == 10 || Load32(waited) == 0))
    {
        if (how == 10)
        {
            Write(kEvent);
            Write(kFlushAll);
        }
        Store32(device + 48, place);
        result = Call(ctx, base, sub_825A7860, device);
        place = Load32(device + 48);
        if (place > Load32(device + 56))
            result = place = Call(ctx, base, sub_82147618, device);
    }
    Store32(device + 48, place);
    Store32(device + 13496, how & 3);
    // Count how often, so that it isn't done twice for the same picture
    Store32(waited, 0);
    Store32(waits, Load32(waits) + 1);
    return result;
})

// Begins to draw into the pictures that all light comes together in, and empties them if wanted.
//   In:  r5 = 1 into two pictures; r7 = 1 empty them; f1 and f2 with which numbers
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(82179140, light_targets_begin, {
    constexpr uint32_t kArea = 0x8281DA20, kDarkest = 0x8273A170;
    const bool two = True(ctx.r5.u32), empty = True(ctx.r7.u32);
    const double first = ctx.f1.f64, second = ctx.f2.f64, darkest = Real(kDarkest);
    // Which picture says how far away things are, and which ones are drawn into: up to four at once
    Call(ctx, base, sub_82168618, surfaces::kDepthStencil);
    Store8(kTargetKind, 0);
    Call(ctx, base, sub_8214C8A8, 0u, surfaces::kAccumLDR);
    if (two)
        Store8(kTargetKind, 0);
    Call(ctx, base, sub_8214C8A8, 1u, two ? surfaces::kAccumHDR : surfaces::kNone);
    Call(ctx, base, sub_8214C8A8, 2u, surfaces::kNone);
    Call(ctx, base, sub_8214C8A8, 3u, surfaces::kNone);
    // Use the whole picture, and all distances from 0 (near) to 1 (far)
    Call(ctx, base, sub_8216DCB0);
    const double one = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    ctx.f2.f64 = one;
    Call(ctx, base, sub_82151DF0, kArea + 8);
    Call(ctx, base, sub_82152178, kArea);
    // Empty them, so that nothing of the last picture is left
    if (empty)
    {
        ctx.f1.f64 = one;
        Call(ctx, base, sub_8216EC10, 2u, 1u, 0u, 0u);
    }
    // Tell the shaders how bright white is, and what the darkest is
    ctx.f1.f64 = first;
    ctx.f2.f64 = second;
    ctx.f3.f64 = darkest;
    return Call(ctx, base, sub_8216EDB0, 0u, 0u, 0u, 0u);
})

// Gives an object's body in the physics new bits, and lets it begin again where it is.
//   In:  r3 object: +160 the body; r4 the new bits
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(821BBA50, object_restart_body, {
    // Bits of the body's +4, of +172 of the object's data, and of +2 of its entry
    constexpr uint32_t kIsInWorld = 8, kIsSolid = 0x4000, kHasPhysics = 0x80, kIsActive = 1;
    const uint32_t object = ctx.r3.u32, bits = ctx.r4.u32, data = Data(ctx, object);
    uint32_t result = object;
    if (const uint32_t handle = Load32(data + 160); handle != kNone)
    {
        const uint32_t body = Element(Load32(kPhysicsBodies), handle, 144);
        const uint32_t wasInWorld = (Load32(body + 4) & kIsInWorld) != 0 ? 1 : 0;
        // Take it out of the physics first: nothing may change while it is in there
        if (wasInWorld != 0)
            Call(ctx, base, sub_82251BE0, body);
        Call(ctx, base, sub_82251170, body);  // always, even if it wasn't in the world
        Store32(body + 4, bits);
        Call(ctx, base, sub_82250708, Load32(data + 160));
        result = Call(ctx, base, sub_821BB850, object, wasInWorld);
    }
    // Is it something that others can bump into?
    const uint32_t entry = ObjectEntry(ctx, object), objectBits = Load32(Load32(entry + 12) + 172);
    if ((objectBits & kIsSolid) == 0)
        return result;
    if ((Load8(entry + 2) & kIsActive) == 0 || (objectBits & kHasPhysics) == 0)
        return Call(ctx, base, sub_82242238, object, 1u);
    Call(ctx, base, sub_82242238, object, 0u);
    return Call(ctx, base, sub_822420E0, object, 0u);
})

// The script function unit_lower_weapon: a character lowers its weapon.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the character, how many ticks that takes}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822C33F0, script_unit_lower_weapon, {
    return MoveWeaponForScript(ctx, base, sub_82362A08, [&](uint32_t which, uint32_t ticks, uint32_t) {
        Call(ctx, base, sub_82477D50, which, ticks);
        const uint32_t view = TlsSlot(ctx, 728) + which * 9264;
        Store32(view, Load32(view) | 0x100);
    });
})

// The script function unit_raise_weapon: a character raises its weapon again.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the character, how many ticks that takes}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822C34F8, script_unit_raise_weapon, {
    return MoveWeaponForScript(ctx, base, sub_82362988, [&](uint32_t which, uint32_t ticks, uint32_t view) {
        Store32(view, Load32(view) & ~0x100u);
        Call(ctx, base, sub_82477E90, which, ticks);
    });
})

// Can somebody say the lines for "I follow" and for "I can't" about a target? Notes both.
//   In:  r3 squad; r4 target: +8 who, +50 bits
//   Out: r3 is what the last function leaves, or -1 = the squad has nobody to say it
// (name unconfirmed)
H3_REPLACE_INT(82564570, target_note_possible_lines, {
    constexpr uint32_t kFirstLine = 3, kSecondLine = 89, kIsNoted = 0x10;
    const uint32_t target = TlsElement(ctx, kTargets, ctx.r4.u32, 196), bits = target + 50;
    GuestFrame frame(ctx, base, 192);
    // Nothing is known yet
    Store8(bits, 0);
    // Who in the squad could say something?
    const uint32_t speaker = Call(ctx, base, sub_82564510, ctx.r3.u32);
    uint32_t result = speaker;
    if (speaker != kNone)
    {
        const uint32_t first = frame.Address(0), second = frame.Address(80);
        Call(ctx, base, sub_8251E3B0, first, kFirstLine, speaker, Load32(target + 8), kNone, kNone, 0u);
        Call(ctx, base, sub_8251E3B0, second, kSecondLine, speaker, Load32(target + 8), kNone, kNone, 0u);
        // Does this one have such a line? Then set its bit
        const auto Note = [&](uint32_t line, uint32_t bit) {
            result = Call(ctx, base, sub_8251E920, line);
            Store8(bits, True(result) ? Load8(bits) | bit : Load8(bits) & ~bit & 0xFF);
        };
        Note(first, 1);
        Note(second, 2);
    }
    // Remember that it was asked, so that it isn't asked again
    Store8(bits, Load8(bits) | kIsNoted);
    return result;
})

// Makes a turn in space (a quaternion) from three angles.
//   In:  r3 where to put it: four numbers; r4 the angles {around the vertical, up and down, around itself}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8219E328, quaternion_from_angles, {
    const uint32_t out = ctx.r3.u32, angles = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // The sine or cosine of half an angle
    const auto Of = [&](GuestFunction function, uint32_t angle) {
        ctx.f1.f64 = Single(Real(angles + angle * 4) * Real(kHalf));
        Call(ctx, base, function);
        return Single(ctx.f1.f64);
    };
    const GuestFunction kCosine = sub_82081428, kSine = sub_82081358;
    const double cosA = Of(kCosine, 0), sinA = Of(kSine, 0);
    const double cosC = Of(kCosine, 2), sinC = Of(kSine, 2);
    const double cosB = Of(kCosine, 1), sinB = Of(kSine, 1);
    // The three turns, one after the other, multiplied out
    const double cosBoth = Single(cosC * cosA), sinBoth = Single(sinC * sinA);
    StoreFloat(out + 12, Single(sinBoth * sinB + Single(cosBoth * cosB)));
    StoreFloat(out, Single(cosBoth * sinB - Single(sinBoth * cosB)));
    StoreFloat(out + 4, Single(Single(sinB * cosC) * sinA + Single(Single(cosB * sinC) * cosA)));
    StoreFloat(out + 8, Single(Single(cosB * cosC) * sinA - Single(Single(sinB * sinC) * cosA)));
    return ctx.r3.u32;
})

// The script function vs_action: all characters of a group play an animation at a place.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the group, = 1 wait until it is over, .., the place, which animation}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822CD5B8, script_vs_action, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    if (arguments == 0)
        return 0;
    const uint32_t thread = TlsElement(ctx, kScriptThreads, threadId, 1316);
    const uint32_t group = Load32(arguments), waits = Load8(arguments + 4);
    GuestFrame frame(ctx, base, 128);
    const uint32_t search = frame.Address(0);  // {this character, ...}
    bool any = false;
    Call(ctx, base, sub_820D4F60, group, search);
    while (Call(ctx, base, sub_820D5040, search) != 0)
    {
        const uint32_t actor = Load32(search), order = Call(ctx, base, sub_820D5140, actor, threadId, 1u);
        if (order == kNone)
            continue;
        // "Play this animation at this place"
        const uint32_t second = Load16(arguments + 12), first = Load32(arguments + 8);
        any = true;
        Call(ctx, base, sub_825129A0, actor, order, waits, first, second);
    }
    // The thread goes on when they are done (-3)
    if (any && waits != 0)
    {
        Store32(thread + 32, group);
        Store32(thread + 8, uint32_t(-3));
    }
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
})

// One step of the particles that a system has at one place: of all its emitters.
//   In:  r3 place: +4 bits, +8 the first emitter, +20 its system, +76 how far away it is; r4 is passed on; f1 how much time has
//        passed
//   Out: r3 how many particles there are
// (name unconfirmed)
H3_REPLACE_INT(8214A108, particle_place_update, {
    constexpr uint32_t kSystems = 340, kEmitters = 428, kSettings = 184;
    constexpr uint32_t kWasStopped = 4, kIsNew = 8;
    const uint32_t place = ctx.r3.u32, how = ctx.r4.u32, bits = place + 4;
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t system = TlsElement(ctx, kSystems, Load32(place + 20), 88);
    // How far away is it from the nearest camera? What is far away needs fewer particles
    Call(ctx, base, sub_8214A218, place, kNone);
    StoreFloat(place + 76, ctx.f1.f64);
    uint32_t count = 0;
    // Nothing moves while the game is paused
    if (Short(system + 86) > 0 && seconds > Real(kZero))
        for (uint32_t next = Load32(place + 8); next != kNone;)
        {
            const uint32_t emitter = TlsElement(ctx, kEmitters, next, 144);
            ctx.f1.f64 = seconds;
            count += Call(ctx, base, sub_8214A410, emitter, how);
            next = Load32(emitter + 12);
        }
    // Remember whether the game stood still in this picture
    const uint32_t settings = TlsSlot(ctx, kSettings);
    const bool stopped = settings != 0 && Load8(settings + 5) != 0;
    Store32(bits, stopped ? Load32(bits) | kWasStopped : Load32(bits) & ~kWasStopped);
    Store32(bits, Load32(bits) & ~kIsNew);
    return count;
})
