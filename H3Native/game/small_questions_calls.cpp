// Small functions that answer one question each: about the running game, the network games, the players, and where something is.
//
// They only read, or call other functions of the game in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82082168, game_strspn);  // text_count_leading
H3_GAME_FUNCTION(82082218, game_strpbrk);  // text_find_any
H3_GAME_FUNCTION(8208A348, controller_get_player_number);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208B7E8, current_session_get_membership);
H3_GAME_FUNCTION(82090020, embedded_data_find);
H3_GAME_FUNCTION(8209BB88, level_find_leaf_of_point);  // finds the leaf of the level's BSPs that a place is in
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E788, structure_bsp_leaf_get_cluster_reference);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820D76B8, object_get_animation_channel);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(8219F3B0, shared_state_begin_reading);  // takes the game state's lock, if this thread doesn't have it
H3_GAME_FUNCTION(8219F408, stored_settings_release);  // gives it back
H3_GAME_FUNCTION(82216E40, player_control_apply);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(8234B6B0, weapon_slot_muzzle_get);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    // Slot kGame has the running game {.., +16 its kind, +20 (byte) its state, .., +332 (short) difficulty, .., +340 skulls}
    constexpr uint32_t kCampaign = 1;         // a kind of game

    // The bit of a letter in a set of 256 bits
    struct LetterSet
    {
        uint32_t words[8] = {};
        explicit LetterSet(uint32_t text)
        {
            for (; Load8(text) != 0; ++text)
                words[Load8(text) >> 5] |= 1u << (Load8(text) & 31);
        }
        bool Has(uint8_t letter) const { return (words[letter >> 5] >> (letter & 31) & 1) != 0; }
    };
}

// Counts how many letters at the start of a text are all from a set of letters.
//   In:  r3 text; r4 the letters, as a text
//   Out: r3 = how many
// (name of the C function)
H3_REPLACE_INT(82082168, strspn, {
    const uint32_t text = ctx.r3.u32;
    const LetterSet letters(ctx.r4.u32);
    uint32_t count = 0;
    // The 0 at the end of the text is never in the set
    while (letters.Has(Load8(text + count)))
        ++count;
    return count;
})

// Finds the first letter of a text that is one of a set of letters.
//   In:  r3 text; r4 the letters, as a text
//   Out: r3 = its address, or 0
// (name of the C function)
H3_REPLACE_INT(82082218, strpbrk, {
    const LetterSet letters(ctx.r4.u32);
    for (uint32_t at = ctx.r3.u32; Load8(at) != 0; ++at)
        if (letters.Has(Load8(at)))
            return at;
    return 0;
})

// Gives the next part of a path like "a\b\c", and ends it there. The backslash becomes the end of the text.
//   In:  r3 the path, or 0 to go on with the last one; r6 the address of where to go on
//   Out: r3 = the part, or 0 when there is no more
// (name unconfirmed)
H3_REPLACE_INT(820820D0, path_take_part, {
    constexpr uint32_t kBackslash = 0x8203CEF4;
    const uint32_t nextAt = ctx.r6.u32;
    uint32_t at = ctx.r3.u32 != 0 ? ctx.r3.u32 : Load32(nextAt);
    GuestFrame frame(ctx, base, 48);
    // Several backslashes in a row count as one
    if (at != 0)
        at += Call(ctx, base, game_strspn, at, kBackslash);
    // Nothing more follows
    if (at != 0 && Load8(at) == 0)
        at = 0;
    const uint32_t part = at;
    if (at != 0)
        at = Call(ctx, base, game_strpbrk, at, kBackslash);
    if (at != 0)
    {
        Store8(at, 0);
        ++at;
    }
    Store32(nextAt, at);
    return part;
})

// Gives where a thread may read the game's state. If another thread changes it just now, it waits for the end of that.
//   Out: r3 = the address, or 0 when the state isn't shared yet or the game's own thread asks (it has better ways)
// (name unconfirmed)
H3_REPLACE_INT(82084468, game_state_get_for_reading, {
    constexpr uint32_t kGameThread = 3;
    if (Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kGameThread)
        return 0;
    GuestFrame frame(ctx, base, 32);
    // Wait until nobody writes. After that it may be read
    const uint32_t guard = frame.Address(0);
    Call(ctx, base, shared_state_begin_reading, guard);
    const uint32_t state = TlsSlot(ctx, tls::kPreferences) + 72;
    Call(ctx, base, stored_settings_release, guard);
    return state;
})

// Is the graphics chip still busy with a group of commands?
//   In:  r3 the number of the group, or 0
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82085690, device_is_busy_with, {
    constexpr uint32_t kDevicePlace = 0x820006B8;
    const uint32_t number = ctx.r3.u32;
    if (number == 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t device = Load32(Load32(kDevicePlace));
    // If these commands weren't even sent, send them now
    if (number == Load32(device + 10908))
        Call(ctx, base, device_begin_command_part, device);
    // Counted from the newest group back, so that it doesn't matter when the numbers start again from 0
    const uint32_t newest = Load32(device + 10908), done = Load32(Load32(device + 10896));
    return newest - number < newest - done ? 1 : 0;
})

// How many copies does a texture have, each with half the size of the one before?
//   In:  r3 the texture's description for the graphics chip
//   Out: r3 = how many, with the full size
// (name unconfirmed)
H3_REPLACE_INT(82087890, texture_count_levels, { return (Load32(ctx.r3.u32 + 44) >> 6 & 15) + 1; })

// Does a player of the network game talk right now?
//   In:  r3 which player
//   Out: r3 = 1 if so
// (name unconfirmed: it asks the object for the players' voices)
H3_REPLACE_INT(8208A238, network_player_is_talking, {
    const uint32_t player = ctx.r3.u32;
    if (Load8(kVoices + 953) == 0 || (Load8(kVoices + 756 + player * 20) & 1) == 0 || Load8(kVoiceEngine + 4) == 0)
        return 0;
    GuestFrame frame(ctx, base, 16);
    const uint32_t object = Load32(kVoiceEngine);
    return CallMethod(ctx, base, object, 52, player) != 0 ? 1 : 0;
})

// Gives the number of the network account of whoever uses a controller.
//   In:  r3 user: {.., +2 (2 bytes) which controller}
//        r4 name: gets the number, 8 bytes
//   Out: r3 = r4; all 0 when nobody uses it
// (name unconfirmed)
H3_REPLACE_INT(8208A2C8, controller_get_account_number, {
    const uint32_t name = ctx.r4.u32;
    const int32_t controller = Short(ctx.r3.u32 + 2);
    GuestFrame frame(ctx, base, 16);
    if (controller < 0 || controller >= 4 || !True(Call(ctx, base, controller_get_player_number, uint32_t(controller), name, 1u)))
        Store64(name, 0);
    return name;
})

// Gives one of the bytes that say what is drawn of the level now.
//   Out: r3 = byte 5 of it, or 0 without a level
// (name unconfirmed)
H3_REPLACE_INT(8208B4D8, level_drawing_get_flag, {
    const uint32_t drawing = TlsSlot(ctx, tls::kCinematics);
    return drawing != 0 ? Load8(drawing + 5) : 0;
})

// Gives one number about the running network game: the fifth one that session_get_details can tell.
//   Out: r3 = the number, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208B790, network_game_get_number, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t number = frame.Address(16);
    // The ninth and the tenth value are on the stack
    Store32(frame.Address(12), 0);
    Store32(frame.Address(4), 0);
    Store32(number, 0);
    Call(ctx, base, current_session_get_membership, 0u, 0u, 0u, 0u, number, 0u, 0u, 0u);
    return Load32(number);
})

// Closes the window of the network game that is open now, unless it is closing already.
//   In:  r3 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8208B8E8, screen_close_current, {
    constexpr uint32_t kIsClosing = 188, kClose = 192;  // the places of two functions in the object's table
    GuestFrame frame(ctx, base, 16);
    const uint32_t screen = Call(ctx, base, menu_page_find_for_controller, ctx.r3.u32);
    if (screen == 0)
        return 0;
    const uint32_t isClosing = CallMethod(ctx, base, screen, kIsClosing);
    if (True(isClosing))
        return isClosing;
    return CallMethod(ctx, base, screen, kClose, 0u, 1u);
})

// Gives the settings for network games that were loaded from the server, if they are complete.
//   Out: r3 = their address, or 0
// (name unconfirmed)
H3_REPLACE_INT(8208FFC0, network_settings_get, {
    constexpr uint32_t kFullSize = 20684;
    GuestFrame frame(ctx, base, 32);
    const uint32_t settings = frame.Address(0), size = frame.Address(4);
    Store32(settings, 0);
    Store32(size, 0);
    Call(ctx, base, embedded_data_find, 1u, settings, size);
    return Load32(size) >= kFullSize ? Load32(settings) : 0;
})

// Is the running game in state 4 or 5?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(820905C8, game_state_is_4_or_5, {
    const int32_t state = Byte(TlsSlot(ctx, kGame) + 20);
    return state == 4 || state == 5 ? 1 : 0;
})

// Does the simulation (which keeps the game the same on all consoles) run, and is it ready?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82090958, simulation_is_ready, {
    return Load8(kSimulation) != 0 && Load8(kSimulation + 3) != 0 ? 1 : 0;
})

// Turns one of eight levels into one of five.
//   In:  r3 0 to 7
//   Out: r3 = 0 to 4; 0 for all others
// (name unconfirmed)
H3_REPLACE_INT(82093358, level_of_eight_to_five, {
    constexpr uint8_t kLevels[] = { 0, 1, 1, 1, 2, 2, 3, 4 };
    return ctx.r3.u32 <= 7 ? kLevels[ctx.r3.u32] : 0;
})

// Gives the session of the running network game.
//   In:  r3 where to put its address, or 0
//   Out: r3 = 1 when there is one that is in use
// (name unconfirmed)
H3_REPLACE_INT(82094818, network_game_get_session, {
    constexpr uint32_t kState = 0x679F8;  // where a session has its state; 0: not in use
    const uint32_t sessionTo = ctx.r3.u32;
    if (Load8(kLifeCycle) == 0)
        return 0;
    const uint32_t session = Load32(kLifeCycle + 96);
    if (Load32(session + kState) == 0)
        return 0;
    if (sessionTo != 0)
        Store32(sessionTo, session);
    return 1;
})

// Gives the outermost object that an object is attached to: for a gun in the hands of a driver, the vehicle.
//   In:  r3 object, or -1
//   Out: r3 = the outermost one; the object itself when it isn't attached to anything
// (name unconfirmed)
H3_REPLACE_INT(82099EA0, object_get_outermost, {
    uint32_t outermost = kNone;
    for (uint32_t object = ctx.r3.u32; object != kNone; object = Load32(Data(ctx, object) + 16))
        outermost = object;
    return outermost;
})

// Finds the piece of a BSP that a place is in. The BSP cuts space in two with a plane, each half again with another one, and so on.
//   In:  r3 the BSP {.., +4 the cuts (8 bytes each), .., +16 the planes (four numbers each)}; r5 the place
//   Out: r3 = which leaf, or NONE when the place is inside of something solid
// (name unconfirmed)
H3_REPLACE_INT(8209BC18, bsp3d_find_leaf, {
    constexpr int32_t kIsLeaf = 1 << 23;
    const uint32_t cuts = Load32(ctx.r3.u32 + 4), planes = Load32(ctx.r3.u32 + 16), place = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8), zero = Real(kZero);
    int32_t next = 0;
    do
    {
        // One cut: 16 bits for the plane, 24 for what is behind it, 24 for what is in front of it
        const uint64_t cut = Load64(cuts + (uint32_t(next) << 3 & 0x03FFFFF8));
        const uint32_t plane = planes + uint32_t(int32_t(int16_t(cut))) * 16;
        // How far is the place from the plane? Below zero it is behind it
        double distance = Single(Real(plane + 4) * y);
        distance = Single(Real(plane + 8) * z + distance);
        distance = Single(Real(plane) * x + distance);
        distance = Single(distance - Real(plane + 12));
        next = distance < zero ? int32_t(int64_t(cut << 24) >> 40) : int32_t(int64_t(cut) >> 40);
    } while ((next & kIsLeaf) == 0);
    return next == -1 ? kNone : uint32_t(next) & 0x7FFFFF;
})

// Looks what is hit on the straight way from one place to another.
//   In:  r3 what can be hit (bits); r4 from; r5 to; r6, r7 things that can't be hit; r8 where to put what was hit
//   Out: r3 = 1 if something was hit
// (name unconfirmed)
H3_REPLACE_INT(8209D590, collision_test_between, {
    const Whole what{ctx.r3.u64};  // two words of flags in one register: what the line can hit
    const uint32_t from = ctx.r4.u32, to = ctx.r5.u32, except = ctx.r6.u32, alsoExcept = ctx.r7.u32, hit = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t way = frame.Address(0);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Real(to + i) - Real(from + i)));
    return Call(ctx, base, collision_test_vector, what, 0u, from, way, except, alsoExcept, kNone, hit);
})

// Sets which way a player looks, such as when they start or come out of a teleporter.
//   In:  r3 which player on this console; r4 the direction
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A06D0, player_control_set_direction, {
    constexpr uint32_t kControlSize = 236, kFullTurn = 0x820249C8;  // 2 pi
    const uint32_t player = ctx.r3.u32, angles = TlsSlot(ctx, tls::kPlayerControlGlobals) + player * kControlSize + 28;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, vector3d_to_angles, angles, ctx.r4.u32);
    // The angle around goes from 0 to a full turn
    if (Real(angles) < Real(kZero))
        StoreFloat(angles, Single(Real(angles) + Real(kFullTurn)));
    return Call(ctx, base, player_control_apply, player);
})

// Prepares a stream of bits, which network messages and saved games are packed in, to start from its first bit.
//   In:  r3 the stream {+0 its memory, .., +12 what it does, +16 how many bytes come first, .., +44 where it is now, .. counters};
//        r4 what it will do (to write, to read ..)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820A2788, bit_stream_start, {
    const uint32_t stream = ctx.r3.u32, memory = Load32(stream);
    Store32(stream + 12, ctx.r4.u32);
    Store32(stream + 16, 1);
    Store8(stream + 20, 0);
    // All counters begin with 0
    for (uint32_t at : { 24, 28, 32, 36, 40, 48, 52, 152, 156 })
        Store32(stream + at, 0);
    Store32(stream + 44, memory);
    return stream;
})

// How difficult is the game?
//   Out: r3 = 0 easy, 1 normal, 2 heroic, 3 legendary. Always 1 outside of the campaign
// (name unconfirmed)
H3_REPLACE_INT(820AACA8, game_get_difficulty, {
    const uint32_t game = TlsSlot(ctx, kGame);
    return Load32(game + 16) == kCampaign ? uint32_t(Short(game + 332)) : 1;
})

// Is one of the campaign's skulls switched on? (They make the game harder, or funnier)
//   In:  r3 which one, 0 to 8
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(820C3F98, game_skull_is_on, {
    const uint32_t game = TlsSlot(ctx, kGame), skull = ctx.r3.u32;
    const uint32_t skulls = Load32(game + 16) == kCampaign ? Load32(game + 340) : 0;
    return skull < 9 ? skulls >> skull & 1 : 0;
})

// Gives a number that depends on how difficult the game is now, such as how much damage enemies do.
//   In:  r3 which number
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(820C3FF0, game_get_value_for_difficulty, {
    const uint32_t game = TlsSlot(ctx, kGame);
    const uint32_t difficulty = Load32(game + 16) == kCampaign ? uint32_t(Short(game + 332)) : 1;
    Call(ctx, base, game_difficulty_get_real_value, ctx.r3.u32, difficulty);
    return ctx.f1.f64;
})

// Finds the memory that a level's script means: something of the thread itself, or one of the script's variables.
//   In:  r3 the thread; r4 what {(short) which kind, (short) number}
//   Out: r3 = the address, or 0
// (name unconfirmed)
H3_REPLACE_INT(820AB6C8, hs_reference_get_address, {
    constexpr uint32_t kFirstOfLevel = 1262;     // the game's own variables come first
    constexpr uint32_t kIsOfGame = 0x8000;       // a bit of the number
    const uint32_t thread = ctx.r3.u32, reference = ctx.r4.u32, number = reference & 0xFFFF;
    switch (reference >> 16)
    {
    case 1:  // on the thread's stack
        return thread + 36 + uint32_t(int32_t(int16_t(number)));
    case 2:  // a variable
    {
        const uint32_t which = (number & 0x7FFF) + ((number & kIsOfGame) != 0 ? 0 : kFirstOfLevel);
        return Load32(TlsSlot(ctx, tls::kHsGlobals) + 68) + which * 8 + 4;
    }
    case 3:  // the thread's result
        return thread + 20;
    default:
        return 0;
    }
})

// Notes in which part of the level something is.
//   In:  r3 where to put it {(byte) BSP, (byte) cluster, +2 (short) leaf}; r4 BSP; r5 its leaf, or -1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820BAC68, map_place_set, {
    constexpr uint32_t kBspSize = 108;
    const uint32_t place = ctx.r3.u32, bsp = ctx.r4.u32, leaf = ctx.r5.u32;
    Store16(place + 2, leaf);
    // Outside of the level
    if (leaf == kNone)
        Store16(place, 0xFFFF);
    else
    {
        // The BSP knows the cluster of each of its leaves
        const uint32_t structure = Load32(Load32(Load32(kScenario) + 24) + bsp * kBspSize + 12);
        Store16(place, (bsp & 0xFF) << 8 | Load8(Load32(TagData(structure) + 52) + leaf));
    }
    return place;
})

// Gives where the muzzle of the weapon is that a unit holds in its first hand.
//   In:  r3 the unit; r5 where to put it
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_INT(820C04A8, unit_get_muzzle, {
    const uint32_t unit = Data(ctx, ctx.r3.u32);
    const int32_t hand = Byte(unit + 602);  // which of its four weapons
    const uint32_t weapon = hand == -1 ? kNone : Load32(unit + 608 + uint32_t(hand) * 4);
    return weapon == kNone ? 0 : Call(ctx, base, weapon_slot_muzzle_get, weapon, 0u, ctx.r5.u32);
})

// In which BSP (a large part of the level, such as one hall) is a place?
//   In:  r3 the place
//   Out: r3 = which one, or -1 when it is outside
// (name unconfirmed)
H3_REPLACE_INT(820C14A8, scenario_get_bsp_at, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t bsp = frame.Address(0), leaf = Call(ctx, base, level_find_leaf_of_point, ctx.r3.u32, bsp);
    if (leaf == kNone)
        return kNone;
    // {BSP, cluster}: the BSP is in the higher byte
    return uint32_t(int32_t(int16_t(Call(ctx, base, structure_bsp_leaf_get_cluster_reference, Load32(bsp), leaf))) >> 8);
})

// Does an object do something right now that must not be disturbed?
//   In:  r3 the object; r4, r5 passed on
//   Out: r3 = 1 for the kinds 8, 9, 106 and 666 of what it does
// (name unconfirmed)
H3_REPLACE_INT(820C15D0, object_action_is_special, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t kind = Load32(Call(ctx, base, object_get_animation_channel, ctx.r3.u32, ctx.r4.u32) + 4);
    return kind == 8 || kind == 9 || kind == 106 || kind == 666 ? 1 : 0;
})

// May something be used, as far as its kind and its flags say?
//   In:  r3 {+0 (short) kind, +2 (short) flags}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(820C7868, target_kind_is_allowed, {
    constexpr uint32_t kEitherForbids = 1u << 6 | 1u << 5;
    // Only kinds 2 and 3 have flags that can forbid it
    switch (Load16(ctx.r3.u32))
    {
    case 2:
        return 0;
    case 3:
        return (Load16(ctx.r3.u32 + 2) & kEitherForbids) == 0 ? 1 : 0;
    default:
        return 1;
    }
})

// In which part of the level is a place that stands on the ground? It asks for a place a little higher, as the ground itself is solid.
//   In:  r3 the place; r4 where to put it {(byte) BSP, (byte) cluster, +2 (short) leaf}
//   Out: r3 = 1, or 0 when it is outside of the level
// (name unconfirmed)
H3_REPLACE_INT(820C8A60, map_place_find_on_ground, {
    constexpr uint32_t kALittle = 0x82022DBC;  // 0.1
    const uint32_t place = ctx.r3.u32, found = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t higher = frame.Address(0);
    StoreFloat(higher, Real(place));
    StoreFloat(higher + 4, Real(place + 4));
    StoreFloat(higher + 8, Single(Real(place + 8) + Real(kALittle)));
    Call(ctx, base, cluster_reference_from_point, found, higher);
    return Byte(found) != -1 ? 1 : 0;
})
