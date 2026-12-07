// Engine core getters (docs/ROADMAP.md 6.2: engine core, XAPI pieces the
// game calls), decompiled as H3_REPLACE_INT (replace.h): the kernel tick
// count, the current thread's id and last error, game globals state
// predicates. Names are guesses ("name unconfirmed") unless noted.

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    // lis -32256 + 1584: the import slot of xboxkrnl's KeTimeStampBundle
    // (ordinal 0xAD); +16 its TickCount (milliseconds).
    constexpr uint32_t kTimeStampBundleImport = 0x82000630;
    constexpr uint32_t kTickCount = 16;

    // r13 + 256: the current KTHREAD; +332 its thread id, +352 its last
    // error. r13 + 336: nonzero while a DPC runs (no thread error then).
    constexpr uint32_t kPcrCurrentThread = 256;
    constexpr uint32_t kPcrDpcActive = 336;
    constexpr uint32_t kThreadId = 332;
    constexpr uint32_t kThreadLastError = 352;

    // Game globals (TLS 128): +0 u8 initializing, +1 u8 map loaded, +320
    // s16 (game options +304), +63520 u8.
    constexpr uint32_t kInitializing = 0;
    constexpr uint32_t kMapLoaded = 1;
    constexpr uint32_t kOption304 = 320;
    constexpr uint32_t kFlashlightsAllowed = 63520;

    uint32_t CurrentThreadId(const PPCContext& ctx)
    {
        return objects::Load32(objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadId);
    }

    uint32_t LastError(const PPCContext& ctx)
    {
        if (objects::Load32(ctx.r13.u32 + kPcrDpcActive) != 0)
            return 0;
        return objects::Load32(objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadLastError);
    }
}

// system_milliseconds() -> the kernel's tick count (KeTimeStampBundle
// +16) (name unconfirmed).
H3_REPLACE_INT(82080608, system_milliseconds, {
    return objects::Load32(objects::Load32(kTimeStampBundleImport) + kTickCount);
})

// GetCurrentThreadId() -> the current thread's id (name from the XAPI
// function the code matches; unconfirmed).
H3_REPLACE_INT(82103AD8, get_current_thread_id, {
    return CurrentThreadId(ctx);
})

// get_current_thread_id_wrapper() -> GetCurrentThreadId() zero-extended
// (name unconfirmed).
H3_REPLACE_INT(8260C688, get_current_thread_id_wrapper, {
    return CurrentThreadId(ctx);
})

// GetLastError() -> the current thread's last error, 0 inside a DPC
// (name from the XAPI function the code matches; unconfirmed).
H3_REPLACE_INT(82101E08, get_last_error, {
    return LastError(ctx);
})

// get_last_error_thunk() (sub_82101E00: a branch to GetLastError) (name
// unconfirmed).
H3_REPLACE_INT(82101E00, get_last_error_thunk, {
    return LastError(ctx);
})

// game_globals_option_304_active() -> whether the game globals exist, are
// initializing or have a map loaded, and their game options' +304 s16 is
// nonzero (name unconfirmed).
H3_REPLACE_INT(820807A0, game_globals_option_304_active, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0)
        return 0;
    if (objects::Load8(globals + kInitializing) == 0 && objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    return objects::Load16(globals + kOption304) != 0 ? 1u : 0u;
})

// game_can_use_flashlights() -> whether the game globals exist, allow
// flashlights (+63520), aren't initializing and have a map loaded (name
// from symbols.csv, medium confidence).
H3_REPLACE_INT(82080618, game_can_use_flashlights, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0)
        return 0;
    if (objects::Load8(globals + kInitializing) != 0)
        return 0;
    return objects::Load8(globals + kMapLoaded) != 0 ? 1u : 0u;
})

// ---------------------------------------------------------------------------
// Batch 15: SetLastError, CRT / library globals and stubs, more game
// globals predicates.

namespace
{
    using h3::native::GuestStores;
    using h3::native::Run;

    // SetLastError body (sub_82101DE8): the error into the current
    // thread's +352, nothing inside a DPC. r3 stays.
    uint32_t SetLastError(const PPCContext& ctx, GuestStores& stores, Run run)
    {
        if (objects::Load32(ctx.r13.u32 + kPcrDpcActive) != 0)
            return ctx.r3.u32;
        uint32_t address = objects::Load32(ctx.r13.u32 + kPcrCurrentThread) + kThreadLastError;
        if (run == Run::Check)
            stores.Watch(address, 4);
        stores.Store32(address, ctx.r3.u32);
        return ctx.r3.u32;
    }

    // lis -31970 - 19568: a library global word (read by the 8258D720
    // getter).
    constexpr uint32_t kLibraryGlobal = 0x831DB390;
    // lis -32142 + 2784: a CRT data block whose address 82082F00 returns
    // (the printf family's callers use it).
    constexpr uint32_t kCrtDataBlock = 0x82720AE0;
    // lis -32092 + 12512, indexed by 0x3AB994: 0x82DEEA74, a library state
    // word.
    constexpr uint32_t kLibraryState = 0x82DEEA74;
    // TLS slot 312 (unnamed in game_state_layout.h): u8 +0 enabled, u8 +1
    // value.
    constexpr uint32_t kTlsOptionPair = 312;
}

// SetLastError(r3 error) (name from the XAPI function the code matches;
// unconfirmed).
H3_REPLACE_STORES(82101DE8, set_last_error, {
    return SetLastError(ctx, stores, run);
})

// set_last_error_thunk(r3 error) (sub_821878D0: a branch to SetLastError)
// (name unconfirmed).
H3_REPLACE_STORES(821878D0, set_last_error_thunk, {
    return SetLastError(ctx, stores, run);
})

// library_global_get() -> the word at 0x831DB390 (name unconfirmed).
H3_REPLACE_INT(8258D720, library_global_get, {
    return objects::Load32(kLibraryGlobal);
})

// crt_data_block_get() -> 0x82720AE0 (name unconfirmed).
H3_REPLACE_INT(82082F00, crt_data_block_get, {
    return kCrtDataBlock;
})

// library_state_is_one() -> whether the word at 0x82DEEA74 is 1 (name
// unconfirmed).
H3_REPLACE_INT(821037D0, library_state_is_one, {
    return objects::Load32(kLibraryState) == 1 ? 1u : 0u;
})

// stub_return_false() -> 0: a library function compiled to `li r3,0`
// (name unconfirmed).
H3_REPLACE_INT(8242D298, stub_return_false, {
    return 0;
})

// stub_empty() (sub_825BEC98: a bare blr; r3 stays) (name unconfirmed).
H3_REPLACE_INT(825BEC98, stub_empty, {
    return ctx.r3.u32;
})

// game_option_pair_value() -> 0 unless game_can_use_flashlights()'s
// conditions hold (globals exist, +63520 set, not initializing, map
// loaded); then 1 when TLS 312's +0 byte is 0, else its +1 byte (name
// unconfirmed).
H3_REPLACE_INT(82088800, game_option_pair_value, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0 || objects::Load8(globals + kInitializing) != 0 ||
        objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    uint32_t pair = objects::TlsSlot(ctx, kTlsOptionPair);
    if (objects::Load8(pair + 0) == 0)
        return 1;
    return objects::Load8(pair + 1);
})

// ---------------------------------------------------------------------------
// Batch 16: the split-screen output user count, BaseFormatTimeOut, a
// memory region test.

namespace
{
    // TLS 184 (unnamed): u8 +5. Players globals (TLS 124): u8 +216.
    constexpr uint32_t kTlsUnknown184 = 184;
    constexpr uint32_t kPlayersGlobalsFlag216 = 216;
    // lis -32108 + 24400: a memory region record (u8 +0 set, +4 base,
    // +40 size).
    constexpr uint32_t kMemoryRegion = 0x82945F50;
}

namespace
{
    // output_user_count_clamped (sub_8208B418): 1 unless
    // game_can_use_flashlights()'s conditions hold, TLS 184's +5 byte and
    // the players globals' +216 byte are clear; then the player mapping's
    // active output user count (+180 s16) clamped to 1 .. 4.
    uint32_t OutputUserCountClamped(const PPCContext& ctx)
    {
        namespace player_mapping = h3::native::game::player_mapping;
        uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
        if (globals == 0 || objects::Load8(globals + kFlashlightsAllowed) == 0 || objects::Load8(globals + kInitializing) != 0 ||
            objects::Load8(globals + kMapLoaded) == 0)
            return 1;
        uint32_t unknown = objects::TlsSlot(ctx, kTlsUnknown184);
        if (unknown != 0 && objects::Load8(unknown + 5) != 0)
            return 1;
        if (objects::Load8(objects::TlsSlot(ctx, tls::kPlayersGlobals) + kPlayersGlobalsFlag216) != 0)
            return 1;
        int32_t count = objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + player_mapping::kActiveOutputUserCount);
        if (count <= 1)
            return 1;
        return count < 4 ? uint32_t(count) : 4u;
    }
}

// output_user_count_clamped() -> 1 unless game_can_use_flashlights()'s
// conditions hold, TLS 184's +5 byte and the players globals' +216 byte
// are clear; then the player mapping's active output user count (+180
// s16) clamped to 1 .. 4 (name unconfirmed).
H3_REPLACE_INT(8208B418, output_user_count_clamped, {
    return OutputUserCountClamped(ctx);
})

// BaseFormatTimeOut(r3 out LARGE_INTEGER, r4 milliseconds) -> 0 for
// INFINITE (-1), else out = -10000 * milliseconds (100 ns units, 64-bit)
// and r3 (name from the XAPI function the code matches; unconfirmed).
H3_REPLACE_STORES(8258A4F0, base_format_timeout, {
    uint32_t out = ctx.r3.u32;
    if (ctx.r4.s32 == -1)
        return 0;
    if (run == Run::Check && out >= 0x10000)
        stores.Watch(out, 8);
    stores.Store64(out, uint64_t(ctx.r4.u32) * uint64_t(int64_t(-10000)));
    return out;
})

// memory_region_contains(r3 address) -> whether the address lies in the
// region at 0x82945F50 (+4 base, +40 bytes), unsigned; 1 for any address
// while the region isn't set (+0 byte 0) (name unconfirmed).
H3_REPLACE_INT(8225E550, memory_region_contains, {
    uint32_t address = ctx.r3.u32;
    bool set = objects::Load8(kMemoryRegion + 0) != 0;
    uint32_t size = set ? objects::Load32(kMemoryRegion + 40) : 0;
    uint32_t base = set ? objects::Load32(kMemoryRegion + 4) : 0;
    if (set && address < base)
        return 0;
    return address <= base + size - 1 ? 1u : 0u;
})

// ---------------------------------------------------------------------------
// Batch 17: 64-bit millisecond stamps, the output user of a controller, a
// game globals predicate.

namespace
{
    // The kernel's tick count (system_milliseconds, sub_82080608).
    uint32_t SystemMilliseconds()
    {
        return objects::Load32(objects::Load32(kTimeStampBundleImport) + kTickCount);
    }

    // The tick count widened to 64 bits against the 64-bit stamp at TLS
    // 312 +8: its high word, plus one when the low word wrapped below it;
    // stored at TLS 312 + offset. Returns the tick count (r3 of the
    // system_milliseconds call).
    uint32_t StoreWidenedMilliseconds(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t offset)
    {
        uint32_t now = SystemMilliseconds();
        uint32_t record = objects::TlsSlot(ctx, kTlsOptionPair);
        uint64_t previous = uint64_t(objects::Load32(record + 8)) << 32 | objects::Load32(record + 12);
        uint64_t value = (previous & 0xFFFFFFFF00000000ull) | now;
        if (int64_t(value) < int64_t(previous))
            value += 1ull << 32;
        if (run == Run::Check && record >= 0x10000)
            stores.Watch(record + offset, 8);
        stores.Store64(record + offset, value);
        return now;
    }

    // lis -31980 + 488 + 10048: the output user of each controller (s32;
    // negative: none).
    constexpr uint32_t kControllerOutputUsers = 0x83142928;
}

// milliseconds_stamp(r3 record) -> the tick count, stored zero-extended
// as the 64-bit +56 of r3 (name unconfirmed).
H3_REPLACE_STORES(821423E8, milliseconds_stamp, {
    uint32_t record = ctx.r3.u32;
    uint32_t now = SystemMilliseconds();
    if (run == Run::Check && record >= 0x10000)
        stores.Watch(record + 56, 8);
    stores.Store64(record + 56, now);
    return now;
})

// milliseconds_stamp_widened_56() -> the tick count; TLS 312 +56 = the
// tick count widened against TLS 312's 64-bit +8 (name unconfirmed).
H3_REPLACE_STORES(82142500, milliseconds_stamp_widened_56, {
    return StoreWidenedMilliseconds(ctx, stores, run, 56);
})

// milliseconds_stamp_widened_48() -> the tick count; the same into TLS
// 312 +48 (name unconfirmed).
H3_REPLACE_STORES(821421B8, milliseconds_stamp_widened_48, {
    return StoreWidenedMilliseconds(ctx, stores, run, 48);
})

// controller_get_output_user(r3 controller) -> its output user (0x83142928
// table) when it is below output_user_count_clamped(), else 4; 4 also for
// game mode 3, no active output users, controller -1 or 255, or a negative
// entry (name unconfirmed).
H3_REPLACE_INT(8208B370, controller_get_output_user, {
    namespace game_globals = h3::native::game::game_globals;
    namespace player_mapping = h3::native::game::player_mapping;
    int32_t controller = ctx.r3.s32;
    if (int32_t(objects::Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + game_globals::kOptions)) == 3)
        return 4;
    if (objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayerMappingGlobals) + player_mapping::kActiveOutputUserCount) <= 0)
        return 4;
    if (controller == -1 || controller == 255)
        return 4;
    int32_t user = int32_t(objects::Load32(kControllerOutputUsers + (uint32_t(controller) << 2)));
    if (user < 0)
        return 4;
    return user < int32_t(OutputUserCountClamped(ctx)) ? uint32_t(user) : 4u;
})

// game_globals_option_304_active_not_3() -> whether the game globals
// exist, are initializing or have a map loaded, and their +320 s16 is
// neither 0 nor 3 (name unconfirmed).
H3_REPLACE_INT(821B8C30, game_globals_option_304_active_not_3, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kGameGlobals);
    if (globals == 0)
        return 0;
    if (objects::Load8(globals + kInitializing) == 0 && objects::Load8(globals + kMapLoaded) == 0)
        return 0;
    int16_t option = objects::LoadS16(globals + kOption304);
    return option != 0 && option != 3 ? 1u : 0u;
})
