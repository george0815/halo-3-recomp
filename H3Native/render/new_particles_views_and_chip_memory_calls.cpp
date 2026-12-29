// New particles and points for the graphics chip, its memory and its queue of commands, the picture of each player, and the notes about a crash

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_players.h"
#include "types/variables_program.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(8208B0E8, signed_in_user_find);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(82141438, collector_add_picture);
H3_GAME_FUNCTION(821418C0, store_entry_allocate);
H3_GAME_FUNCTION(82141A08, page_store_allocate);
H3_GAME_FUNCTION(82143DF0, effect_property_get);
H3_GAME_FUNCTION(82145358, particle_appearance_init);
H3_GAME_FUNCTION(82145528, particle_system_get_particle);
H3_GAME_FUNCTION(82145A70, chunk_pool_add_entry);
H3_GAME_FUNCTION(82145CA0, graphics_resource_lock);
H3_GAME_FUNCTION(82148468, view_set_picture_size);
H3_GAME_FUNCTION(82148608, screen_get_player_part);
H3_GAME_FUNCTION(82148798, camera_init_from);
H3_GAME_FUNCTION(82148950, screen_scale_and_offset);
H3_GAME_FUNCTION(82148C88, camera_get_projection);
H3_GAME_FUNCTION(821528D0, view_draw_textures);
H3_GAME_FUNCTION(82153208, draw_list_make_current);
H3_GAME_FUNCTION(8216B9C8, memory_make_visible_to_chip);
H3_GAME_FUNCTION(821A9C08, main_suspend_count_change);
H3_GAME_FUNCTION(821AA498, crash_report_ask_and_send);
H3_GAME_FUNCTION(821ACCE8, crash_get_name);
H3_GAME_FUNCTION(821ACF10, crash_send_report);
H3_GAME_FUNCTION(821AD158, crash_folder_prepare);
H3_GAME_FUNCTION(821AD2D8, crash_report_get_folder);
H3_GAME_FUNCTION(821AD408, sprintf_path);
H3_GAME_FUNCTION(821AD470, sprintf_1156);
H3_GAME_FUNCTION(821AD4D8, csnzappendf_1156);
H3_GAME_FUNCTION(821C20B8, locks_release_all);
H3_GAME_FUNCTION(8221C388, joined_table_get_by_handle);
H3_GAME_FUNCTION(8221EFE8, collector_add_mesh_shaders);
H3_GAME_FUNCTION(8221F088, collector_add_instanced_mesh_shaders);
H3_GAME_FUNCTION(8221F100, collector_add_room_decorators_and_reflections);
H3_GAME_FUNCTION(8221F290, collector_add_room_decals);
H3_GAME_FUNCTION(8222B078, breakable_surface_choose_particle_start);
H3_GAME_FUNCTION(822AB8E0, table_entry_make);
H3_GAME_FUNCTION(822AC118, store_entry_change_state);
H3_GAME_FUNCTION(822AD068, cache_block_is_needed);
H3_GAME_FUNCTION(822AF3D0, level_part_get_instances);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(824482A8, screen_write_to_file);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258F158, float_settings_reset);
H3_GAME_FUNCTION(825A18C0, XMemCpy128);
H3_GAME_FUNCTION(825A1C50, memory_copy_lines_unaligned);
H3_GAME_FUNCTION(825A7D18, device_wait_begin);
H3_GAME_FUNCTION(825A7D48, device_wait_end);
PPC_EXTERN_FUNC(sub_825A7EC8);  // D3D_WaitForFence

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace atomics = h3::native::cseries::atomics;

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }

    // An entry of a store is there now: its state and the bits that say so
    void MarkEntryLoaded(uint32_t store, uint32_t index)
    {
        const uint32_t table = Load32(store), entry = Load32(table + 68) + index * 20, bit = ~ShiftBit(index & 31);
        const int32_t before = Load8(entry + 3);
        Store8(entry + 3, 1);
        const auto Clear = [&](uint32_t bits) { Store32(bits + (index >> 5) * 4, Load32(bits + (index >> 5) * 4) & bit); };
        if (before >= 4)
            Clear(Load32(store + 36));
        if (before >= 3)
            Clear(Load32(store + 28));
    }
}

// Collects what a room of the level needs to be drawn: the shaders of its walls, and of the things that stand in it.
//   In:  r3 the collector (functions: 0 finds a place, 4 is it filled, 8 begins, 12 ends); r4 the level; r5 where the room is
//        {(byte) part of the level, (byte) room}
//   Out: r3 = what the last function gave
// (name unconfirmed)
H3_REPLACE_INT(82141190, collector_add_room, {
    const uint32_t collector = ctx.r3.u32, level = ctx.r4.u32, where = ctx.r5.u32;
    GuestFrame frame(ctx, base, 160 - 80);
    // Each part of the level has a tag of its own
    const uint32_t copy = frame.Address(0);
    const auto PartTag = [&](int32_t part) { return Load32(Load32(TagData(level) + 24) + uint32_t(part) * 108 + 12); };
    const uint32_t place = CallMethod(ctx, base, collector, 0, PartTag(Byte(where)), uint32_t(Load8(where + 1)), 0u);
    // Collected already?
    const uint32_t isThere = CallMethod(ctx, base, collector, 4, place);
    if (True(isThere))
        return isThere;
    CallMethod(ctx, base, collector, 8, place);

    const auto AddShape = [&](PPCFunc* function) {
        // (The room: 220 bytes in the part's tag, +156 which shape. The shapes begin at +192 of the tag)
        Store16(copy, Load16(where));
        const int32_t part = Byte(copy);
        const uint32_t definition = TagData(PartTag(part)), room = Load32(definition + 184) + uint32_t(Load8(copy + 1)) * 220;
        const uint32_t shape = uint32_t(Short(room + 156));
        const uint32_t light = Call(ctx, base, level_part_get_instances, level, uint32_t(part));
        Call(ctx, base, *function, collector, light, definition + 192, shape);
    };
    // The walls, what stands there again and again, the small plants, and all other materials
    AddShape(collector_add_mesh_shaders);
    AddShape(collector_add_instanced_mesh_shaders);
    Call(ctx, base, collector_add_room_decals, collector, level, uint32_t(Load16(where)));
    Call(ctx, base, collector_add_room_decorators_and_reflections, collector, level, uint32_t(Load16(where)));
    return CallMethod(ctx, base, collector, 12);
})

// Collects all pictures of a set of pictures.
//   In:  r3 the collector; r4 the set's tag, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821413C0, collector_add_pictures, {
    constexpr uint32_t kIsLoadedLater = 0x10;
    const uint32_t collector = ctx.r3.u32, pictures = ctx.r4.u32;
    if (pictures == kNone)
        return collector;
    const uint32_t definition = TagData(pictures);
    // Its pictures are always in memory: nothing to wait for
    if ((Load16(definition + 4) & kIsLoadedLater) == 0)
        return collector;
    // One picture after the other
    for (int32_t i = 0; i < int32_t(Load32(definition + 96)); ++i)
        Call(ctx, base, collector_add_picture, collector, pictures, uint32_t(i));
    return ctx.r3.u32;
})

// Collects one of them.
//   In:  r3 the collector; r4 the set's tag, or NONE; r5 which picture
//   Out: r3 = what the collector gives, or r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82141438, collector_add_picture, {
    enum { kIsLoadedLater = 0x10, kSharesMemory = 0x40 };
    const uint32_t collector = ctx.r3.u32, pictures = ctx.r4.u32;
    const int32_t which = int32_t(ctx.r5.u32);
    if (pictures == kNone || which < 0)
        return collector;
    const uint32_t definition = TagData(pictures);
    // There is no such picture, or it is always in memory
    if (which >= int32_t(Load32(definition + 96)) || (Load16(definition + 4) & kIsLoadedLater) == 0)
        return collector;
    // Some pictures lie in one piece of memory together with others
    const uint32_t picture = Load32(definition + 100) + uint32_t(which) * 48;
    const uint32_t memory = (Load8(picture + 9) & kSharesMemory) != 0 ? Load32(definition + 156) + uint32_t(Byte(picture + 22)) * 8
                                                                     : Load32(definition + 144) + uint32_t(which) * 8;
    // The collector remembers that this memory is needed
    return CallMethod(ctx, base, collector, 16, memory);
})

// Gets room for an entry of a store that isn't loaded yet, or lets go of others so that there will be some.
//   In:  r3 the store {its table (20 bytes for each entry), .., +48 what gives sizes}; r4 the entry; r5 passed on
//   Out: r3 = 1, or 0 when it can't be loaded now
// (name unconfirmed)
H3_REPLACE_INT(82141690, store_entry_get_room, {
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32, extra = ctx.r5.u32, index = handle & 0xFFFF;
    // {.., +3 (byte) is it loaded or being loaded, .., +12 its memory, +16 how large}
    const uint32_t entry = Load32(Load32(store) + 68) + index * 20, sizes = Load32(store + 48);
    if (Load8(entry + 3) != 0)
        return 0u;
    GuestFrame frame(ctx, base, 160 - 80);
    if (CallMethod(ctx, base, sizes, 4, handle) == 0)
    {
        // It needs none
        Call(ctx, base, store_entry_change_state, store, handle, 1u, extra);
        return 1u;
    }
    // Look for free memory
    const uint32_t sizeAt = frame.Address(0), room = Call(ctx, base, store_entry_allocate, store, handle, sizeAt);
    if (room == 0)
    {
        // None is free. Is it still needed? (Looking for it can have changed that)
        if (CallMethod(ctx, base, sizes, 4, handle) != 0)
            return 0u;
        Store32(entry + 12, 0);
        Store32(entry + 16, 0);
    }
    else
    {
        Store32(entry + 12, room);
        Store32(entry + 16, Load32(sizeAt));
    }
    MarkEntryLoaded(store, index);
    return 1u;
})

// Gives the tag of a thing that can be placed on a map.
//   In:  r3 {.., +4 the lists of things}; r4 which one
//   Out: r3 = its tag
// (name unconfirmed)
H3_REPLACE_INT(82141860, map_thing_get_tag, {
    const uint32_t lists = Load32(ctx.r3.u32 + 4), which = ctx.r4.u32, thing = Call(ctx, base, joined_table_get_by_handle, lists,
        which);
    const int32_t given = Short(thing + 86);
    return given == -1 ? Load32(thing + 16) : Load32(Load32(Load32(lists) + 4) + uint32_t(given) * 16);
})

// Gets room for an entry of a store from the game's memory for data that comes and goes.
//   In:  r3 the store {its table, .., +12 the memory {.., +60 how large a page is (as a shift), .., +112 its blocks}, +16 where that
//        begins, .., +48 what gives sizes, +52}; r4 the entry; r5 where to put how large the room is
//   Out: r3 = the room, or 0
// (name unconfirmed)
H3_REPLACE_INT(821418C0, store_entry_allocate, {
    enum { kHasRoom = 1, kIsPlaying = 2 };
    // As the console's processor does it: nothing is left when the lower six bits say 32 or more
    const auto ShiftLeft = [](uint32_t value, uint32_t by) { return (by & 63) > 31 ? 0 : value << (by & 63); };
    const uint32_t store = ctx.r3.u32, handle = ctx.r4.u32, sizeAt = ctx.r5.u32, index = handle & 0xFFFF;
    const uint32_t sizes = Load32(store + 48), entry = Load32(Load32(store) + 68) + index * 20;
    GuestFrame frame(ctx, base, 160 - 80);
    // {the entry, where it is, what gives sizes, ..}: to ask whether it is in use
    const uint32_t about = frame.Address(0);
    Store32(about, handle);
    Store32(about + 12, Load32(store + 52));
    Store32(about + 8, sizes);
    Store32(about + 4, entry);
    const uint32_t bytes = CallMethod(ctx, base, sizes, 4, handle);
    const uint32_t block = Call(ctx, base, page_store_allocate, Load32(store + 12), handle, bytes, 0u);
    if (block == kNone)
        return 0u;

    // A block {.., +4 how many pages, +8 the first one}
    const uint32_t memory = Load32(store + 12), pageShift = Load32(memory + 60);
    const uint32_t data = Load32(Load32(memory + 112) + 68) + (block & 0xFFFF) * 24;
    const uint32_t room = ShiftLeft(Load32(data + 8), pageShift) + Load32(store + 16);
    Store32(sizeAt, ShiftLeft(Load32(data + 4), pageShift));
    if (room == 0)
        return 0;
    Store8(entry + 2, Load8(entry + 2) | kHasRoom);
    if (True(Call(ctx, base, cache_block_is_needed, about)))
    {
        const uint32_t own = Load32(Load32(Load32(store + 12) + 112) + 68) + index * 24;
        Store16(own + 2, Load16(own + 2) | kIsPlaying);
    }
    return room;
})

// Passes a question on to the second part of something.
//   In:  r3 {.., +4 the part}; r4 on: passed on
//   Out: r3 = what that gives
// (name unconfirmed)
H3_REPLACE_INT(82141C80, second_part_ask, { return Call(ctx, base, table_entry_make, Load32(ctx.r3.u32 + 4)); })

// Is a list of 39000 bytes empty? The number of its entries stands behind them.
//   In:  r3 the list
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82141C88, inflate_unpacker_is_missing, { return Load32(ctx.r3.u32 + 39000) == 0 ? 1u : 0u; })

// Has such a list filled (its own function 4), and tells how many entries it has then.
//   In:  r3 the list {its functions, .., +8 the entries, .., +39000 how many}
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82141CA0, inflate_unpacker_make, {
    const uint32_t list = ctx.r3.u32;
    CallMethod(ctx, base, list, 16, list + 8);
    return Load32(list + 39000);
})

// When the game has crashed, or a check in it has failed: writes down in which thread and why, and makes a picture of the screen.
//   In:  nothing (what is known stands at 0x82949030 {(4 bytes) there is something, +4 the thread, .., +2632 kind of problem, .., +2640
//        address, +2644 how many more numbers, +2648 these})
//   Out: r3 = 1 when that was done, -1 when only the picture was made, 0 when there was nothing to do
// (name unconfirmed)
H3_REPLACE_INT(82141EA0, crash_write_report, {
    constexpr uint32_t kIsOn = 0x82737703;
    constexpr uint32_t kNoMemory = 0x0073746B, kAssertion = 0x61737274, kBadAddress = 0xC0000005, kNoLibrary = 0xC06D007E;
    constexpr uint32_t kThreadNames = 0x8203A940, kThreadNameBytes = 24, kThreadCount = 9;
    constexpr uint32_t kUnknownThread = 0x8203BCB0, kVersionText = 0x8203B590, kVersion = 0x820212A0, kThreadText = 0x8203B5A0;
    constexpr uint32_t kFailed = 0x8203B5DC, kWarning = 0x8203B5F4, kPlaceText = 0x8203B60C, kReasonText = 0x8203B624;
    constexpr uint32_t kErrorText = 0x8203B640, kUnknownErrorText = 0x8203B684, kInformationText = 0x8203B668, kNothing = 0x820009C0;
    constexpr uint32_t kRead = 0x8203B6C4, kWrite = 0x8203B6CC, kAddressText = 0x8203B6D4, kLibraryText = 0x8203B6FC;
    constexpr uint32_t kThreeTexts = 0x8203AF48, kPictureName = 0x8203B578;
    if (Load32(kCrashNote) == 0)
        return 0u;
    // No other part of the game goes on until this is done
    atomics::Barrier();
    Call(ctx, base, main_suspend_count_change, 1u);
    GuestFrame frame(ctx, base, 1984 - 80);
    const uint32_t problem = Load32(kCrashNote + 2632), problemName = Call(ctx, base, crash_get_name, problem);

    // The picture gets its name from where such files belong
    const auto MakePicture = [&](uint32_t places, uint32_t name, uint32_t kind) {
        Call(ctx, base, sprintf_path, name, kThreeTexts, places, places + 32, kPictureName);
        Call(ctx, base, screen_write_to_file, name, 1u);
        Call(ctx, base, crash_send_report, kind, kCrashNote);
    };
    int32_t result = 0;
    if (Load8(kIsOn) != 0 && problem != kNoMemory)
    {
        const uint32_t text = frame.Address(672), thread = Load32(kCrashNote + 4);
        Store8(text, 0);
        // Which of the game's threads was it?
        uint32_t threadName = kUnknownThread;
        for (uint32_t i = 0; i < kThreadCount; ++i)
        {
            if (Load32(kThreadNumbers + i * 4) == thread)
            {
                threadName = Load32(kThreadNames + i * kThreadNameBytes);
                break;
            }
        }
        // Get the machine into a state in which files can be written
        Call(ctx, base, float_settings_reset);
        Call(ctx, base, locks_release_all);
        Call(ctx, base, crash_folder_prepare);
        const uint32_t address = Load32(kCrashNote + 2640);
        Call(ctx, base, sprintf_1156, text, kVersionText, kVersion);
        Call(ctx, base, csnzappendf_1156, text, kThreadText, threadName, thread);
        if (problem == kAssertion && Load32(kCrashNote + 2644) >= 4)
        {
            // One of the game's own checks: what was wrong, and where in the source
            const uint32_t reason = Load32(kCrashNote + 2648), file = Load32(kCrashNote + 2652), line = Load32(kCrashNote + 2656);
            const uint32_t kind = Load32(kCrashNote + 2660) != 0 ? kFailed : kWarning;
            Call(ctx, base, csnzappendf_1156, text, kPlaceText, kind, file, line);
            if (reason != 0)
                Call(ctx, base, csnzappendf_1156, text, kReasonText, reason);
        }
        else
        {
            if (problemName == 0)
                Call(ctx, base, csnzappendf_1156, text, kUnknownErrorText, problem, address);
            else
                Call(ctx, base, csnzappendf_1156, text, kErrorText, problemName, address);
            Call(ctx, base, csnzappendf_1156, text, kInformationText, kNothing);
            // What more is known: the address that couldn't be read or written, or the library that is missing
            const uint32_t numbers = Load32(kCrashNote + 2644);
            if (problem == kBadAddress && numbers >= 2)
            {
                const uint32_t what = Load32(kCrashNote + 2648) == 0 ? kRead : kWrite;
                Call(ctx, base, csnzappendf_1156, text, kAddressText, what, Load32(kCrashNote + 2652));
            }
            else if (problem == kNoLibrary && numbers >= 1)
                Call(ctx, base, csnzappendf_1156, text, kLibraryText, Load32(Load32(kCrashNote + 2648) + 12));
        }
        // Make the picture, and offer to send the report
        const uint32_t places = frame.Address(336);
        Call(ctx, base, crash_report_get_folder, places);
        MakePicture(places, frame.Address(400), problem);
        Call(ctx, base, crash_report_ask_and_send);
        result = 1;
    }
    else if (Load8(kIsOn) != 0)
    {
        // There is hardly any memory left: only the picture
        const uint32_t places = frame.Address(0);
        Call(ctx, base, crash_report_get_folder, places);
        Call(ctx, base, locks_release_all);
        MakePicture(places, frame.Address(64), kNoMemory);
        result = -1;
    }
    atomics::Barrier();
    // Done: the game may go on
    atomics::Exchange(base, kCrashNote, 0);
    Call(ctx, base, main_suspend_count_change, 0u);
    return uint32_t(result);
})

// Copies memory to a place that the processor doesn't keep a copy of, as fast as it can: whole lines of 128 bytes in the middle.
//   In:  r3 to; r4 from; r5 how many bytes
//   Out: r3 = to
// (name unconfirmed)
H3_REPLACE_INT(82142338, memory_copy_lines, {
    constexpr uint32_t kLine = 128;
    const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, all = ctx.r5.u32;
    // Too short for whole lines
    if (all < 2 * kLine)
        return Call(ctx, base, memory_copy, to, from, all);
    // Up to the first whole line, in the usual way
    const uint32_t before = (0 - to) & (kLine - 1);
    if (before != 0)
        Call(ctx, base, memory_copy, to, from, before);
    const uint32_t lineTo = to + before, lineFrom = from + before, lines = (all - before) & ~(kLine - 1), after = (all - before) & (kLine - 1);
    // The faster way needs a source at a multiple of 16
    if ((lineFrom & 15) == 0)
        Call(ctx, base, XMemCpy128, lineTo, lineFrom, lines);
    else
        Call(ctx, base, memory_copy_lines_unaligned, lineTo, lineFrom, lines);
    // And what is left after the last whole line
    if (after != 0)
        Call(ctx, base, memory_copy, lineTo + lines, lineFrom + lines, after);
    return to;
})

namespace
{
    constexpr uint32_t kTurn = 0x820249C8, kPerDegree = 0x82024FD4;  // 2 pi, pi / 180

    // A table of 1026 directions that are spread evenly over a ball
    uint32_t RandomDirection(uint32_t seed)
    {
        const uint32_t which = (NextRandom(seed) >> 16) * 1026;
        return 0x820361A8 + uint32_t(int32_t(int16_t(which >> 16))) * 12;
    }

    // A fraction in 16 bits, as the graphics chip reads it: 1 bit sign, 5 bits exponent, 10 bits value
    uint32_t ToHalf(uint32_t bits)
    {
        const uint32_t size = bits & 0x7FFFFFFF, sign = bits >> 16 & 0x8000, exponent = size >> 23, digits = size >> 13 & 0x3FF;
        const float value = std::bit_cast<float>(size);
        if (value != value || value > 65504.0f)
            return sign | 0x7FFF;
        if (exponent > 0x70)
            return sign | ((exponent - 0x70) << 10) + digits;
        const uint32_t tooSmall = 0x71 - exponent;
        return sign | (tooSmall > 31 ? 0 : (0x400 + digits) >> tooSmall);
    }
    // Two of them in a word
    uint32_t TwoHalves(uint32_t first, uint32_t second) { return ToHalf(first) << 16 | ToHalf(second); }

    // The console packs small numbers by adding them to 3.0, so that they stand in the lowest bits of the sum
    // A direction: three numbers from -1 to 1 with 10 bits each
    uint32_t PackDirection(uint32_t at)
    {
        uint32_t result = 0;
        for (uint32_t i = 0; i < 3; ++i)
        {
            const float sum = std::bit_cast<float>(Load32(at + 4 * i)) * (511.0f / 4194304.0f) + 3.0f;
            const float least = 0x1.7ffc02p+1f, most = 0x1.8003fep+1f;
            const float kept = !(sum >= least) ? least : sum > most ? most : sum;
            result |= ((std::bit_cast<uint32_t>(kept) - 0x40400000) & 0x3FF) << (10 * i);
        }
        return result;
    }
    // A color part from 0 to 1 as a byte
    uint32_t ToColorByte(uint32_t at)
    {
        const float sum = std::bit_cast<float>(Load32(at)) * (255.0f / 4194304.0f) + 3.0f, most = std::bit_cast<float>(0x404000FFu);
        return std::bit_cast<uint32_t>(sum < 3.0f ? 3.0f : sum > most ? most : sum) & 0xFF;
    }
}

// Gives a new particle where it begins, in which direction it flies, and around what it turns, as its emitter's shape says.
//   In:  r3 the emitter's part of the effect's tag {.., +4 (byte) shape, .., +6 (byte) how the axis is chosen, +7 (byte) how it is turned,
//        .., and properties at +136 size, +168 angle in degrees, +200 angle of the axis, +328 how long it lives, +448 speed, +512 size};
//        r4 what these numbers come from; r5 the particle's start {.., +20 1 / life, .., +44 place, +56 direction and speed, +68 size, +72,
//        .., +92 axis}; r6 the numbers that were used {.., +52 size, +56 angle, +60 angle of the axis, +64 life, +68 speed, +72 size}; r7
//        the system {.., +20 what it is fixed to, +24 color, +28 an object, .., +44 its random numbers}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82144688, particle_choose_start, {
    enum { kSphereCone, kDisc, kBall, kBallInward, kRing, kBallCone, kBoxSides, kBoxCone, kCircle, kLine, kObject };
    constexpr uint32_t kShortestLife = 0x820334A8, kMinusOne = 0x82032938, kPoint = 0x8203AA78, kHasAxis = 1u << 15;
    constexpr uint32_t kAttachmentBytes = 156;  // slot
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t emitter = ctx.r3.u32, values = ctx.r4.u32, start = ctx.r5.u32, used = ctx.r6.u32, system = ctx.r7.u32;
    const uint32_t seed = system + 44, place = start + 44, direction = start + 56, axis = start + 92;
    GuestFrame frame(ctx, base, 272 - 80);
    const double zero = Real(kZero), one = Real(kOne), turn = Real(kTurn), perDegree = Real(kPerDegree);
    const auto Property = [&](uint32_t offset) {
        Call(ctx, base, effect_property_get, emitter + offset, values);
        return ctx.f1.f64;
    };
    const auto Set = [&](uint32_t at, double x, double y, double z) {
        StoreFloat(at, x);
        StoreFloat(at + 4, y);
        StoreFloat(at + 8, z);
    };
    // Between -size and size, by chance
    const auto Between = [&](double size) {
        const double least = -size;
        return Single(NextRandomUnit(seed) * Single(size - least) + least);
    };

    double life = Property(328);
    StoreFloat(used + 64, life);
    if (!(life > Real(kShortestLife)))
        life = Real(kShortestLife);
    StoreFloat(start + 20, Single(one / life));
    StoreFloat(start + 72, zero);
    const uint32_t kind = Call(ctx, base, particle_system_get_particle, system);
    Call(ctx, base, particle_appearance_init, kind, values, start, Load32(system + 24));
    StoreFloat(used + 56, Property(168));
    StoreFloat(used + 52, Property(136));
    const auto Size = [&]() { return Real(used + 52); };
    const auto Angle = [&]() { return Single(Real(used + 56) * perDegree); };

    // Any direction inside a cone around forward: how far from the middle, and to which side
    const auto InCone = [&](double around, double away) {
        const double across = Sine(ctx, base, away), forward = Cosine(ctx, base, away);
        const double side = Single(Sine(ctx, base, around) * across), up = Single(Cosine(ctx, base, around) * across);
        Set(direction, forward, side, up);
    };
    const uint32_t attachment = Load32(system + 20);
    const uint32_t box = attachment != kNone ? TlsElement(ctx, tls::kEffects, attachment, kAttachmentBytes) + 84 : kPoint + 24;

    switch (Load8(emitter + 4))
    {
    case kSphereCone:
    {
        // All from one point, inside a cone
        const double angle = Angle(), around = Single(NextRandomUnit(seed) * turn);
        InCone(around, Single(NextRandomUnit(seed) * angle));
        Set(place, zero, zero, zero);
        break;
    }
    case kDisc:
    {
        // From a circle, straight outward
        const double around = Single(NextRandomUnit(seed) * turn), side = Sine(ctx, base, around), up = Cosine(ctx, base, around);
        Set(direction, zero, side, up);
        Set(place, zero, Single(side * Size()), Single(up * Size()));
        break;
    }
    case kBall:
        // From a ball, straight outward
        Copy(direction, RandomDirection(seed), 12);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Size() * Real(direction + i)));
        break;
    case kBallInward:
    {
        // From a ball toward its middle
        const uint32_t outward = RandomDirection(seed);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            StoreFloat(place + i, Single(Size() * Real(outward + i)));
            StoreFloat(direction + i, -Real(outward + i));
        }
        break;
    }
    case kRing:
    {
        // From a circle, outward and as much forward as the angle says
        const double around = Single(NextRandomUnit(seed) * turn), away = Angle();
        const double side = Sine(ctx, base, around), up = Cosine(ctx, base, around), outward = Sine(ctx, base, away);
        Set(place, zero, Single(Size() * side), Single(Size() * up));
        Set(direction, Cosine(ctx, base, away), Single(outward * side), Single(outward * up));
        break;
    }
    case kBallCone:
    {
        // From a ball, inside a cone
        const double angle = Angle(), around = Single(NextRandomUnit(seed) * turn);
        InCone(around, Single(NextRandomUnit(seed) * angle));
        const uint32_t outward = RandomDirection(seed);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Size() * Real(outward + i)));
        break;
    }
    case kBoxSides:
    {
        // From one of the four sides of a rectangle
        const double away = Angle();
        const bool onSide = (NextRandom(seed) >> 16 & 1) == 0;
        const double forward = Cosine(ctx, base, away);
        const double sign = (NextRandom(seed) >> 16 & 1) != 0 ? Real(kMinusOne) : one;
        double side, up;
        if (onSide)
        {
            side = Single(Real(box) * sign);
            up = Between(Real(box + 4));
        }
        else
        {
            side = Between(Real(box));
            up = Single(Real(box + 4) * sign);
        }
        const double outward = Single(Sine(ctx, base, away) * sign);
        Set(place, zero, side, up);
        Set(direction, forward, onSide ? outward : zero, onSide ? zero : outward);
        break;
    }
    case kBoxCone:
    {
        // From anywhere on a rectangle; all as far away from forward as the angle says
        const double away = Angle(), around = Single(NextRandomUnit(seed) * turn);
        const double side = Sine(ctx, base, around), up = Cosine(ctx, base, around), outward = Sine(ctx, base, away);
        const double y = Between(Real(box)), z = Between(Real(box + 4));
        Set(place, zero, y, z);
        Set(direction, Cosine(ctx, base, away), Single(outward * side), Single(outward * up));
        break;
    }
    case kCircle:
    {
        // From a circle, all upward
        const double around = Single(NextRandomUnit(seed) * turn), side = Sine(ctx, base, around), up = Cosine(ctx, base, around);
        Set(place, zero, Single(Size() * side), Single(Size() * up));
        Set(direction, zero, zero, one);
        break;
    }
    case kLine:
    {
        // From a line, inside a cone
        const double angle = Angle(), around = Single(NextRandomUnit(seed) * turn), away = Single(NextRandomUnit(seed) * angle);
        Set(place, zero, Between(Size()), zero);
        InCone(around, away);
        break;
    }
    case kObject:
        // From somewhere on an object
        Copy(place, kPoint + 24, 12);
        Copy(direction, kPoint + 24, 12);
        if (Load32(system + 28) != kNone)
            Call(ctx, base, breakable_surface_choose_particle_start, Load32(system + 28), place, direction);
        break;
    default:
        break;
    }

    // Some kinds are solid and turn around an axis
    if ((Load32(Call(ctx, base, particle_system_get_particle, system) + 16) & kHasAxis) != 0)
    {
        switch (Load8(emitter + 6))
        {
        case 0:
            Set(axis, one, zero, zero);
            break;
        case 1:
        {
            const double around = Single(NextRandomUnit(seed) * turn), angle = Property(200);
            StoreFloat(used + 60, angle);
            const double away = Single(NextRandomUnit(seed) * Single(angle * perDegree));
            const double across = Sine(ctx, base, away), forward = Cosine(ctx, base, away);
            const double side = Single(Sine(ctx, base, around) * across), up = Single(Cosine(ctx, base, around) * across);
            Set(axis, forward, side, up);
            break;
        }
        case 2:
        {
            const double around = Single(NextRandomUnit(seed) * turn), side = Sine(ctx, base, around);
            Set(axis, zero, side, Cosine(ctx, base, around));
            break;
        }
        case 3:
            Copy(axis, RandomDirection(seed), 12);
            break;
        default:
            break;
        }
        // The same around one of the other two directions
        const uint32_t turned = Load8(emitter + 7);
        const double x = Real(axis), y = Real(axis + 4), z = Real(axis + 8);
        if (turned == 1)
            Set(axis, z, x, y);
        else if (turned == 2)
            Set(axis, y, z, x);
    }

    // How fast
    Call(ctx, base, vector3d_normalize, direction);
    StoreFloat(used + 68, Property(448));
    StoreFloat(used + 72, Property(512));
    if (Real(used + 68) == zero)
        StoreFloat(used + 68, Real(kPoint));  // not quite still
    const double speed = Real(used + 68);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(direction + i, Single(Real(direction + i) * speed));
    StoreFloat(start + 68, Real(used + 72));
    return ctx.r3.u32;
})

// Writes a new particle into the memory where the graphics chip moves and draws it.
//   In:  r3 the pool of particles; r4 (byte) kind of quality, which limits how many there may be at a time; r5 the particle's start (see
//        82144688) {.., +12 its place in the pool, or NONE}; r7 (byte) 1 when it lives forever; f1 now
//   Out: r3 = its place in the pool, or -1 when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82145588, particle_write_for_chip, {
    constexpr uint32_t kHadRoom = 0x8319A4F0, kForever = 0x82000940, kMinusOne = 0x82032938;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t pool = ctx.r3.u32, quality = ctx.r4.u32 & 0xFF, start = ctx.r5.u32, isEndless = ctx.r7.u32 & 0xFF;
    const double now = ctx.f1.f64;
    GuestFrame frame(ctx, base, 304 - 80);
    const uint32_t buffers = Load32(kParticleBuffers), count = Load32(buffers + 1064);
    // The settings for effects say how many particles there may be, for each kind of quality
    const uint32_t limit = Load32(Load32(Load32(Load32(kEffectLimits) + 4) + 552) + quality * 16 + 12);
    uint32_t particle = kNone;
    if (count + 1 <= limit)
    {
        particle = Load32(start + 12);
        if (particle == kNone)
        {
            // It ends when its age, which goes up by +20 each second, reaches 1
            ctx.f1.f64 = Single(Single(Single(Real(kOne) - Real(start + 16)) + now) / Real(start + 20));
            particle = Call(ctx, base, chunk_pool_add_entry, pool, ctx.r4.u32);
        }
    }
    if (particle == kNone)
    {
        Store8(kHadRoom + quality, 0);
        return kNone;
    }
    Store8(kHadRoom + quality, 1);

    // Two buffers are open while particles are being added
    const auto Open = [&](uint32_t buffer) {
        if (Load8(buffer + 56) != 0)
            return;
        Store8(buffer + 56, 1);
        Call(ctx, base, vertex_buffer_lock, buffer);
    };
    const auto Close = [&](uint32_t buffer) {
        if (Load8(buffer + 56) == 0)
            return;
        Store8(buffer + 56, 0);
        Call(ctx, base, vertex_buffer_unlock, buffer);
    };
    Open(buffers + 944);
    Open(buffers + 1004);

    // Each kind of number has a list of its own {the memory, .., +20 how many numbers for each particle, +24 the first one}
    const uint32_t lists = Load32(kParticleBuffers);
    const auto Entry = [&](uint32_t offset, uint32_t bytes) {
        const uint32_t list = lists + offset, index = Load32(list + 20) * count + Load32(list + 24);
        return Load32(Load32(list) + 40) + index * bytes;
    };
    const uint32_t zero = Load32(kZero);
    // Where it is
    const uint32_t placeTo = Entry(412, 16);
    Copy(placeTo, start + 44, 12);
    Store32(placeTo + 12, Load32(kMinusOne));

    // How fast it goes, as three small numbers
    const uint32_t speedTo = Entry(452, 8);
    Store32(speedTo, TwoHalves(Load32(start + 56), Load32(start + 60)));
    Store32(speedTo + 4, TwoHalves(Load32(start + 64), zero));
    Store64(Entry(492, 8), Load64(start + 28));  // random numbers
    Store64(Entry(532, 8), Load64(start + 36));

    // How far it is turned, in 1/65536 of a full turn
    const float turned = std::bit_cast<float>(Load32(start + 72)) * 65536.0f;
    const uint32_t angle = turned > 0.0f ? turned >= 65535.0f ? 0xFFFF : uint32_t(turned) : 0;
    const uint32_t turnTo = Entry(572, 8);
    Store32(turnTo, angle << 16);
    Store32(turnTo + 4, 0);

    // How long it lives, and how old it is
    const uint32_t lifeTo = Entry(612, 8), endsAfter = isEndless != 0 ? Load32(kForever) : Load32(start + 20);
    Store32(lifeTo, TwoHalves(Load32(start + 24), endsAfter));
    Store32(lifeTo + 4, TwoHalves(Load32(start + 16), zero));

    // How large it is, which way it lies, and its color
    Store32(Entry(652, 4), TwoHalves(Load32(start + 68), Load32(start + 108)));
    Store32(Entry(732, 4), PackDirection(start + 92));
    const uint32_t color = ToColorByte(start + 76) << 24 | ToColorByte(start + 80) << 16 | ToColorByte(start + 84) << 8 |
        ToColorByte(start + 88);
    Store32(Entry(812, 4), color);
    // Its place in the pool: which of 16, and which group of 16
    Store32(Entry(908, 4), (particle & 15) << 16 | std::min(particle >> 4, 0xFFFFu));

    // One more in the buffers
    const uint32_t all = Load32(kParticleBuffers);
    Store32(all + 1064, Load32(all + 1064) + 1);
    const uint32_t open = Load32(kParticleBuffers);
    Close(open + 944);
    Close(open + 1004);
    return particle;
})

namespace
{
    // The address by which the graphics chip knows a piece of memory
    uint32_t ChipAddress(uint32_t address)
    {
        return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF) - 0x40000000;
    }

    // A place in a queue of the chip's commands that the processor waits for. The chip counts forward while it works
    template <typename IsBusy>
    void WaitForChip(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t why, IsBusy&& isBusy)
    {
        if (!isBusy())
            return;
        GuestFrame frame(ctx, base, 144 - 80);
        const uint32_t wait = frame.Address(0);  // notes for how long, so that the game can tell when the chip hangs
        Call(ctx, base, device_wait_begin, wait, device, why);
        while (Call(ctx, base, sub_825A7EC8, wait) != 0 && isBusy())
        {
        }
        Call(ctx, base, device_wait_end, wait);
    }
}

// Prepares all of the memory of a picture or of points so that the processor can write there.
//   In:  r3 the resource {.., +24 its address (and 2 other bits), +28 its size (and other bits)}; r4 to r6 (r6 is passed on)
//   Out: r3 = the address by which to write there
// (name unconfirmed)
H3_REPLACE_INT(82145C50, graphics_resource_lock_all, {
    constexpr uint32_t kForChip = 0x03000000, kBothWays = 10;
    const uint32_t resource = ctx.r3.u32, bits = ctx.r6.u32;
    const uint32_t address = Load32(resource + 24) & ~3u, size = Load32(resource + 28) & 0x03FFFFFC;
    GuestFrame frame(ctx, base, 96 - 80);
    Store32(frame.Address(4), kForChip);
    return Call(ctx, base, graphics_resource_lock, resource, kBothWays, 0u, address, 0u, address, size, bits);
})

// Somebody has finished writing to such a resource. When it was the last one, the chip has to see what was written.
//   In:  r3 the resource {kind and how many write (256 each), .., +20 and +24 which part was changed in its two memories {2 bytes from, 2
//        bytes to, in 128 bytes}, or -1}; r4 its first memory; r5 its second memory, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82145FB0, graphics_resource_unlock, {
    constexpr uint32_t kWriters = 0xF00, kOne = 0x100, kIsChipAddress = 1u << 21, kNothingChanged = 0xFFFF0000;
    const uint32_t resource = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    // Each writer counts as 256
    const uint32_t before = atomics::Add(base, resource, -int32_t(kOne)) + kOne;
    if ((before & kWriters) == kOne)
    {
        const auto Show = [&](uint32_t changedAt, uint32_t memory) {
            const uint32_t changed = Load32(changedAt);
            if (changed == kNothingChanged)
                return;
            const uint32_t bits = Load32(resource);
            Store32(changedAt, kNothingChanged);
            // Some resources give the address as the graphics chip sees it already
            const uint32_t chip = (bits & kIsChipAddress) != 0 ? memory : ChipAddress(memory);
            Call(ctx, base, memory_make_visible_to_chip, ((changed >> 16) << 7) + chip, ((changed & 0xFFFF) << 7) + chip);
        };
        Show(resource + 20, first);
        if (second != 0)
            Show(resource + 24, second);
    }
    // The chip may not see anything later than this before it
    atomics::Barrier();
    return ctx.r3.u32;
})

// Draws one view of the game, from its beginning to its end. Views can lie in one another, up to four.
//   In:  r3 the view (its own functions: 0 draw, 4 prepare, 8 begin, 12 make ready); r4 which list for drawing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147098, view_draw_whole, {
    constexpr uint32_t kDeepest = 3;
    const uint32_t view = ctx.r3.u32, list = ctx.r4.u32;
    // It lies in another view: remember it on the stack of views
    Store32(kViewNow, view);
    if (int32_t(Load32(kDrawingDepth)) < int32_t(kDeepest))
    {
        const uint32_t depth = Load32(kDrawingDepth) + 1;
        Store32(kDrawingDepth, depth);
        Store32(kDrawnViews + depth * 4, view);
        CallMethod(ctx, base, view, 4);
    }
    Store8(kVisibilityIsDone, 0);
    // First the pictures that it needs itself, like shadows and mirrors
    Call(ctx, base, view_draw_textures, view, list);
    Call(ctx, base, draw_list_make_current, list, Load32(view + 10688));
    // Then the view itself
    CallMethod(ctx, base, view, 8);
    CallMethod(ctx, base, view, 12);
    CallMethod(ctx, base, view, 0);
    // Back to the one outside
    const int32_t depth = int32_t(Load32(kDrawingDepth)) - 1;
    Store32(kDrawingDepth, uint32_t(depth));
    if (depth >= 0)
        CallMethod(ctx, base, Load32(kDrawnViews + uint32_t(depth) * 4), 4);
    Store32(kViewNow, 0);
    return ctx.r3.u32;
})

// Moves the players' cameras to the newest places where the input has turned them, just before the picture is drawn.
//   In:  nothing (for each user {(byte) there is something, .., +2 (byte) which camera cut it belongs to, .., +4 forward, +16 up, .., +32
//        when})
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147198, cameras_take_newest_directions, {
    constexpr uint32_t kNewestBytes = 40, kUsers = 4, kObserverBytes = 968, kLock = 49;
    constexpr uint32_t kWhen = 0x830EB4B0;
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t newest = kNewestDirections + user * kNewestBytes;
        if (Load8(newest) == 0)
            continue;
        const uint32_t observer = TlsSlot(ctx, tls::kObservers) + user * kObserverBytes + 4;
        if (observer == 0 || Load8(observer + 246) != Load8(newest + 2))
            continue;  // the camera has jumped somewhere else since
        Copy(observer + 420, newest + 4, 12);
        Copy(observer + 432, newest + 16, 12);
        Store64(kWhen, Load64(newest + 32));
    }
    // Gives the lock back {.., how often it was taken, the lock}
    atomics::Add(base, kLocks + 1772, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kLocks + 1776);
    return ctx.r3.u32;
})

// Waits until the graphics chip has read a certain piece of the ring of commands.
//   In:  r3 device {.., +10896 what the chip tells: +4 a place, and in its lowest 2 bits which time around}; r4 the end of the piece; r5
//        which time around the ring it is (lowest 2 bits)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82147BC8, device_wait_for_place, {
    const uint32_t device = ctx.r3.u32, end = ctx.r4.u32, round = ctx.r5.u32;
    WaitForChip(ctx, base, device, 2, [&]() {
        const uint32_t place = Load32(Load32(device + 10896) + 4), behind = (round - place) & 3;
        return behind != 0 && (behind != 1 || end > (place & ~3u));
    });
    return ctx.r3.u32;
})

// Waits until the chip has read so much of the ring that there is room for a number of words.
//   In:  r3 device {.., +10896 what the chip tells: +60 where it reads, .., +14884 the ring's size - 1}; r4 where to write; r5 how many
//   Out: r3 = where the next words go then
// (name unconfirmed)
H3_REPLACE_INT(82147F20, device_wait_for_ring_room, {
    const uint32_t device = ctx.r3.u32, from = ctx.r4.u32, to = (from + ctx.r5.u32) & Load32(device + 14884);
    WaitForChip(ctx, base, device, 1, [&]() {
        const uint32_t reads = Load32(Load32(device + 10896) + 60);
        // The piece can go over the end of the ring
        return from < to ? from < reads && reads <= to : from < reads || reads <= to;
    });
    return to;
})

// Prepares the view of one player: which part of the screen it has, its camera, and the numbers that turn places in the world into places
// on the screen.
//   In:  r3 the view; r4 which part of the screen, from 1; r5 in how many parts it is split; r6 the player; r7 the user; r8 the camera
//        (see camera_init_from), or 0
//   Out: r3 = which of the console's users that is
// (name unconfirmed)
H3_REPLACE_INT(82148240, player_view_prepare, {
    constexpr uint32_t kLayouts = 0x82730BC8, kLayoutBytes = 20, kViewSettingsBytes = 580;  // slot
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t view = ctx.r3.u32, part = ctx.r4.u32, parts = ctx.r5.u32, player = ctx.r6.u32, user = ctx.r7.u32, from = ctx.r8.u32;
    const uint32_t camera = view + 4, projection = view + 140;
    GuestFrame frame(ctx, base, 176 - 80);
    // Which piece of the screen belongs to this player
    Call(ctx, base, view_set_picture_size, camera);
    Call(ctx, base, screen_get_player_part, part, parts, camera + 48, camera + 56);

    // {up, left, down, right} of the part and of what is surely visible, both counted from the corner of the part from now on
    const uint32_t up = Load16(camera + 48), left = Load16(camera + 50);
    Store16(camera + 64, left);
    Store16(camera + 66, up);
    for (uint32_t edge = 0; edge < 8; ++edge)
    {
        const uint32_t at = camera + 48 + edge * 2;
        Store16(at, edge < 2 ? 0 : Load16(at) - ((edge & 1) != 0 ? left : up));
    }

    // How the displays lie depends on the shape of the television, on how many players there are, and on which one this is
    const bool isWide = Load32(Call(ctx, base, video_mode_get) + 12) != 0;
    const uint32_t layout = Load32(kLayouts + (((isWide ? 4u : 0u) + parts) * 4 + part - 4) * kLayoutBytes);
    Store32(view + 10700, 0);
    Store32(view + 10696, layout);
    switch (parts)
    {
    case 2:
        Store32(view + 10700, part + (layout == 3 ? 61 : 59));
        break;
    case 3:
        Store32(view + 10700, part != 0 ? part + 63 : layout == 3 ? 61u : 59u);
        break;
    case 4:
        Store32(view + 10700, part + 63);
        break;
    }

    // The camera, with the numbers of its own that are at the end of what was given (20 bytes)
    Call(ctx, base, camera_init_from, camera, from);
    if (from == 0)
        Store32(view + 676, 0);
    else
        Copy(view + 676, from + 68, 20);
    // From the world to the screen
    const uint32_t scale = frame.Address(0);
    Call(ctx, base, screen_scale_and_offset, camera, scale);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, camera_get_projection, camera, scale, projection);
    // The same again, for what is drawn one picture later
    Call(ctx, base, memory_copy, view + 332, camera, 136u);
    Call(ctx, base, memory_copy, view + 468, projection, 192u);
    // Whose view it is
    Store32(view + 10676, part);
    Store32(view + 10680, parts);
    Store32(view + 10684, player);
    Store32(view + 10688, user);
    const uint32_t signedIn = Call(ctx, base, signed_in_user_find, user);
    Store32(view + 10692, signedIn);
    // What has been worked out for this part of the screen, like how bright it is
    Store32(view + 664, TlsSlot(ctx, tls::kRenderGameGlobals) + part * kViewSettingsBytes);
    return signedIn;
})
