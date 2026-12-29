// Small functions from many places: controllers, ground height, sounds, physics contacts and colours.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(820950F8, controller_get_sign_in_info);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82105E70, physics_contact_end);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(82288C88, sound_layer_set);
H3_GAME_FUNCTION(822FA260, sound_channel_state_reset);
H3_GAME_FUNCTION(8233D7F8, object_push_now);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8246DDD8, session_get_active);
H3_GAME_FUNCTION(82526D28, swarm_get_nearest_creature_facing);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load8;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An element of one of the game's tables: which slot has the table, which element, and how large each one is
    uint32_t TlsElement(const PPCContext& ctx, uint32_t slot, uint32_t handle, uint32_t size)
    {
        return Load32(objects::TlsSlot(ctx, slot) + 68) + (handle & 0xFFFF) * size;
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store16(uint32_t address, uint32_t value) { h3::GuestRef<uint16_t>(address) = uint16_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    void StoreFloat(uint32_t address, double value) { h3::GuestRef<float>(address) = float(value); }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// Whether at least one of the four controllers is connected and may be used.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82096B40, any_controller_present, {
    GuestFrame buffer(ctx, base, 80);
    for (uint32_t i = 0; i < 4; i++)
        // Ask the system what the controller can do; 0 means that it answered, so there is one
        if (Truth(Call(ctx, base, console_is_online)) && Call(ctx, base, controller_get_sign_in_info, i, 4u, buffer.Address(0)) == 0)
            return 1;
    return 0;
})

// Gives how deep a point is in the water.
//   In:  r3 point; r5 passed on to water_find_at
//   Out: f1 = how far the surface is above it (less than 0 if the point is above the surface), or the smallest number there is when there
//        is no water
// (name unconfirmed)
H3_REPLACE_FLOAT(82122710, point_get_depth_in_water, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 80);
    uint32_t point = ctx.r3.u32;
    // Set the register by hand; and 65535 ("none") in the answer's place, as the original does
    ctx.f1.f64 = Real(kZero);
    Store16(buffer.Address(60), 0xFFFF);
    if (Truth(Call(ctx, base, water_find_at, 1u, point, ctx.r5.u32, buffer.Address(0))))
        return objects::LoadFloat(buffer.Address(0));
    return objects::LoadFloat(0x82022024);
})

// Is this console in the session of a party, and not on its way out of it?
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208C7E8, session_is_active, {
    GuestFrame buffer(ctx, base, 16);
    Store32(buffer.Address(0), 0);
    // There is none
    if (!Truth(Call(ctx, base, session_get_active, buffer.Address(0))))
        return 0;
    // Its address is on the stack now
    uint32_t session = Load32(buffer.Address(0));
    return session != 0 && !Truth(Call(ctx, base, session_is_leaving, session)) ? 1 : 0;
})

// Gives a sound channel new settings.
//   In:  r3 channel (36 bytes each); r4 settings {+92 one of them, +120 a second part}
//   Out: r3 is what sub_82288C88<sound_layer_set> left
// (name unconfirmed)
H3_REPLACE_INT(8213E2D8, sound_channel_apply, {
    uint32_t parameters = ctx.r4.u32;
    // Which voice does the channel use? (32 bytes each)
    int32_t voice = Short(Load32(kSoundChannels) + uint32_t(int32_t(int16_t(ctx.r3.u16))) * 36 + 12);
    // Reset the voice, and then set it
    Call(ctx, base, sound_channel_state_reset, kSoundPlaces + uint32_t(voice) * 32, Load32(parameters + 92));
    return Call(ctx, base, sound_layer_set, kSoundKinds, voice, parameters, parameters + 120);
})

// Gives how the player at one of this console's screens looks through their eyes (colours and so on).
//   In:  r3 which player at this console, or NONE
//   Out: r3 = the 268th byte on of their observer data (968 bytes each), or 0 when there is none
// (name unconfirmed: "appearance" is a guess)
H3_REPLACE_INT(82088CD0, player_mapping_get_appearance, {
    uint32_t user = ctx.r3.u32;
    // There is no such player, or no map is loaded
    if (user == kNone || Load32(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4) == kNone ||
        Load32(kActiveParts) == 0)
        return 0;
    // 255 means that it isn't set
    uint32_t data = objects::TlsSlot(ctx, tls::kObservers) + user * 968 + 4;
    return Load8(data + 280) != 255 ? data + 268 : 0;
})

// Gives bits 11 to 16 of a material's flags: one for each stage it is drawn in.
//   In:  r3 flags
//   Out: r3 = the six bits
// (name unconfirmed)
H3_REPLACE_INT(8209E200, material_flags_get_stages, { return (ctx.r3.u32 >> 11) & 0x3F; })

// Gives an actor's data about where it should go or hit; for a swarm it is that of its nearest member.
//   In:  r3 actor; r4 passed on for a swarm; r5 where to put it (52 bytes)
//   Out: r3 = 1, or the swarm function's answer
// (name unconfirmed: what the 52 bytes are isn't known)
H3_REPLACE_INT(820D1C58, actor_damage_or_copy, {
    // Is it a swarm (many small creatures with one mind)?
    uint32_t data = TlsElement(ctx, tls::kActors, ctx.r3.u32, 2700), out = ctx.r5.u32;
    if (Load8(data + 7) != 0 && Load32(data + 24) != kNone)
        return Call(ctx, base, swarm_get_nearest_creature_facing, Load32(data + 24), ctx.r4.u32, out);
    // A single one: copy the 52 bytes at +844
    Call(ctx, base, memory_copy, out, data + 844, 52u);
    return 1;
})

// Carries out all changes to objects that were put off, and empties their list.
//   In:  nothing (+0 how many, 32 bytes each)
//   Out: r3 is what the last change left
// (name unconfirmed)
H3_REPLACE_INT(82102B88, object_changes_flush, {
    uint32_t result = ctx.r3.u32, changes = objects::TlsSlot(ctx, tls::kDamageGlobals);
    for (int32_t i = 0; i < int32_t(Load32(changes)); i++)
    {
        // NONE at +28 means that the object is gone
        uint32_t change = changes + uint32_t(i) * 32;
        if (Load32(change + 28) != kNone)
            result = Call(ctx, base, object_push_now, change + 4);
        changes = objects::TlsSlot(ctx, tls::kDamageGlobals);
    }
    // The list is empty now
    Store32(changes, 0);
    Store32(changes + 2052, 0);
    Store32(changes + 2056, 0);
    Store8(changes + 2060, 0);
    return result;
})

// Tells the physics part of an object that a joint between two bodies has changed.
//   In:  r3 unused; r4 event {+8 and +12 the two bodies, +16 which of them it is about}
//   Out: r3 is what sub_82105E70 left
// (name unconfirmed)
H3_REPLACE_INT(82105DF0, constraint_notify_bodies, {
    uint32_t event = ctx.r4.u32, first = Load32(event + 8), second = Load32(event + 12);
    // Every body knows its physics part (144 bytes) by its property 2001. Put the body it is about first
    uint32_t component = Call(ctx, base, havok_body_get_object, second), a = second, b = first;
    if (Load32(event + 16) == first)
    {
        component = Call(ctx, base, havok_body_get_object, first);
        a = first;
        b = second;
    }
    return Call(ctx, base, physics_contact_end, Load32(Load32(kPhysicsBodies) + 68) + (component & 0xFFFF) * 144, event, a, b);
})

// Makes the effects of something that flew from one point to another (a hit on a surface).
//   In:  r3 from; r5 to; r4, r6, r7 and r8 passed on
//   Out: r3 is what sub_820C9B58<ai_sector_path_test> left
// (name unconfirmed)
H3_REPLACE_INT(8211D918, points_test_line, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame buffer(ctx, base, 64);
    uint32_t from = ctx.r3.u32, a = ctx.r4.u32, to = ctx.r5.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32;
    uint32_t direction = buffer.Address(0);
    // The direction is the difference, made one long
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(to + i) - Real(from + i)));
    Call(ctx, base, vector3d_normalize, direction);
    return Call(ctx, base, ai_sector_path_test, from, a, b, direction, c, c, d);
})

// Gives the screen's edges, starting at 0, 0. It is at least 8 wide and high.
//   In:  r3 where to put {top, left, bottom, right}, 16 bits each
//   Out: r3 = the address of the screen's size
// (name unconfirmed)
H3_REPLACE_INT(82131060, screen_get_rectangle, {
    uint32_t out = ctx.r3.u32;
    Store16(out, 0);
    Store16(out + 2, 0);
    uint32_t size = Call(ctx, base, video_mode_get);
    // The sizes have 32 bits, but only the lower 16 are used
    int32_t width = int16_t(uint16_t(Load32(size))), height = int16_t(uint16_t(Load32(size + 4)));
    Store16(out + 6, uint32_t(width > 8 ? width : 8));
    Store16(out + 4, uint32_t(height > 8 ? height : 8));
    return size;
})

// Turns a number from 0 to 1 into a byte (0 to 255) that never stands for more than the number.
//   In:  f3 the number
//   Out: r3 = the byte
// (name unconfirmed)
H3_REPLACE_INT(8219DFE8, real_to_byte_floor, {
    ppc::FlushModeOff flushModeOff(ctx);
    double fraction = ctx.f3.f64;
    // Times 255, and drop what is after the point
    uint32_t byte = uint8_t(ppc::Fctidz(Single(fraction * Real(0x82000A2C))));  // 255.0
    // Rounding can make that one too high. Turn it back into a number, and go down until it isn't above
    while (byte != 0 && fraction < (byte == 255 ? Real(kOne) : Single(double(byte) * Real(0x82039294))))  // 1 / 255
        byte--;
    return byte;
})
