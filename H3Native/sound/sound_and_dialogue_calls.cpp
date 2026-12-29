// Sound and spoken lines (docs/ROADMAP.md 6.4).
//
// How loud a line of dialogue is, sounds attached to objects, and one that is in the wrong place: setting up a player's view.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_sound.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(821A1CF0, map_get_progress);
H3_GAME_FUNCTION(821A35D0, sound_fade_out);
H3_GAME_FUNCTION(821F0370, map_get_ready_state);
H3_GAME_FUNCTION(821F04D8, sound_get_dialogue_volume);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821FD070, sound_play_without_place);
H3_GAME_FUNCTION(821FE310, looping_sound_start);
H3_GAME_FUNCTION(822ABD18, cache_get_progress);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp

namespace
{
    using namespace h3::native::helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;

    // The s16 at an address, sign-extended.
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
}

// Works out how loud a sound should be while characters are talking.
//   In:  r4 which speaker, or -1; r5 the sound
//   Out: f1 = the average of the sound's own volume and a second one: half for unimportant lines, that of the
//        running conversation when the line is part of it, else full. Only the first in a cutscene or pause
// (name unconfirmed)
H3_REPLACE_DOUBLE(821F04D8, sound_get_dialogue_volume, {
    uint32_t speaker = ctx.r4.u32, sound = ctx.r5.u32;
    GuestFrame frame(ctx, base, 320);
    uint32_t name = frame.Address(0);
    // The sound's own volume comes back in f1
    ctx.r4.u64 = sound;
    ctx.r5.u64 = 0;
    Call(ctx, base, map_get_progress);
    double volume = ctx.f1.f64;
    constexpr uint32_t kBase = 0x82022DC0;  // 0.5
    // The second volume: half (0.5) unless something below says otherwise
    double other = Real(kBase - 2212);
    // How important is the line? 4 and up is always at full volume
    uint32_t kind = Call(ctx, base, map_get_ready_state, kNone, sound);
    switch (kind)
    {
    case 0:
    case 1:
        break;
    case 2:
    case 3:
    {
        // Is a conversation running?
        uint32_t conversation = Load32(kResourceStore + 8);  // +8 leads to what is known about the loaded file
        if (conversation != 0 && Load32(conversation + 40) != kNone)
        {
            Store8(name, 0);
            Call(ctx, base, map_name_make_path, sound, name);
            // Is this line the one it is at now? Compare the names
            if (Load8(conversation + 607) == 0 && Call(ctx, base, game_strncmp, conversation + 88, name, 256u) == 0)
            {
                // And the speaker, where -1 stands for anybody
                int32_t wanted = int16_t(speaker);
                if (wanted == -1 || int32_t(Load32(conversation + 84)) == wanted)
                {
                    Call(ctx, base, cache_get_progress, conversation + 0x30000 - 21240);
                    other = ctx.f1.f64;
                }
            }
        }
        break;
    }
    default:
        other = Real(kBase - 3012);
        break;
    }
    // In a cutscene or a pause only the first volume counts
    bool alone = Load8(kRunsFromDisc + 199) != 0 || (Load8(kRunsFromDisc) != 0 && Load8(kHasStorage) == 0);
    if (alone)
        return other;
    // The average: add both and take half
    ppc::FlushModeOff flushModeOff(ctx);
    return Single(Single(other + volume) * Real(kBase));
})

// Fades a line of dialogue from the volume of the one before to its own, so it doesn't jump.
//   In:  r3 speaker; r4 which line; r5 its sound
//   Out: f1 = the volume, 0 to 1. The state at 0x82F283C8 remembers the last line; a new one starts the fade
// (name unconfirmed)
H3_REPLACE_DOUBLE(823B5738, dialogue_get_line_volume, {
    uint32_t speaker = ctx.r3.u32, line = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // How important is the line, and how loud should it be?
    uint32_t kind = Call(ctx, base, map_get_ready_state, line, name);
    Call(ctx, base, sound_get_dialogue_volume, speaker, line, name);
    double volume = ctx.f1.f64;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    // Is it still the same line of the same speaker?
    if (Load32(kOwnReports + 1752) == speaker && Call(ctx, base, game_strncmp, kOwnReports + 1756, name, 128u) == 0 &&
        Short(kOwnReports + 1884) == int16_t(line) && Short(kOwnReports + 1886) <= int32_t(kind))
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How far has the volume come, from where it started (+1888) to full? 0 is not at all, 1 all the way
        double one = Real(kZero - 800), start = Real(kOwnReports + 1888), lo = Real(kZero);
        double result = one;
        if (volume < one && start < one)
        {
            result = Single(Single(volume - start) / Single(one - start));
            // Keep it between 0 and 1
            if (result > lo && result >= one)
                result = one;
            else if (!(result > lo))
                result = lo;
        }
        Store16(kOwnReports + 1886, kind);
        return result;
    }
    // Another line: remember who says what
    Store32(kOwnReports + 1752, speaker);
    Call(ctx, base, csstrncpy, kOwnReports + 1756, name, 128u);
    // The text can be cut off, so put a 0 at its end
    Store8(kOwnReports + 1883, 0);
    double lo = Real(kZero), one = Real(kZero - 800);
    // Remember where the volume starts, between 0 and 1
    if (!(volume > lo))  // "Not a number" (NaN) has to go the same way here as on the console
        StoreFloat(kOwnReports + 1888, lo);
    else if (volume >= one)
        StoreFloat(kOwnReports + 1888, one);
    else
        StoreFloat(kOwnReports + 1888, volume);
    Store16(kOwnReports + 1884, line);
    // A line at full volume needs no fade
    double result = volume < one ? lo : one;
    Store16(kOwnReports + 1886, kind);
    return result;
})

// Sets up a player's view: everything that is needed to draw their part of the screen. It begins with its functions, of which the
// first
// (82164540) draws the whole picture: the map, the objects, the water, the effects.
//   In:  r3 the view
//   Out: r3 unchanged
// (name unconfirmed)
H3_REPLACE_INT(82449280, player_view_initialize, {
    uint32_t view = ctx.r3.u32, camera = view + 696;
    GuestFrame frame(ctx, base, 64);
    uint32_t zero = Load32(0x8202251C);  // 0.0
    Store16(view + 661, 0xFFFF);
    Store8(view + 660, 0);
    // The first word is the address of the object's functions (its C++ vtable)
    Store32(view, 0x820019E4);
    Store32(camera + 36, zero);
    Store32(camera + 40, zero);
    Store32(camera + 48, 0);
    Store32(camera + 44, zero);
    // Two empty lists of 400 bytes
    Call(ctx, base, memory_fill, camera + 52, 0u, 400u);
    Call(ctx, base, memory_fill, camera + 452, 0u, 400u);
    // Three times the same vector from the game's data
    constexpr uint32_t kAxes = 0x8203AA90;  // (0, 0, 0)
    for (uint32_t row = 0; row < 36; row += 12)
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(camera + row + i, Load32(kAxes + i));
    // The objects inside this one have vtables as well; each also starts empty (A number like 0x82049F90 is the
    // address of a vtable: the list of functions that belong to the object)
    Store32(view + 1704, 0x82049F90);
    Store32(view + 2368, 0x82000E70);
    Store8(view + 3028, 0);
    Store8(view + 3700, 0);
    Store16(view + 3701, 0xFFFF);
    Store32(view + 3040, 0x82049F68);
    Store8(view + 9220, 0);
    Store16(view + 9221, 0xFFFF);
    Store32(view + 8560, 0x82000E30);
    Store32(view + 9288, 0x82049F90);
    Store8(view + 10608, 0);
    Store16(view + 10609, 0xFFFF);
    Store32(view + 9948, 0x82049F78);
    // And two more empty pieces of memory
    Call(ctx, base, large_memset, view + 1588, 0u, 52u);
    Call(ctx, base, large_memset, view + 1640, 0u, 64u);
    return view;
})

// Starts and stops the sounds attached to an object to match a set of bits.
//   In:  r4 which should play, one bit each; r5 the sounds; r6 their handles; r7 which play now
//   Out: handles and bits. Looping sounds ('lsnd') run until their bit is off; others ('snd!') play once each
//        time it comes on
// (name unconfirmed)
H3_REPLACE_INT(82472A10, object_update_attached_sounds, {
    uint32_t result = ctx.r3.u32, mask = ctx.r4.u32, list = ctx.r5.u32, handles = ctx.r6.u32, playing = ctx.r7.u32;
    GuestFrame frame(ctx, base, 96);
    // Tag types are four letters
    constexpr uint32_t kLooping = 0x6C736E64, kOneShot = 0x736E6421;  // 'lsnd', 'snd!'
    for (int32_t i = 0; i < int32_t(Load32(list)); i = int16_t(i + 1))
    {
        // Each sound in the list has 40 bytes, and one bit in `playing`
        uint32_t entry = Load32(list + 4) + uint32_t(i) * 40, slot = handles + uint32_t(i) * 4, bit = objects::ShiftBit(uint32_t(i));
        // It should play
        if ((Load32(entry + 16) & mask) != 0)
        {
            uint32_t type = Load32(entry);
            if (type == kLooping)
            {
                // A looping sound: start it if it isn't running (f1 is how loud)
                if (Load32(slot) == kNone)
                {
                    ctx.f1.f64 = Real(entry + 20);
                    result = Call(ctx, base, looping_sound_start, Load32(entry + 12), kNone);
                    Store32(slot, result);
                }
            }
            else if (type == kOneShot)
            {
                // A sound that plays once: start it when its bit has just come on. If the last one is still there,
                // stop that first
                uint32_t handle = Load32(slot);
                result = handle;
                if (handle == kNone || (Load16(playing) & bit) == 0)
                {
                    if (handle != kNone)
                        result = Call(ctx, base, sound_fade_out, handle);
                    ctx.f1.f64 = Real(entry + 20);
                    // This function also uses r4, which still has what the call before left in it
                    ctx.r3.u64 = Load32(entry + 12);  // r4 as the last callee left it
                    Call(ctx, base, sound_play_without_place);
                    result = ctx.r3.u32;
                    Store32(slot, result);
                }
            }
            // Remember that it was on this time
            Store16(playing, Load16(playing) | bit);
            continue;
        }
        // It shouldn't play, and doesn't
        uint32_t handle = Load32(slot);
        if (handle == kNone)
            continue;
        if (Load32(entry) == kLooping)
        {
            // Flag 2 of a looping sound asks it to end
            uint32_t sound = Load32(objects::TlsSlot(ctx, tls::kLoopingSounds) + 68) + (handle & 0xFFFF) * 28;
            Store16(sound + 4, Load16(sound + 4) | 2);
        }
        Store32(slot, kNone);
        Store16(playing, Load16(playing) & ~bit);
    }
    return result;
})

// Makes a record for a sound that is about to play, if it has something to play (+16).
//   In:  r3 sound source
//   Out: r3 = the record's handle (the array at 0x827E3654), or NONE
// (name unconfirmed)
H3_REPLACE_INT(821FA9F0, sound_instance_new, {
    uint32_t object = ctx.r3.u32;
    // Nothing to play
    if (Load32(object + 16) == 0)
        return kNone;
    GuestFrame frame(ctx, base, 32);
    // Take a free entry in the table (20 bytes each), and fill it in
    uint32_t handle = Call(ctx, base, datum_new, Load32(kPendingSounds));
    if (handle == kNone)
        return kNone;
    uint32_t entry = Load32(Load32(kPendingSounds) + 68) + (handle & 0xFFFF) * 20;
    Store32(entry + 16, object);
    Store32(entry + 8, kNone);
    return handle;
})
