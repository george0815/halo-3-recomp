// How the points of beams lie in the graphics chip's memory, and measuring how long the chip needs.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82171168, device_make_room);
H3_GAME_FUNCTION(82193A90, device_note_counters);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(821950E8, device_tell_frame_shown);
H3_GAME_FUNCTION(821988A8, library_memory_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A8C50, D3DDevice_CreatePerfCounters);
H3_GAME_FUNCTION(825A8CE8, D3DDevice_SetPerfCounterEvents);
PPC_EXTERN_FUNC(sub_825A8B68);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    using namespace h3::native::vars;

    // ---- how points lie in memory ----

    // Where the chip keeps the points of a kind of beam
    struct PointStore
    {
        uint32_t parts;        // where the address of the list is
        uint32_t partCount;
        uint32_t numbers;      // the numbers for the shaders, 32 bytes for each part, which begin with its two sizes
        uint32_t corners;      // where the points are
        uint32_t cornerKind;   // which kind of corners they are for the drawing
        uint32_t layout;       // and which layout the shaders use
    };

    // Two lists tell how a kind of corners lies in memory.
    // The first, 53 bytes for each kind: {which one, then 4 bytes for each part: {its kind, how it is stored, its use, its number}, and 255 at
    // the end}
    constexpr uint32_t kCornerLayouts = 0x82730580, kCornerLayoutSize = 53;
    // The second is for the chip, 768 bytes for each layout, 12 for each part: {(2 bytes) which stream, (2 bytes) where, +4 how it is stored,
    // .., +9 its use, +10 its number}
    constexpr uint32_t kLayoutSize = 768, kEntrySize = 12;
    constexpr uint32_t kLayoutEnd = 0x8204B994;  // the entry that ends such a layout
    constexpr uint32_t kUseOfPart = 0x82024A0C;  // what the shaders use each kind of part for

    // Gives each part its place, and writes down where it is. A part: {its functions, +4 its kind, +8 its number, +12 the points, .., +32 and
    // +36 its size}
    uint32_t MakePointLayout(PPCContext& ctx, uint8_t* base, const PointStore& store)
    {
        enum { kSetPlace = 0, kGetSize = 8, kGetStorage = 12, kGetFormat = 16 };  // functions of a part
        const auto PartAt = [&](uint32_t number) { return Load32(Load32(store.parts) + number * 4); };
        const auto Ask = [&](uint32_t part, uint32_t function) { return CallMethod(ctx, base, part, function); };

        // All parts together, filled up so that the largest part fits a whole number of times
        uint32_t largest = 0, sum = 0;
        for (uint32_t i = 0; i < store.partCount; ++i)
        {
            const uint32_t part = PartAt(i);
            sum += Ask(part, kGetSize);
            if (largest <= Ask(part, kGetSize))
                largest = Ask(part, kGetSize);
        }
        const uint32_t whole = DivideUnsigned(sum + largest - 1, largest) * largest;

        // Each part gets its place, and tells the shaders its two sizes
        uint32_t used = 0, answer = 0;
        for (uint32_t i = 0; i < store.partCount; ++i)
        {
            const uint32_t part = PartAt(i), functions = Load32(part);
            Store32(part + 12, store.corners);
            CallIndirect(ctx, base, Load32(functions + kSetPlace), part, whole, used);
            answer = Ask(part, kGetSize);
            StoreFloat(store.numbers + i * 32, Single(double(Load32(part + 32))));
            StoreFloat(store.numbers + i * 32 + 4, Single(double(Load32(part + 36))));
            used += answer;
        }

        // What is left over at the end becomes a part of its own, of one to three numbers
        const uint32_t left = whole - used;
        uint32_t leftStorage, leftFormat;
        switch (left)
        {
        case 0: leftStorage = 18; leftFormat = kNone; break;
        case 4: leftStorage = 0; leftFormat = 0x2C83A4; break;
        case 8: leftStorage = 1; leftFormat = 0x2C23A5; break;
        case 12: leftStorage = 2; leftFormat = 0x2A23B9; break;
        default: return answer;  // doesn't happen: all sizes are multiples of 4, and none is over 16
        }
        const uint32_t entryCount = store.partCount + (left != 0 ? 1 : 0);

        // The first list
        const uint32_t kinds = kCornerLayouts + store.cornerKind * kCornerLayoutSize, kindEntries = kinds + 1;
        Store8(kinds, store.cornerKind);
        for (uint32_t i = 0; i < store.partCount; ++i)
        {
            const uint32_t part = PartAt(i), entry = kindEntries + i * 4;
            Store8(entry, Load32(part + 4));
            answer = Ask(part, kGetStorage);
            Store8(entry + 1, answer);
            Store8(entry + 2, Load32(kUseOfPart + Load32(part + 4) * 4));
            Store8(entry + 3, Load32(part + 8));
        }
        if (left != 0)
        {
            const uint32_t entry = kindEntries + store.partCount * 4;
            Store8(entry, 0);
            Store8(entry + 1, leftStorage);
            Store8(entry + 2, 0);
            Store8(entry + 3, 15);
        }
        Store8(kindEntries + entryCount * 4, 255);

        // The second: find its end. If its last entry comes from another stream than the first, this was done already
        const uint32_t first = kVertexLayouts + store.layout * kLayoutSize;
        uint32_t end = first;
        while (CompareBytes(end, kLayoutEnd, kEntrySize) != 0)
            end += kEntrySize;
        if (64 - int32_t(end - first) / int32_t(kEntrySize) < 64 && Load16(end - kEntrySize) >= 1)
            return answer;
        for (uint32_t i = 0; i < store.partCount; ++i)
        {
            const uint32_t part = PartAt(i), entry = end + i * kEntrySize;
            Store16(entry, 1);
            Store16(entry + 2, Ask(part, kGetSize) * Load32(part + 36));
            answer = Ask(part, kGetFormat);
            Store32(entry + 4, answer);
            Store8(entry + 8, 0);
            Store8(entry + 9, Load32(kUseOfPart + Load32(part + 4) * 4));
            Store8(entry + 10, Load32(part + 8));
        }
        if (left != 0)
        {
            const uint32_t entry = end + store.partCount * kEntrySize;
            Store16(entry, 1);
            Store16(entry + 2, used);
            Store32(entry + 4, leftFormat);
            Store8(entry + 8, 0);
            Store8(entry + 9, 0);
            Store8(entry + 10, 15);
        }
        Copy(end + entryCount * kEntrySize, kLayoutEnd, kEntrySize);
        return answer;
    }

    // ---- measuring ----

    // Two places where the graphics library finds the functions of a debugger or profiler, if one listens
    constexpr uint32_t kDebugger = 0x820005E0, kProfiler = 0x820006D0;
    uint32_t Listener(uint32_t kind) { return Load32(Load32(kind)); }

    constexpr uint32_t kIsCounting = 10942, kWanted = 16704, kAnswer = 16708, kFrameTime = 21556, kBeganLow = 21560, kBeganHigh = 21564;
    constexpr uint32_t kCounters = 21612, kMarks = 21628, kState = 21632, kRead = 21636, kWritten = 21640;
    constexpr uint32_t kCounterSets = 4;

    // Begins or ends a recording, if that is wanted
    void UpdateRecording(PPCContext& ctx, uint8_t* base, uint32_t device)
    {
        constexpr uint32_t kFileName = 0x82006518;  // "e:\xbperfview.cap"
        enum { kBegin = 0x100, kEnd = 0x400 };
        const uint32_t wanted = Load32(device + kWanted);
        if ((wanted & (kBegin | kEnd)) == 0)
            return;
        // Without a debugger this would go wrong, but then nobody asks for a recording
        const uint32_t debugger = Listener(kDebugger), recorder = debugger != 0 ? Load32(debugger + 32) : 0;
        if ((wanted & kEnd) != 0)
        {
            Store32(device + kAnswer, CallIndirect(ctx, base, Load32(recorder + 16), device));
            Store32(device + kWanted, 0);
            return;
        }
        const uint32_t answer = CallIndirect(ctx, base, Load32(recorder + 12), kFileName, (wanted & 0xFF) << 20);
        Store32(device + kAnswer, answer);
        // It ends with the next frame
        Store32(device + kWanted, int32_t(answer) < 0 ? 0 : (Load32(device + kWanted) & ~uint32_t(kBegin)) | kEnd);
    }

    // Tells the chip what to count, and makes the sets of counters
    void BeginCounting(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t wishes)
    {
        // For each part of the chip which of its events are counted: {how many bytes behind the beginning, which event}. The numbers are the
        // chip's own
        constexpr uint32_t kEvents[][2] = {{0, 0}, {4, 1}, {60, 8}, {64, 13}, {68, 37}, {216, 19}, {220, 19}, {224, 6}, {228, 25}, {232, 26},
            {116, 200}, {44, 30}};
        constexpr uint32_t kWishesSize = 240, kMarksSize = 32, kMarksUse = 0xA2800000;
        Call(ctx, base, memory_fill, wishes, 0u, kWishesSize);
        for (const auto& [at, event] : kEvents)
            Store32(wishes + at, event);
        if ((Load8(device + kIsCounting) & 1) == 0)
            Call(ctx, base, sub_825A8B68, device, 1u);
        for (uint32_t i = 0; i < kCounterSets; ++i)
            if (Load32(device + kCounters + i * 4) == 0)
                Store32(device + kCounters + i * 4, Call(ctx, base, D3DDevice_CreatePerfCounters, device, 1u));
        Call(ctx, base, D3DDevice_SetPerfCounterEvents, device, wishes);
        const uint32_t marks = Load32(device + kMarks);
        Store32(device + kRead, 0);
        Store32(device + kWritten, 0);
        if (marks == 0)
            Store32(device + kMarks, Call(ctx, base, library_memory_get, kMarksSize, kMarksUse));
    }

    // The numbers of the chip's registers that count something: 60 counters of 8 bytes each, first the lower half, then the upper one.
    // They belong to the parts of the chip one after the other: the reader of the commands, shaders, textures, depth, memory, ..
    constexpr uint32_t kCounterHalves[] = {
        487, 488, 919, 920, 921, 922, 3532, 3533, 3534, 3535, 3536, 3537, 3538, 3539, 3148, 3149, 3150, 3151, 3152, 3153, 3154, 3155, 3658,
        3657, 3661, 3660, 3664, 3663, 3667, 3666, 3212, 3213, 3214, 3215, 3216, 3217, 3218, 3219, 3228, 3229, 3230, 3231, 3232, 3233, 3234,
        3235, 4102, 4101, 4105, 4104, 3591, 3590, 3594, 3593, 3670, 3669, 3673, 3672, 3676, 3675, 3679, 3678, 3682, 3681, 3685, 3684, 3688,
        3687, 3691, 3690, 3694, 3693, 3697, 3696, 3700, 3699, 3703, 3702, 3706, 3705, 3709, 3708, 3617, 3616, 3620, 3619, 3626, 3625, 3629,
        3628, 3635, 3634, 3638, 3637, 3644, 3643, 3647, 3646, 3544, 3545, 3848, 3849, 3850, 3851, 3852, 3853, 3854, 3855, 2071, 2070, 2135,
        2134, 2586, 2585, 2589, 2588, 2592, 2591, 74, 73,};

    // The address by which the chip knows a place in memory. (The highest part of the memory lies 4096 bytes further on for it)
    uint32_t AddressForChip(uint32_t address) { return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF); }
}

// Has the graphics chip write down all its counters, as soon as it gets to this place in its list of commands.
//   In:  r3 device: {.., +48 where the last command is, .., +56 until where this part of the list goes, .., +10908 the number of the group of
//          commands that is being written now}
//        r4 set: where the counters go {.., +4 the memory for the 60 numbers, .., +12 with which group of commands they come}
//        r5 waits: bit 0: the chip first finishes all that it has begun
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82193A90, device_note_counters, {
    // Two commands for the chip. The first is followed by a 0, the second by the number of a register and by an address
    constexpr uint32_t kWaitUntilIdle = 0xC0002600, kStoreRegister = 0xC0013E00;
    constexpr uint32_t kTurnBytes = 2;  // in the address: the chip has to store the bytes in the processor's order
    constexpr uint32_t kNext = 48, kEndOfPart = 56, kGroup = 10908, kHalves = std::size(kCounterHalves);
    const uint32_t device = ctx.r3.u32, set = ctx.r4.u32, waits = ctx.r5.u32;
    GuestFrame frame(ctx, base, 176 - 80);

    // The same set may still be in use
    if (const uint32_t group = Load32(set + 12); group != 0)
        Call(ctx, base, device_wait_for, group);
    if ((waits & 1) != 0)
    {
        uint32_t next = Load32(device + kNext);
        if (next > Load32(device + kEndOfPart))
            next = Call(ctx, base, device_begin_command_part, device);
        Store32(next + 4, kWaitUntilIdle);
        Store32(next + 8, 0);
        Store32(device + kNext, next + 8);
    }

    // The upper half of a number lies before the lower one
    const uint32_t memory = Load32(set + 4);
    uint32_t next = Call(ctx, base, device_make_room, device, kHalves * 3);
    for (uint32_t i = 0; i < kHalves; ++i, next += 12)
    {
        Store32(next + 4, kStoreRegister);
        Store32(next + 8, kCounterHalves[i]);
        Store32(next + 12, AddressForChip(memory + (i ^ 1) * 4) | kTurnBytes);
    }
    const uint32_t group = Load32(device + kGroup);
    Store32(device + kNext, next);
    Store32(set + 12, group);
    return next;
})

// Gives the parts of a point of a beam of light that last their places in the graphics chip's memory, one after the other, and adds them
// to the layout of its corners, so that the shaders can read them.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(824641B8, light_volume_layout_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The beams of light: three parts
    constexpr PointStore kLightVolumes = {0x827BF330, 3, 0x827BF350, 0x827BF2F4, 19, 12};
    GuestFrame frame(ctx, base, 208 - 80);
    return MakePointLayout(ctx, base, kLightVolumes);
})

// The same for the points of the trails behind things (contrails).
//   In:  r3 tables: {where the list of the eight parts is, .., +64 for each part 32 bytes, which begin with its two sizes}
//        r5 corners: where the points are
//   Out: r3 = a leftover
H3_REPLACE_INT(82462718, contrail_layout_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t tables = ctx.r3.u32;
    const PointStore contrails = {tables, 8, tables + 64, ctx.r5.u32, 18, 11};
    GuestFrame frame(ctx, base, 208 - 80);
    return MakePointLayout(ctx, base, contrails);
})

// The same for the points of the beams of weapons.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(824656F0, beam_layout_make, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The beams of weapons: four parts
    constexpr PointStore kBeams = {0x827BF550, 4, 0x827BF580, 0x827BF508, 29, 21};
    GuestFrame frame(ctx, base, 208 - 80);
    return MakePointLayout(ctx, base, kBeams);
})

// At the end of each frame: begins or ends a recording for the program that measures the graphics chip (if that is connected), notes how
// long the frame took, and has the chip count what it does.
//   In:  r3 device: {.., +10942 (byte) 1 while the chip counts, .., +16704 what is wanted: 0xFF how many million bytes, 0x100 begin a
//          recording, 0x400 end it, +16708 whether that worked, .., +21556 how long the frame took, +21560 and +21564 when it began, ..,
//          +21576 and +21584 (8 bytes) for how long which processor waited, +21592 and +21596 the same for the last frame, .., +21612
//          four sets of counters, +21628 marks that the chip writes, +21632 1 = begin to count, 2 = counts, +21636 which set was read
//          last, +21640 which one is written}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(821937E8, device_update_measuring, {
    enum { kBegins = 1, kCounts = 2 };
    const uint32_t device = ctx.r3.u32;
    GuestFrame frame(ctx, base, 384 - 80);
    UpdateRecording(ctx, base, device);

    // How long the frame took. The time is one number of 8 bytes, but the two halves are stored the other way round
    const uint64_t began = uint64_t(Load32(device + kBeganHigh)) << 32 | Load32(device + kBeganLow), now = __rdtsc();
    if (began != 0)
        Store32(device + kFrameTime, uint32_t(now) - uint32_t(began));
    const uint64_t waitedOne = Load64(device + 21576), waitedOther = Load64(device + 21584);
    const uint32_t state = Load32(device + kState);
    Store64(device + 21576, 0);
    Store32(device + 21592, uint32_t(waitedOne));
    Store32(device + kBeganHigh, uint32_t(now >> 32));
    Store32(device + kBeganLow, uint32_t(now));
    Store32(device + 21596, uint32_t(waitedOther));
    Store64(device + 21584, 0);

    if (state == kBegins)
    {
        BeginCounting(ctx, base, device, frame.Address(16));
        Store32(device + kState, kCounts);
    }
    else if (state == kCounts)
    {
        if ((Load8(device + kIsCounting) & 1) == 0)
            Call(ctx, base, sub_825A8B68, device, 1u);
        // The next set of counters, unless it wasn't read yet
        const uint32_t written = Load32(device + kWritten), next = written == kCounterSets - 1 ? 0 : written + 1;
        if (next != Load32(device + kRead))
        {
            Call(ctx, base, device_note_counters, device, Load32(device + kCounters + next * 4), 0u);
            Store32(device + kWritten, next);
        }
    }
    // Tell those who listen that the frame is over
    const uint32_t answer = Call(ctx, base, device_tell_frame_shown, device);
    const uint32_t profiler = Listener(kProfiler), function = profiler != 0 ? Load32(profiler + 4) : 0;
    return function != 0 ? CallIndirect(ctx, base, function, 0u) : answer;
})
