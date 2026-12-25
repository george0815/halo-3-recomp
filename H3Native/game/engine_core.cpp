// Small questions the whole engine asks: the time, the current thread, whether a game is running, who uses the
// screen (docs/ROADMAP.md 6.2).
//
// Some of these are the Xbox's own system functions, built into the game; the comments say which. Two system
// structures appear here: r13 points at the processor's own record, whose +256 is the current thread. The
// "game globals" are game state slot 128: +0 loading, +1 loaded, then the game's options.
// H3Native/README.md explains how to read these functions; unless noted, names are guesses.

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kTimeStampBundleImport = 0x82000630;  // where the system keeps its clock: at +16 of it, the time in milliseconds
    constexpr uint32_t kTickCount = 16;

    // r13 + 256: the current KTHREAD; +332 its thread id, +352 its last error. r13 + 336: nonzero while a DPC runs
    // (no thread error then).
    constexpr uint32_t kPcrCurrentThread = 256;
    constexpr uint32_t kPcrDpcActive = 336;
    constexpr uint32_t kThreadId = 332;
    constexpr uint32_t kThreadLastError = 352;

    // The game's globals: whether it is starting, whether a level is loaded, and what kind of network game it is
    constexpr uint32_t kInitializing = 0;
    constexpr uint32_t kMapLoaded = 1;
    constexpr uint32_t kPlaybackKind = 320;
    constexpr uint32_t kFlashlightsAllowed = 63520;

    uint32_t CurrentThreadId(const PPCContext& ctx)
    {
        // Two steps: r13 + 256 holds the address of the current thread's record, and the record has the number
        return objects::Load32(objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadId);
    }

    uint32_t LastError(const PPCContext& ctx)
    {
        // While the system itself is interrupting a thread, there is no "current thread" to ask
        if (objects::Load32(ctx.r13.u32 + kPcrDpcActive) != 0)
            return 0;
        // The current thread's record keeps the code of its last error
        return objects::Load32(objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadLastError);
    }
}

// Gives the console's clock: milliseconds since it was switched on.
//   In:  nothing
//   Out: r3 = the count, which starts again at 0 after 49 days
// (name unconfirmed)
H3_REPLACE_INT(82080608, system_milliseconds, {
    // The first load finds the system's block of clocks, the second reads the milliseconds from it
    return objects::Load32(objects::Load32(kTimeStampBundleImport) + kTickCount);
})

// Gives the number of the thread that is running this code.
//   In:  nothing
//   Out: r3 = the number (this is the Xbox's own GetCurrentThreadId, recognised from its code)
H3_REPLACE_INT(82103AD8, get_current_thread_id, {
    return CurrentThreadId(ctx);
})

// The same as get_current_thread_id, for callers that want 64 bits.
// (name unconfirmed)
H3_REPLACE_INT(8260C688, get_current_thread_id_wrapper, {
    return CurrentThreadId(ctx);
})

// Gives the code of the last error a system function had on this thread.
//   In:  nothing
//   Out: r3 = the code; 0 while the system itself is interrupting the thread
// (this is the Xbox's own GetLastError, recognised from its code)
H3_REPLACE_INT(82101E08, get_last_error, {
    return LastError(ctx);
})

// Another entry to get_last_error: the original only jumps there.
// (name unconfirmed)
H3_REPLACE_INT(82101E00, get_last_error_thunk, {
    return LastError(ctx);
})

// Tells whether a saved film is being played, instead of a real game. (The game's options have a number for that at +304: 0 is
// a real game, 1 a film.)
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820807A0, game_is_playback, {
    // Find the game globals (the table that describes the current game). No table: no game
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0)
        return 0;
    // Neither loading nor loaded: no game either
    if (objects::Load8(globals + kInitializing) == 0 && objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    // There is a game: is it a film?
    return objects::Load16(globals + kPlaybackKind) != 0 ? 1u : 0u;
})

// Tells whether a game is loaded and has the setting at +63520 on. A script function about flashlights calls this,
// which is where the name comes from. But many other places check the same thing, so it probably means something
// wider, like "a game is running".
//   In:  nothing
//   Out: r3 = 1 or 0
H3_REPLACE_INT(82080618, game_can_use_flashlights, {
    // No game table, or the setting is off
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0)
        return 0;
    // Still loading: not yet
    if (objects::Load8(globals + kInitializing) != 0)
        return 0;
    // The last condition: the map has to be loaded
    return objects::Load8(globals + kMapLoaded) != 0 ? 1u : 0u;
})

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // SetLastError body (sub_82101DE8): the error into the current thread's +352, nothing inside a DPC. r3 stays.
    uint32_t SetLastError(const PPCContext& ctx, GuestStores& stores, Run run)
    {
        // While the system itself is interrupting a thread, the error would land on the wrong thread: do nothing
        if (objects::Load32(ctx.r13.u32 + kPcrDpcActive) != 0)
            return ctx.r3.u32;
        // Where the current thread's record keeps its last error
        uint32_t address = objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadLastError;
        // Only for the replay check: also compare this word with what the original leaves there
        if (run == Run::Check)
            stores.Watch(address, 4);
        // Save the code. r3 still holds it, so that is also what we give back
        stores.Store32(address, ctx.r3.u32);
        return ctx.r3.u32;
    }

    constexpr uint32_t kLibraryGlobal = 0x831DB390;  // a word of a library
    constexpr uint32_t kCrtDataBlock = 0x82720AE0;  // data of the C library
    constexpr uint32_t kLibraryState = 0x82DEEA74;  // the state of a library
    // A setting: +0 whether it is on, +1 its value
    constexpr uint32_t kTlsOptionPair = 312;
}

// Stores an error code for this thread, for get_last_error to give back.
//   In:  r3 the code
// (this is the Xbox's own SetLastError, recognised from its code)
H3_REPLACE_STORES(82101DE8, set_last_error, {
    return SetLastError(ctx, stores, run);
})

// Another entry to set_last_error: the original only jumps there.
// (name unconfirmed)
H3_REPLACE_STORES(821878D0, set_last_error_thunk, {
    return SetLastError(ctx, stores, run);
})

// Gives a setting of one of the libraries (the word at 0x831DB390).
// (name unconfirmed: what it is isn't known)
H3_REPLACE_INT(8258D720, library_global_get, {
    return objects::Load32(kLibraryGlobal);
})

// Gives the address of a table that printing functions (printf and the like) use.
// (name unconfirmed)
H3_REPLACE_INT(82082F00, crt_data_block_get, {
    return kCrtDataBlock;
})

// Tells whether the word at 0x82DEEA74, the state of one of the libraries, is 1.
// (name unconfirmed: what it is isn't known)
H3_REPLACE_INT(821037D0, library_state_is_one, {
    return objects::Load32(kLibraryState) == 1 ? 1u : 0u;
})

// Does nothing and answers 0. What is left of a function whose work isn't in the released game.
// (name unconfirmed)
H3_REPLACE_INT(8242D298, stub_return_false, {
    return 0;
})

// Does nothing at all. What is left of functions whose work isn't in the released game.
// (name unconfirmed)
H3_REPLACE_INT(825BEC98, stub_empty, {
    return ctx.r3.u32;
})

// Gives a setting of the main loop's timing while a game is running.
//   In:  nothing
//   Out: r3 = 0 without a game; the setting (+1) when it is in use (+0), else 1
// (name unconfirmed)
H3_REPLACE_INT(82088800, game_option_pair_value, {
    // The same four questions as game_can_use_flashlights: without a running game the answer is 0
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0 || objects::Load8(globals + kInitializing) != 0 ||
        objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    // The first byte says whether the setting is in use. If not, 1 is the normal value
    uint32_t pair = objects::TlsSlot(ctx, kTlsOptionPair);
    if (objects::Load8(pair + 0) == 0)
        return 1;
    // In use: the second byte is the setting itself
    return objects::Load8(pair + 1);
})

namespace
{
    // Something that makes the game count only one player; and the same among the players' globals
    constexpr uint32_t kTlsUnknown184 = 184;
    constexpr uint32_t kPlayersGlobalsFlag216 = 216;
    constexpr uint32_t kMemoryRegion = 0x82945F50;  // the loaded level's file: whether it is loaded, +4 where its definitions are, +40 how large that is
}

namespace
{
    // How many players there are at this console, from 1 to 4; 1 where a split screen isn't possible. (The code
    // of output_user_count_clamped)
    uint32_t OutputUserCountClamped(const PPCContext& ctx)
    {
        namespace player_mapping = h3::native::game::player_mapping;
        // The same four questions as game_can_use_flashlights: without a running game there is one screen
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0 || objects::Load8(globals + kInitializing) != 0 ||
            objects::Load8(globals + kMapLoaded) == 0)
            return 1;
        // Something needs the whole screen (a cutscene, most likely)
        uint32_t unknown = objects::TlsSlot(ctx, kTlsUnknown184);
        if (unknown != 0 && objects::Load8(unknown + 5) != 0)
            return 1;
        // The players table can ask for a single screen as well
        if (objects::Load8(objects::TlsSlot(ctx, tls::kPlayersGlobals) + kPlayersGlobalsFlag216) != 0)
            return 1;
        // How many players at this console have their own part of the screen, kept between 1 and 4
        int32_t count = objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + player_mapping::kActiveOutputUserCount);
        if (count <= 1)
            return 1;
        return count < 4 ? uint32_t(count) : 4u;
    }
}

// Gives how many players share this screen, 1 to 4.
// Always 1 outside a game, and while something needs the whole screen, such as a cutscene.
//   In:  nothing
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8208B418, output_user_count_clamped, {
    return OutputUserCountClamped(ctx);
})

// Turns a waiting time in milliseconds into the form the Xbox's system functions want.
// They count in steps of 100 nanoseconds, and a negative number means "from now on".
//   In:  r3 where to put it (64-bit); r4 milliseconds, or -1 for "forever"
//   Out: r3 unchanged, or 0 for "forever"
// (this is the Xbox's own BaseFormatTimeOut, recognised from its code)
H3_REPLACE_STORES(8258A4F0, base_format_timeout, {
    uint32_t out = ctx.r3.u32;
    // -1 means "wait forever". The system wants no time at all for that, so give back 0
    if (ctx.r4.s32 == -1)
        return 0;
    // Only for the replay check: also compare the 8 bytes with what the original leaves there
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 8);
    // One millisecond is 10000 steps of 100 nanoseconds. Negative means "this long from now"
    stores.Store64(out, uint64_t(ctx.r4.u32) * uint64_t(int64_t(-10000)));
    return out;
})

// Tells whether an address is inside the memory region described at 0x82945F50 (+4 start, +40 size).
//   In:  r3 the address
//   Out: r3 = 1 or 0; always 1 while no region is set
// (name unconfirmed)
H3_REPLACE_INT(8225E550, memory_region_contains, {
    uint32_t address = ctx.r3.u32;
    // The region's first byte says whether it is set. If not, use 0 for both its start and its size
    bool set = objects::Load8(kMemoryRegion + 0) != 0;
    uint32_t size = set ? objects::Load32(kMemoryRegion + 40) : 0;
    uint32_t base = set ? objects::Load32(kMemoryRegion + 4) : 0;
    // Below the start: outside
    if (set && address < base)
        return 0;
    // start + size - 1 is the last byte inside. With no region this is 0 - 1, which wraps around to the largest
    // number there is, so every address counts as inside
    return address <= base + size - 1 ? 1u : 0u;
})

namespace
{
    // The kernel's tick count (system_milliseconds, sub_82080608).
    uint32_t SystemMilliseconds()
    {
        // The first load finds the system's block of clocks, the second reads the milliseconds from it
        return objects::Load32(objects::Load32(kTimeStampBundleImport) + kTickCount);
    }

    // Stores the clock as a number of 64 bits that keeps growing. The 32-bit clock starts again at 0 after 49
    // days; when it is lower than the last time (+8), that happened, and the upper half goes up by one. Returns
    // the 32-bit clock
    uint32_t StoreWidenedMilliseconds(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t offset)
    {
        // The 32-bit clock as it is now, and the main loop's timing record
        uint32_t now = SystemMilliseconds();
        uint32_t record = objects::TlsSlot(ctx, kTlsOptionPair);
        // The last known time, put together from its two 32-bit halves
        uint64_t previous = uint64_t(objects::Load32(record + 8)) << 32 | objects::Load32(record + 12);
        // Keep the high half of the last time and put the new clock in the low half
        uint64_t value = (previous & 0xFFFFFFFF00000000ull) | now;
        // Lower than before? Time can't go back, so the clock started again at 0: add one to the high half
        if (int64_t(value) < int64_t(previous))
            value += 1ull << 32;
        // Only for the replay check: also compare the 8 bytes with what the original leaves there
        if (run == Run::Check && record >= 0x10000)
            stores.Watch(record + offset, 8);
        stores.Store64(record + offset, value);
        return now;
    }

    constexpr uint32_t kControllerOutputUsers = 0x83142928;  // for each controller, who it belongs to; below 0 nobody
}

// Notes the time in a record.
//   In:  r3 record
//   Out: record +56 = the clock in milliseconds (64-bit); r3 = the same
// (name unconfirmed)
H3_REPLACE_STORES(821423E8, milliseconds_stamp, {
    uint32_t record = ctx.r3.u32;
    // Read the clock
    uint32_t now = SystemMilliseconds();
    // Only for the replay check: also compare the 8 bytes with what the original leaves there
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record + 56, 8);
    // Save it as a 64-bit number whose high half is 0
    stores.Store64(record + 56, now);
    return now;
})

// Notes the time in the main loop's timing record. See StoreWidenedMilliseconds above.
// (name unconfirmed)
H3_REPLACE_STORES(82142500, milliseconds_stamp_widened_56, {
    return StoreWidenedMilliseconds(ctx, stores, run, 56);
})

// Notes the time in the main loop's timing record. See StoreWidenedMilliseconds above.
// (name unconfirmed)
H3_REPLACE_STORES(821421B8, milliseconds_stamp_widened_48, {
    return StoreWidenedMilliseconds(ctx, stores, run, 48);
})

// Tells which part of a split screen belongs to a controller.
//   In:  r3 which controller
//   Out: r3 = 0 to 3, or 4 for none
// (name unconfirmed)
H3_REPLACE_INT(8208B370, controller_get_output_user, {
    namespace game_globals = h3::native::game::game_globals;
    namespace player_mapping = h3::native::game::player_mapping;
    int32_t controller = ctx.r3.s32;
    // The first word of the game's options is the kind of game. In kind 3 no controller has a part of the screen
    if (int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + game_globals::kOptions)) == 3)
        return 4;
    // Nobody at this console has a part of the screen
    if (objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + player_mapping::kActiveOutputUserCount) <= 0)
        return 4;
    // Both mean "no controller" (255 is -1 kept in one byte)
    if (controller == -1 || controller == 255)
        return 4;
    // A table with one word per controller says who it belongs to (<< 2 is times 4, the size of a word)
    int32_t user = int32_t(objects::Load32(kControllerOutputUsers + (uint32_t(controller) << 2)));
    if (user < 0)
        return 4;
    // Only answer with a player whose part of the screen really exists now
    return user < int32_t(OutputUserCountClamped(ctx)) ? uint32_t(user) : 4u;
})

// Tells whether a saved film is being played, but not the third kind of playback (what that kind is isn't known).
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B8C30, game_is_playback_not_3, {
    // Find the game globals (the table that describes the current game). No table: no game
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0)
        return 0;
    // Neither loading nor loaded: no game either
    if (objects::Load8(globals + kInitializing) == 0 && objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    // There is a game: 0 and 3 are the two values that don't count
    int16_t option = objects::LoadS16(globals + kPlaybackKind);
    return option != 0 && option != 3 ? 1u : 0u;
})
