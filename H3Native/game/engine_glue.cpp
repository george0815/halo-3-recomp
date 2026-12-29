// Short functions that connect parts of the engine: network sessions, sound channels, the AI's targets, tag
// resources, the graphics device (docs/ROADMAP.md 6.4).
//
// Each one looks something up, calls one or two other functions with it, and stores or returns the answer. They
// were ported together because they are small, not because they belong together.
//
// These write to memory directly instead of through `stores`, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82086780, resource_get_piece);
H3_GAME_FUNCTION(82095EA0, player_message_matches);
H3_GAME_FUNCTION(82098870, players_count_active);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CE30, physics_body_part_get_velocity);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820B3C10, actor_update_prop_importance);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820E8F68, body_part_set_speed);  // sets the velocity of a part of a physics body
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(820FA848, sound_release_permutation);
H3_GAME_FUNCTION(820FA928, cached_tag_resource_request);
H3_GAME_FUNCTION(82107D58, palette_copy_padded);
H3_GAME_FUNCTION(82120020, prop_reference_release_target);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8221C490, list_pair_first_get);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(823EE168, network_send_packet);
H3_GAME_FUNCTION(824470D0, video_mode_get);

// Shorter names for things that are used often in this file
namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        // An object's entry in the object table is 16 bytes: the handle's index times 16, which is what << 4 does
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // The object's data; its address is at +12 of the entry
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kZero = 0x8202251C;  // 0.0

    // An element of the data array at Load32(global), `size` bytes each.
    uint32_t Element(uint32_t array, uint32_t handle, uint32_t size)
    {
        return Load32(array + 68) + (handle & 0xFFFF) * size;
    }

    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Element(objects::TlsSlot(ctx, slot), handle, size);
    }

    constexpr uint32_t kActorSize = 2700;

    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }

    constexpr uint32_t kPropRefSize = 60;

    bool True(uint32_t result) { return (result & 0xFF) != 0; }

    // Whether a game runs
    bool GameIsRunning(uint32_t game)
    {
        // Loaded, not being taken down, and started
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    // A sound channel (192 bytes).
    uint32_t SoundChannel(uint32_t handle) { return Element(Load32(kPlayedSounds), handle, 192); }
}

// Is this a test version of the game in which one can't search for a match now? The menus take out the lines for it. The finished game
// always gives 0.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820909D8, test_version_lacks_matchmaking, {
    // It is a test version, and the server allows nothing, or the user hasn't agreed to its conditions yet
    return Load8(kIsTestVersion) != 0 && (Load32(kTestVersionAllows) == 0 || Load8(kTestNoticeWasRead) == 0) ? 1u : 0u;
})

// Whether there is a network game whose consoles aren't in step yet (or not any more).
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82098258, simulation_is_not_in_step, {
    // It isn't there, or something went wrong
    if (Load8(kSimulation) == 0 || Load8(kSimulation + 3) != 0)
        return 0;
    // There is one, and it isn't in state 4 ("in step")
    uint32_t world = Load32(kSimulation + 20);
    return Load32(world + 8) != 0 && Load32(world + 24) != 4 ? 1u : 0u;
})

// Gives how many pictures a second the television shows.
//   Out: r3 = that number, 60 when it isn't known
// (name unconfirmed)
H3_REPLACE_INT(821A8248, display_refresh_rate_get, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t mode = Call(ctx, base, video_mode_get);
    // Adding a half before the part after the point is cut off rounds to the nearest whole number
    int32_t rate = objects::TruncateToInt32(Single(Real(mode + 20) + Real(0x82022DC0)));
    return rate > 0 ? uint32_t(rate) : 60u;
})

// Gives the address of a tag resource's data: the large part of a tag, which is loaded only when it is needed.
//   In:  r3 {the resource's handle}
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(82088C60, tag_resource_data_get, {
    // Every thread has its own table, so that threads don't have to wait for each other
    uint32_t tables = Load32(Load32(kDataLoader) + 175360 + 800 + 84);  // leads to what is known about the loaded file
    uint32_t block = Load32(tables + objects::TlsSlot(ctx, tls::kThreadIndex) * 4);
    // The lower 16 bits of the handle are the place in it
    return Load32(Load32(block + 12) + (Load32(ctx.r3.u32) & 0xFFFF) * 4);
})

// Gives the word at +164 of an object: the number of the group of objects it moves with.
//   In:  r3 object handle
//   Out: r3 = that number; NONE unless flag 8 and one of flags 2 and 4 are on
// (name unconfirmed: "lightmap probe" is an old guess and probably wrong)
H3_REPLACE_INT(82099EE0, object_get_lightmap_probe, {
    uint32_t data = Data(ctx, ctx.r3.u32), flags = Load32(data + 172);
    return (flags & 8) != 0 && (flags & 6) != 0 ? Load32(data + 164) : kNone;
})

// Gives the value of one of an object's functions (such as "how open is this door"), which drive its effects.
//   In:  r3 object handle; r4 and r5 which function
//   Out: f1 the value; 0 when it isn't found
// (name unconfirmed)
H3_REPLACE_FLOAT(820DE710, object_function_value_get, {
    // The function that is called writes the value to the stack
    GuestFrame buffer(ctx, base, 16);
    uint32_t active = buffer.Address(0), value = buffer.Address(4);
    bool found = True(Call(ctx, base, object_get_function_value, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, value, active));
    // Not found: read the game's own 0.0
    return objects::LoadFloat(found ? value : kZero);
})

// Takes a critical section, a lock that only one thread can have at a time, and notes that we have it.
//   In:  r3 where to note it {which one, +4 taken}; r4 the critical section, or NONE for no lock at all
//   Out: r3 = r3
// (name unconfirmed)
H3_REPLACE_INT(821E5040, critical_section_scope_enter, {
    uint32_t scope = ctx.r3.u32, section = ctx.r4.u32;
    // Note which one, and that we don't have it yet
    Store32(scope, section);
    Store8(scope + 4, 0);
    // This waits until no other thread has it
    if (section != kNone)
        Call(ctx, base, lock_take, section);
    // Now it is ours
    Store8(scope + 4, 1);
    return scope;
})

// Tells whether the campaign is being played by more than one player.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82098818, game_has_several_coop_players, {
    // 1 is the campaign
    if (Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16) != 1)
        return 0;
    return int32_t(Call(ctx, base, players_count_active)) > 1 ? 1u : 0u;
})

// Tells whether a player at this console is a guest of somebody with an online account (guests may not store or share files).
//   In:  r3 {+2 the controller}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208A698, user_is_online_guest, {
    // There are four controllers
    int32_t controller = Short(ctx.r3.u32 + 2);
    if (controller < 0 || controller >= 4)
        return 0;
    // The first 16 bits of the account's number (XUID) say what kind it is: 9 in the lowest four bits is an online
    // account, and the bits 0xC0 are the number of the guest, 0 for the owner of the account
    uint32_t xuid = Load16(kOwnUserAccounts + uint32_t(controller) * 392);
    return (xuid & 0xF) == 9 && (xuid & 0xC0) != 0 ? 1u : 0u;
})

// Tells whether a network session is running and another console is in it.
//   In:  r3 {+12 the session}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820982A8, session_has_other_peers, {
    // The session has to exist, be in state 2, and know which console is this one
    uint32_t session = Load32(ctx.r3.u32 + 12);
    if (session == 0 || Load32(session + 24) != 2 || Load32(session + 0x679F8) == 0 || Load32(session + 40) == kNone)
        // +64 is how many consoles are in it, with this one
        return 0;
    return int32_t(Load32(session + 64)) > 1 ? 1u : 0u;
})

// Works out the value of a function from a tag: a curve that the designers drew, which turns one number into another.
//   In:  r3 the function {its size, ..., +12 its data}; f1 the input
//   Out: f1 the value; 0 when the function is empty
// (name unconfirmed)
H3_REPLACE_FLOAT(820EA4F8, function_evaluate, {
    uint32_t function = ctx.r3.u32;
    // No data
    if (Load32(function + 12) == 0 || int32_t(Load32(function)) <= 0)
        return objects::LoadFloat(kZero);
    // Two steps; both leave their answer in f1, where the next one finds it
    Call(ctx, base, tag_function_evaluate, function);
    Call(ctx, base, function_interpolate_linear, function);
    return float(ctx.f1.f64);
})

// Starts an animation on one of an object's two animation channels.
//   In:  r3 the object's animations {+124 the graph}; r4 the channel; r5 which animation; r6 options
//   Out: r3 = whether it started; 0 without a graph
// (name unconfirmed)
H3_REPLACE_INT(820ED738, object_play_animation, {
    uint32_t state = ctx.r3.u32, channel = ctx.r4.u32, animation = ctx.r5.u32, options = ctx.r6.u32;
    if (Load32(state + 124) == kNone)
        return 0;
    // Fill in a request on the stack: start with an empty one, then the animation, the options and the graph
    GuestFrame buffer(ctx, base, 96);
    uint32_t request = buffer.Address(0);
    Call(ctx, base, record44_reset, request);
    Store32(request + 8, animation);
    Store16(request + 12, options);
    Store32(request, Load32(state + 124));
    return Call(ctx, base, weapon_animation_start, state, channel, request);
})

// Sets up a sound channel (one of the places that can each play one sound) for a new sound.
//   In:  r3 channel handle; r4 to r7 what is stored in it
//   Out: r3 = the answer of sub_820FA848, which first frees what it played before
// (name unconfirmed)
H3_REPLACE_INT(820FA7E8, sound_channel_start, {
    uint32_t channel = SoundChannel(ctx.r3.u32), kind = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32;
    // Free what it played before
    uint32_t result = Call(ctx, base, sound_release_permutation, channel);
    // Then write what the new sound needs
    Store32(channel + 12, kind);
    Store8(channel + 164, a);
    Store8(channel + 165, b);
    Store16(channel + 166, c);
    return result;
})

// Tells whether sub_823559C8 says yes about an actor's unit.
//   In:  r3 actor handle
//   Out: r3 = 1 or 0
// (name unconfirmed: "busy" is a guess)
H3_REPLACE_INT(820C1570, actor_unit_is_busy, {
    // An actor without a body isn't busy
    uint32_t unit = Load32(TlsElement(ctx, tls::kActors, ctx.r3.u32, kActorSize) + 20);
    return unit != kNone && True(Call(ctx, base, unit_has_active_stimulus, unit)) ? 1u : 0u;
})

// Makes a part of a physics body faster or slower: adds to the velocity it has now.
//   In:  r3 body; r4 which part; r5 what to add {x, y, z}
//   Out: r3 = sub_820E8F68's answer
// (name unconfirmed)
H3_REPLACE_INT(820EC098, physics_body_part_add_velocity, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t offset = ctx.r5.u32;
    // Get the present velocity into a place on the stack
    GuestFrame buffer(ctx, base, 32);
    uint32_t velocity = buffer.Address(0);
    uint32_t body = Call(ctx, base, physics_body_part_get_velocity, ctx.r3.u32, ctx.r4.u32, velocity);
    // Add to it, for x, y and z
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(velocity + i, Single(Real(offset + i) + Real(velocity + i)));
    // Call the next one by hand: it also uses r4, which still has what the call above left in it
    ctx.r3.u64 = body;
    ctx.r5.u64 = velocity;
    Call(ctx, base, body_part_set_speed);  // sets the velocity, unless the body is fixed; r4 as sub_8209CE30 leaves it
    return ctx.r3.u32;
})

// Tells whether sub_820FA928 says yes about a sound channel: probably that its sound is loaded.
//   In:  r3 channel handle
//   Out: r3 = 1 or 0
// (name unconfirmed: "audible" is a guess)
H3_REPLACE_INT(8213ADB8, sound_channel_is_audible, {
    return True(Call(ctx, base, cached_tag_resource_request, SoundChannel(ctx.r3.u32))) ? 1u : 0u;
})

// Copies the matrices that bend a model's surface along with its bones to where the graphics code reads them.
//   In:  r3 the matrices (32 bytes each); r4 how many, up to 255
//   Out: r3 = where they are now; the unused ones are 0
// (name unconfirmed)
H3_REPLACE_INT(8210ECF8, skinning_matrices_set, {
    constexpr uint32_t kMatrices = 0x82804480;  // room for node matrices
    // Copy the ones we have
    uint32_t count = ctx.r4.u32;
    Call(ctx, base, palette_copy_padded, ctx.r3.u32, count, kMatrices);
    // Make the rest 0, so that nothing of an earlier model is left
    if (count != 255)
        Call(ctx, base, large_memset, kMatrices + count * 32, 0u, (255 - count) * 32);
    return kMatrices;
})

// Gives the result of something that runs in the background.
//   In:  r3 where to write it (8 bytes); r4 the task {+8 it has a result}
//   Out: r3 = r3; the result is 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82086A60, async_result_get, {
    // Without a result both words stay 0
    uint32_t out = ctx.r3.u32, task = ctx.r4.u32, low = 0, high = 0;
    if (Load8(task + 8) != 0)
    {
        // The function writes the result to the stack and says where it is
        GuestFrame buffer(ctx, base, 32);
        uint32_t result = Call(ctx, base, resource_get_piece, buffer.Address(0), task);
        low = Load32(result);
        high = Load32(result + 4);
    }
    Store32(out, low);
    Store32(out + 4, high);
    return out;
})

// Tells whether two teams are on the same side: they are allies, or at least not enemies.
//   In:  r3 and r4 the teams
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209C990, teams_are_friendly, {
    // (These two are teams, not objects)
    uint32_t object = ctx.r3.u32, other = ctx.r4.u32;
    return !True(Call(ctx, base, teams_are_enemies, object, other)) || True(Call(ctx, base, teams_are_allied, object, other)) ? 1u : 0u;
})

// Gives an actor a new target.
//   In:  r3 actor handle; r4 prop reference handle, or NONE for no target
//   Out: r3 = what sub_820B3C10 answers for the last one it was told about, or the actor handle
// (name unconfirmed)
H3_REPLACE_INT(820B4F08, actor_set_target, {
    uint32_t actor = ctx.r3.u32, target = ctx.r4.u32, data = TlsElement(ctx, tls::kActors, actor, kActorSize);
    // Write the new one, but remember the old one
    uint32_t old = Load32(data + 1196), result = actor;
    Store32(data + 1196, target);
    // Tell sub_820B3C10 about both, if there are any
    if (old != kNone)
        result = Call(ctx, base, actor_update_prop_importance, actor, old);
    if (target != kNone)
        result = Call(ctx, base, actor_update_prop_importance, actor, Load32(data + 1196));
    return result;
})

// Makes an actor forget what it knows about something.
//   In:  r3 actor handle; r4 prop reference handle
//   Out: r3 = sub_820B3C10's answer
// (name unconfirmed)
H3_REPLACE_INT(820C7FD0, prop_ref_clear, {
    uint32_t actor = ctx.r3.u32, handle = ctx.r4.u32, reference = TlsElement(ctx, tls::kPropReferences, handle, kPropRefSize);
    // Give back its own memory of the thing (+20)
    if (Load32(reference + 20) != kNone)
        Call(ctx, base, prop_reference_release_target, Load32(reference + 20));
    // Then make it worth nothing: weight 0.0, and not known at all
    Store32(reference + 24, Load32(kZero));
    Store8(reference + 28, 0);
    return Call(ctx, base, actor_update_prop_importance, actor, handle);
})

// Finishes the network message that was being written, and sends it.
//   In:  r3 view: the connection to another console {+20 something waits, +1584 the message}
//   Out: r3 = the answer of the function that sends it, or the view when nothing waited
// (name unconfirmed)
H3_REPLACE_INT(82126AC8, simulation_view_flush, {
    uint32_t view = ctx.r3.u32, message = view + 1584;
    // Nothing waits
    if (Load8(view + 20) == 0)
        return view;
    // A 0 bit marks the end of the message; then fill up the last byte
    uint32_t stream = Call(ctx, base, bitstream_write_bool, message, 0u);
    Call(ctx, base, bitstream_write_finish, stream);
    // Send it over the connection at +8
    uint32_t result = Call(ctx, base, network_send_packet, Load32(view + 8), message, view + 1560);
    Store8(view + 20, 0);
    return result;
})

// Tells whether a sound comes from a place in the world, or plays the same everywhere (such as music).
//   In:  r3 {flags}; r4 the sound's tag
//   Out: r3 = 1 when one of the flags says so, or when the sound's class doesn't have flag 0x10
// (name unconfirmed)
H3_REPLACE_INT(8213D510, sound_is_spatial, {
    // 0x30 is flags 0x10 and 0x20 together: either of them settles it
    if ((Load16(ctx.r3.u32) & 0x30) != 0)
        return 1;
    // Otherwise the class of the sound (68 bytes each, in the sound classes tag) decides
    int32_t kind = Short(objects::RawTagAddress(ctx.r4.u32) + 12);
    return (Load32(Load32(Load32(kSoundTags) + 16) + uint32_t(kind * 68)) & 0x10) != 0 ? 0u : 1u;
})

// Tells the GPU, through the list of commands it reads, to change bits 12 and 13 of its register 0x0F01.
//   In:  r3 the graphics device; r4 the two bits
//   Out: r3 = where the next command goes
// (name unconfirmed)
H3_REPLACE_INT(82195710, d3d_set_event_kind, {
    // +48 is where the next command goes, and +56 where the memory for commands ends
    uint32_t device = ctx.r3.u32, cursor = Load32(device + 48);
    // Change only bits 12 and 13 (0x3000) of our copy of the register
    Store32(device + 10916, (Load32(device + 10916) & ~0x3000u) | (ctx.r4.u32 << 12 & 0x3000));
    // No room: send off what is there and go on in new memory
    if (cursor > Load32(device + 56))
        cursor = Call(ctx, base, device_begin_command_part, device);
    // Two commands of two words each: which register, and its new value. 1480 is register 0x05C8, 3841 is 0x0F01
    Store32(cursor + 4, 1480);
    Store32(cursor + 8, 0x20000);
    Store32(cursor + 12, 3841);
    Store32(cursor + 16, Load32(device + 10916));
    Store32(device + 48, cursor + 16);
    return cursor + 16;
})

// Tells whether the resource of one part of something is loaded.
//   In:  r3 {+4, +8 which list, +24 the resources}; r4 the part's number
//   Out: r3 = 1 or 0; 0 when the part doesn't have a resource
// (name unconfirmed)
H3_REPLACE_INT(820866C8, cluster_part_is_resident, {
    // Go from table to table to the part (64 bytes)
    uint32_t query = ctx.r3.u32, table = Load32(Load32(query + 4) + 12);
    uint32_t entry = Load32(table + uint32_t(int32_t(int16_t(uint16_t(Load32(query + 8)))) * 8) + 4);
    uint32_t part = Load32(entry + 92) + (ctx.r4.u32 & 0xFFFF) * 64;
    // Flag 1 says that it has a resource
    if ((Load16(part + 32) & 1) == 0)
        return 0;
    return Call(ctx, base, list_pair_first_get, Load32(query + 24), Short(part + 34)) != kNone ? 1u : 0u;
})

// Tells whether nothing speaks against pausing: no game is running, or nothing waits to be done.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208CC70, game_may_pause, {
    // No game is running
    if (!GameIsRunning(objects::TlsSlot(ctx, tls::kGameGlobals)))
        return 1;
    return Load32(Load32(kMenuMessagesFirst) + 8) == 0 ? 1u : 0u;
})

// Finds a message among the 32 that are shown to the players or wait for that ("the host has left", say).
//   In:  r3 the list (1060 bytes each); r4 the user, or 255 for all; r5 which message; r6 its name, or 0
//   Out: r3 = the entry's address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82095E28, player_message_find, {
    uint32_t messages = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32, c = ctx.r6.u32;
    // Ask about one after the other, and stop at the first that fits
    for (uint32_t message = messages; message < messages + 32 * 1060; message += 1060)
        if (True(Call(ctx, base, player_message_matches, message, a, b, c)))
            return message;
    return 0;
})
