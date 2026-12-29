// Questions about the game's state: network, sounds, camera, HUD, ammunition, texts (docs/ROADMAP.md 6.3).
//
// They only read. Where a called function needs a place for its answer, they use a piece of the stack
// (GuestFrame), which nobody else sees.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F9610, game_log);  // log
H3_GAME_FUNCTION(821264E8, network_sessions_active);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(8212B7D0, vectors_are_perpendicular_units);
H3_GAME_FUNCTION(8212B8F8, vector3d_in_world_bounds);
H3_GAME_FUNCTION(82205AF8, vector3d_is_finite);
H3_GAME_FUNCTION(823CFC80, network_session_has_waiting_peer);
H3_GAME_FUNCTION(824E43E8, hud_animation_position_get);

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;         // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;          // 1.0
    constexpr uint32_t kSmallest = 0x8203AA78;         // 0.001

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    void StoreReal(uint32_t address, double value) { h3::GuestRef<uint32_t>(address) = objects::SingleBits(value); }
    // A float whose 8 exponent bits are all on is infinite or not a number
    bool Finite(uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; }
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }

    // A finite value in [least, most].
    bool FiniteWithin(uint32_t address, double least, double most)
    {
        return Finite(address) && Real(address) >= least && Real(address) <= most;
    }

    // A widget collection's source (+8 set: +12).
    uint32_t WidgetSource(uint32_t holder) { return Load32(holder + 8) != 0 ? Load32(holder + 12) : 0; }

    // The index of the widget state's slot (84 bytes, key at +20) for the key, 5 for none.
    uint32_t WidgetSlot(uint32_t state, uint32_t key)
    {
        uint32_t i = 0;
        while (i < 5 && Load32(state + 20 + i * 84) != key)
            i++;
        return i;
    }
}

// Gives one object from a script's object list ("the third one in this list").
//   In:  r3 handle of the list; r4 which one, counted from 0
//   Out: r3 = the object's handle, or NONE when the list is shorter
// (name unconfirmed)
H3_REPLACE_INT(82120488, object_list_item_at, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return kNone;
    // A list knows its first entry, and each entry knows the next one
    uint32_t link = Load32(Load32(objects::TlsSlot(ctx, tls::kObjectLists) + 68) + (object & 0xFFFF) * 12 + 8), item = kNone;
    uint32_t links = objects::TlsSlot(ctx, tls::kObjectListEntries);
    // Walk along the links, counting down
    int32_t left = int16_t(ctx.r4.u32);
    do
    {
        item = kNone;
        // Each link has an object at +4, and at +8 the next link
        if (link != kNone)
        {
            uint32_t entry = Load32(links + 68) + (link & 0xFFFF) * Load32(links + 36);
            item = Load32(entry + 4);
            link = Load32(entry + 8);
        }
    } while (left-- > 0 && item != kNone);
    return item;
})

// Tells whether the network code is in the middle of something.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82126490, network_session_busy, {
    // Any session in use is reason enough
    uint32_t active = Call(ctx, base, network_sessions_active);
    if ((active & 0xFF) != 0)
        return active;
    // Otherwise only if others wait to join, and can (1: into the squad, 3: into the group)
    uint32_t state = Load32(kJoiningState + 472);
    return (state == 1 || state == 3) && Load32(kJoiningState + 476) != 0 ? 1u : active;
})

// Tells whether one of the three network sessions is in use or is changing.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821264E8, network_sessions_active, {
    constexpr uint32_t kStateOffset = 0x679F8;
    // The three sessions, or 0 while the network code isn't up. The original then reads its answer from near address
    // 0, and so do we
    bool ready = Load8(kLifeCycle) != 0;
    uint32_t squad = ready ? Load32(kLifeCycle + 88) : 0, target = ready ? Load32(kLifeCycle + 92) : 0;
    uint32_t group = ready ? Load32(kLifeCycle + 96) : 0;
    // The state of a session is at +0x679F8; 0 means that it isn't used
    if (Load32(target + kStateOffset) != 0)
        return 1;
    // States 4 to 9 are quiet ones, unless somebody waits in them
    uint32_t state = Load32(group + kStateOffset);
    if (state != 0 && (state < 4 || state >= 10 || (Call(ctx, base, network_session_has_waiting_peer, group) & 0xFF) != 0))
        return 1;
    // The squad's own session only counts when somebody waits in it
    return Load32(squad + kStateOffset) != 0 && (Call(ctx, base, network_session_has_waiting_peer, squad) & 0xFF) != 0 ? 1u : 0u;
})

// Steps through a list of network channels, and gives only those in use.
//   In:  r3 the one before, or 0 to begin
//   Out: r3 = the next one's address, or 0 when there are no more
// (name unconfirmed)
H3_REPLACE_INT(82126A50, channel_next_used, {
    constexpr uint32_t kBytes = 4328;
    constexpr uint32_t kEnd = kConnectionChannels + 0x20000 + 11800;
    uint32_t channel = ctx.r3.u32;
    // The network code isn't up
    if (Load8(kNetworkIsReady) == 0)
        return 0;
    // Start at the first, or one past the one before, and stop at one in use
    for (channel = channel == 0 ? kConnectionChannels + 4376 : channel + kBytes; channel < kEnd; channel += kBytes)
        if (Load32(channel + 2672) != 0)
            return channel;
    return 0;
})

// Reads one byte from a list that only has entries for some of 32 things.
//   In:  r3 the tables; r4 which list; r5 which of the 32 things; r6 which byte of its entry
//   Out: r3 = the byte, with its sign
// (name unconfirmed)
H3_REPLACE_INT(821274C8, packed_entry_byte, {
    // Each list has a mask with one bit for each of the 32 things that it has an entry for
    uint32_t tables = ctx.r3.u32, set = Load32(tables + 88) + ctx.r4.u32 * 36;
    // The entries stand in the order of the bits. So the number of bits that are on below ours is our entry's place
    uint32_t index = uint32_t(std::popcount(Load32(set + 12) & (objects::ShiftBit(ctx.r5.u32) - 1)));
    // Then look up the entry (84 bytes); the bytes are where its +40 says
    uint32_t entries = Load32(Load32(tables + 64) + Load32(set + 4) * 44 + 24);
    return uint32_t(objects::LoadS8(Load32(entries + index * 84 + 40) + ctx.r6.u32));
})

// Gives how far a point is from a disc (a flat round plate) in the map's structure.
//   In:  r3 the structure; r4 the disc {+4 its plane, +8 its middle, +20 its radius}; r5 the point
//   Out: f1 the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(82127C50, disc_distance, {
    uint32_t resource = ctx.r3.u32 + 880, disc = ctx.r4.u32, point = ctx.r5.u32;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // The structure's data is loaded only when needed; take the copy that is there
    uint32_t data = Load32(resource + 20) != 0 ? Call(ctx, base, tag_resource_data_get, resource + 12) : Load32(resource + 4);
    // Planes are 16 bytes: the direction the plane faces, and how far out it is
    uint32_t plane = Load32(Load32(data + 4) + 16) + Load32(disc + 4) * 16;
    // Three vectors on the stack: from the disc's middle to the point, and that split in two parts, along the
    // plane's direction and across it
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t offset = frame.Address(0), across = frame.Address(16), along = frame.Address(32);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreReal(offset + i, Single(Real(point + i) - Real(disc + 8 + i)));
    Call(ctx, base, vector3d_project, offset, plane, along, across);
    double radius = Real(disc + 20);
    // How far to the side of the middle, squared
    double square = Single(Real(across + 8) * Real(across + 8));
    square = Single(Real(across + 4) * Real(across + 4) + square);
    square = Single(Real(across) * Real(across) + square);
    // How high above the disc
    double height = Single(Real(plane + 8) * Real(along + 8));
    height = Single(Real(plane + 4) * Real(along + 4) + height);
    height = Single(Real(plane) * Real(along) + height);
    // Straight above or below the disc: the height is all
    if (!(square > Single(radius * radius)))
        return float(ppc::Abs(height));
    // Past the edge: Pythagoras, with how far past the edge and how high
    double beyond = Single(Single(std::sqrt(square)) - radius);
    return float(std::sqrt(Single(beyond * beyond + Single(height * height))));
})

// Works out how much higher or lower a sound is because it and the listener are moving (the Doppler effect, as when
// an ambulance passes).
//   In:  r3 which listener; r4 the sound {its position, +28 its velocity}
//   Out: f1 the change of pitch in cents (100 cents are one key on a piano)
// (name unconfirmed)
H3_REPLACE_FLOAT(82129E48, sound_doppler_pitch, {
    constexpr uint32_t kSpeedOfSound = 0x8203AA68, kLeastRatio = 0x82029C6C, kMostRatio = 0x8202A1A4;
    constexpr uint32_t kMostRatioDouble = 0x82058960, kLeastRatioDouble = 0x82058958;
    constexpr uint32_t kCentsPerLog = 0x82000D10;  // 1731.234
    // Listeners are 80 bytes each
    uint32_t source = ctx.r4.u32, listener = Load32(kSoundSystem) + ctx.r3.u32 * 80 + 172;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // The direction from the listener to the sound
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t line = frame.Address(0), velocity = frame.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreReal(line + i, Single(Real(source + i) - Real(listener + 52 + i)));
    // Make its length 1, and turn the listener's velocity into the world's directions
    Call(ctx, base, vector3d_normalize, line);
    Call(ctx, base, matrix4x3_transform_vector, listener + 12, listener + 64, velocity);
    double x = Real(line), y = Real(line + 4), z = Real(line + 8);
    // Only the part of each velocity along that direction changes the pitch: that is what the dot product gives
    double toward = Single(Real(velocity + 8) * z + Single(Real(velocity) * x));
    toward = Single(-(Real(velocity + 4) * y + toward));
    double away = Single(Real(source + 36) * z + Single(Real(source + 32) * y));
    away = Single(Real(source + 28) * x + away);
    // How fast sound travels, and a smallest number so that we never divide by 0
    double sound = Real(kSpeedOfSound), least = Real(kSmallest);
    double speed = Single(away + sound);
    if (!(speed > least))
        speed = least;
    // How many times faster the sound's waves arrive than they were sent, between 1/8 and 4
    double ratio = Single(Single(sound - toward) / speed);
    if (ratio > Real(kLeastRatio))
    {
        if (!(ratio < Real(kMostRatio)))
            ratio = ppc::LoadDouble(kMostRatioDouble);
    }
    else
        ratio = ppc::LoadDouble(kLeastRatioDouble);
    // Pitch is heard as a ratio, so take the logarithm; 1200 / ln 2 = 1731.23 turns that into cents
    ctx.f1.f64 = Single(ratio);
    Call(ctx, base, game_log);
    return float(Single(ctx.f1.f64) * Real(kCentsPerLog));
})

// Finds the screen on which a user chooses whom the camera watches (after death, or in a film).
//   In:  r3 controller: the user's controller
//   Out: r3 = the screen, or 0 when it isn't open
// (name unconfirmed)
H3_REPLACE_INT(8212AC48, user_find_watching_screen, {
    uint32_t slot = ctx.r3.u32;
    // Look for the kind 0x100CB first, and for 0x100CC when there is none
    uint32_t entry = Call(ctx, base, slot_list_find_last, kMenus, slot, menu::kObserverCameraListScreen);
    return entry != 0 ? entry : Call(ctx, base, slot_list_find_last, kMenus, slot, menu::kObserverCameraListSplitscreen);
})

// Checks an order to the camera, so that a mistake in it can't break the picture.
//   In:  r3 the order's address {+0 flags, +4 and +16 positions, +36 distance, +40 field of view, +44 forward,
//        +56 up, +68 velocity, +148 time}
//   Out: r3 = 1 when everything in it makes sense
// (name unconfirmed)
H3_REPLACE_INT(8212B648, camera_observer_valid, {
    uint32_t command = ctx.r3.u32;
    // No order at all
    if (command == 0)
        return 0;
    // Bit 0 says whether the order is used; if not, nothing in it matters
    if ((Load32(command) & 1) == 0)
        return 1;
    // Forward and up have to stand at a right angle, both positions have to be inside the world, and the velocity
    // has to be real numbers
    if ((Call(ctx, base, vectors_are_perpendicular_units, command + 44, command + 56) & 0xFF) == 0
        || (Call(ctx, base, vector3d_in_world_bounds, command + 4) & 0xFF) == 0
            || (Call(ctx, base, vector3d_in_world_bounds, command + 16) & 0xFF) == 0
        || (Call(ctx, base, vector3d_is_finite, command + 68) & 0xFF) == 0)
        return 0;
    // And three numbers have to be within their limits: the distance (to 50000), the field of view (1 to 150
    // degrees, in radians) and the time (to an hour)
    constexpr uint32_t kMostDistance = 0x82761478, kLeastView = 0x82761458, kMostView = 0x8276145C, kMostTime = 0x82035D9C;
    return FiniteWithin(command + 36, Real(kRealZero), Real(kMostDistance))
            && FiniteWithin(command + 40, Real(kLeastView), Real(kMostView))
            && FiniteWithin(command + 148, Real(kRealZero), Real(kMostTime))
        ? 1u
        : 0u;
})

// Gives a value from an animation of the HUD (the display with health, ammo and radar), at the time it has reached.
//   Out: f1 the value; 1 when no animation is running
// (name unconfirmed: "intro" and "scale" are guesses)
H3_REPLACE_FLOAT(8212BC50, hud_intro_scale_get, {
    // The HUD's globals start with the tag of the running animation, then its time at +8
    uint32_t playing = objects::TlsSlot(ctx, tls::kCortanaEffect), tag = Load32(playing);
    float one = objects::LoadFloat(kRealOne);
    if (tag == kNone)
        return one;
    // Each of these steps can end at "there isn't any"
    uint32_t definition = objects::RawTagAddress(tag);
    if (Load32(definition + 80) == 0)
        return one;
    uint32_t block = Load32(definition + 84);
    if (block == 0 || Load32(block) == 0)
        return one;
    // The function writes three numbers; we want the first. The other two can go to the same place
    GuestFrame frame(ctx, base, 112 - 80);
    Call(ctx, base, hud_animation_position_get, Load32(block + 4), Load32(playing + 8), frame.Address(0), frame.Address(8),
        frame.Address(8));
    return objects::LoadFloat(frame.Address(0));
})

// Counts the rounds a player has left for a weapon.
//   In:  r3 weapon handle; r4 which of its magazines; r5 1 for only this weapon
//   Out: r3 = the rounds, with those in other weapons of the same kind that the same unit carries
// (name unconfirmed)
H3_REPLACE_INT(82130378, weapon_ammo_total, {
    // A weapon's magazines are 24 bytes each, with the rounds at +570 from the start of its data
    uint32_t weapon = ctx.r3.u32, offset = ctx.r4.u32 * 24 + 570;
    uint32_t data = ObjectData(ctx, weapon), holder = Load32(data + 364);
    uint32_t rounds = uint32_t(objects::LoadS16(data + offset));
    // Nobody carries it, or only this one counts
    if (holder == kNone || (ctx.r5.u32 & 0xFF) != 0)
        return rounds;
    // A unit has four places for weapons
    uint32_t carried = ObjectData(ctx, holder) + 608;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t other = Load32(carried + i * 4);
        // Empty, or the weapon we have counted already
        if (other == kNone || other == weapon)
            continue;
        // Another one with the same tag shares its rounds
        uint32_t otherData = ObjectData(ctx, other);
        if (Load32(otherData) == Load32(data))
            rounds += uint32_t(objects::LoadS16(otherData + offset));
    }
    return rounds;
})

// Counts how many of 16 places are in use.
//   In:  r3 the places (24 bytes each)
//   Out: r3 = how many have both their bytes at +20 and +23 set
// (name unconfirmed)
H3_REPLACE_INT(82130D90, slots_in_use_count, {
    uint32_t count = 0;
    for (uint32_t i = 0, slot = ctx.r3.u32; i < 16; i++, slot += 24)
        if (Load8(slot + 23) != 0 && Load8(slot + 20) != 0)
            count++;
    return count;
})

// Finds which of 8 spheres (balls in space) a point is in.
//   In:  r3 the spheres {+0 used, +16 the middle, +28 and +32 two radii}; r4 the point; r5 1 for the second radius
//   Out: r3 = the first one's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82132478, sphere_list_find, {
    // Which of the two radii to use
    uint32_t sphere = ctx.r3.u32, point = ctx.r4.u32, radiusAt = (ctx.r5.u32 & 0xFF) != 0 ? 32 : 28;
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 8; i++, sphere += 40)
    {
        // Not in use
        if (Load8(sphere) == 0)
            continue;
        // Compare the squares of the distance and the radius: that saves a square root
        double radius = Real(sphere + radiusAt);
        double x = Single(Real(sphere + 16) - Real(point)), y = Single(Real(sphere + 20) - Real(point + 4));
        double z = Single(Real(sphere + 24) - Real(point + 8));
        if (Single(y * y + Single(x * x + Single(z * z))) < Single(radius * radius))
            return i;
    }
    return kNone;
})

// Tells whether something a HUD widget depends on is true now.
//   In:  r3 the state; r4 and r5 two lists of what it depends on; r6 which weapon's part of the state, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82135D90, widget_flags_any, {
    uint32_t state = ctx.r3.u32;
    // There are up to 5 weapons in the state; 5 means "none of them"
    uint32_t slot = ctx.r6.u32 == kNone ? 5 : WidgetSlot(state, ctx.r6.u32);
    // A list has flags about the player, and flags about the weapon. One match in either is enough
    for (uint32_t source : { WidgetSource(ctx.r5.u32), WidgetSource(ctx.r4.u32) })
        if (source != 0
            && ((Load32(state + 1052) & Load16(source + 32)) != 0
                || (slot < 5 && (Load16(state + slot * 84 + 36) & Load16(source + 34)) != 0)))
            return 1;
    return 0;
})

// Turns how far a stick is pushed into how much it does, so that small movements can be finer.
//   In:  r3 the curve {+4, +8}; f1 how strongly it is bent; f2 how far the stick is, 0 to 1
//   Out: f1 0 to 1
// (name unconfirmed: that it is for a stick is a guess)
H3_REPLACE_FLOAT(821A65F8, response_curve_value, {
    uint32_t curve = ctx.r3.u32;
    double exponent = ctx.f1.f64, input = ctx.f2.f64;
    double one = Real(kRealZero - 800), least = Real(kSmallest);
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    // What the curve's two numbers add up to
    double share = Single(one - Real(curve + 8));
    share = Single(ppc::Fnmsub(share, Single(one - Real(curve + 4)), one));
    // Move the input that much closer to 1
    double value = Single(share * Single(one - input) + input);
    // Too small to work with
    if (!(exponent > least) || !(value > least))
        return objects::LoadFloat(kRealZero);
    // Keep it between 0 and 1
    if (value > 0.0)
    {
        if (!(value < one))
            value = one;
    }
    else
        value = 0.0;
    // Bend it: raise it to the power of 1 / exponent. (The game's power function takes f1 and f2)
    ctx.f2.f64 = Single(one / exponent);
    ctx.f1.f64 = value;
    Call(ctx, base, game_pow);
    return float(ctx.f1.f64);
})

// Counts the characters of a text, up to 256.
//   In:  r3 the text
//   Out: r3 = the count
// (name unconfirmed)
H3_REPLACE_INT(821AAF98, string_length_256, {
    uint32_t length = 0;
    // A text ends at the first 0
    while (length < 256 && Load8(ctx.r3.u32 + length) != 0)
        length++;
    return length;
})

// Tells whether a character is some kind of space (many alphabets have their own).
//   In:  r3 the character (16 bits)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AB328, character_is_space, {
    constexpr uint32_t kRanges = 0x8203B548;  // ranges of letters: the first and the last of each
    uint32_t character = ctx.r3.u32 & 0xFFFF;
    // The 12 ranges are sorted, so look in the middle and go on with the half that can still have the character
    for (int32_t low = 0, high = 11; low <= high;)
    {
        int32_t middle = (low + high) / 2;
        // Each range is two 16-bit numbers: its first and its last character
        uint32_t range = kRanges + uint32_t(middle) * 4;
        if (character < Load16(range))
            high = middle - 1;
        else
        {
            if (character <= Load16(range + 2))
                return 1;
            low = middle + 1;
        }
    }
    return 0;
})
