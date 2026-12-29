// Sounds in space: how loud each loudspeaker plays a sound, checking what is given to the sound system. Also collecting what can be seen, the
// locks of holders of resources, and preparing memory that both the processor and the graphics chip use.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(820F0608, real_approach);
H3_GAME_FUNCTION(820F8688, sound_get_playback);
H3_GAME_FUNCTION(82103AD8, get_current_thread_id);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8213BCE8, x3daudio_calculate);  // light_evaluate
H3_GAME_FUNCTION(8213FAD8, cache_begin_round);
H3_GAME_FUNCTION(82140640, cache_entries_use);
H3_GAME_FUNCTION(82145ED8, rasterizer_wait_for_fence);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(822ABE48, visibility_region_is_done);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A7D18, device_wait_begin);
H3_GAME_FUNCTION(825A7D48, device_wait_end);
PPC_EXTERN_FUNC(sub_825A3900);
PPC_EXTERN_FUNC(sub_825A7EC8);  // D3D_WaitForFence
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp__KfLowerIrql);
PPC_EXTERN_FUNC(__imp__RtlTryEnterCriticalSection);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // The device of the graphics system {.., +48 where the next command goes, .., +56 the end of the room for them, ..}
    constexpr uint32_t kGraphicsDevice = 0x820006B8;

    // Gives the lock back once, if this thread holds it
    void ReleaseSoundLock(PPCContext& ctx, uint8_t* base)
    {
        const uint32_t held = Load32(kAudioLock + 4);
        if (held == 0 || ctx.r13.u32 != Load32(kAudioLock + 8))
            return;
        Store32(kAudioLock + 4, held - 1);
        if (held != 1)
            return;
        const uint32_t level = Load8(kAudioLock + 12);
        Store8(kAudioLock + 12, 0);
        Store32(kAudioLock + 8, 0);
        Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, kAudioLock);
        Call(ctx, base, __imp__KfLowerIrql, level);
    }

    // Memory has another address for the graphics chip than for the processor
    uint32_t ToGraphicsAddress(uint32_t address) { return (((address >> 20) + 512) & 0x1000) + (address & 0x1FFFFFFF); }
}

// Works out how a sound in space is heard: how loud from each loudspeaker, how much echo, and how much higher or lower because it moves.
//   In:  r3 where to put it {volumes .., +48 pitch, +52 and +56 filters, +60 how loud, +64 how much echo}; r4 the listener; r5 how many channels the
//        sound has; r6 passed on; r7 the sound {.., +4 bits, +8 place, +20 speed, +32 forward, +44 up, +56 echo, +60 loudness, +68 and +72 how fast
//        both may change}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213BB10, sound_calculate_3d, {
    constexpr uint32_t kOutputs = 6, kWhatToCalculate = 0x1003D, kAtOnce = 4;  // six loudspeakers; bits; a bit: don't change slowly
    const uint32_t out = ctx.r3.u32, listener = ctx.r4.u32, channels = ctx.r5.u32, passedOn = ctx.r6.u32, sound = ctx.r7.u32;
    GuestFrame frame(ctx, base, 256);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t curve = frame.Address(0), points = frame.Address(16), angles = frame.Address(32);
    const uint32_t result = frame.Address(64), source = frame.Address(112);
    const double zero = Real(kZero), one = Real(kOne);
    for (uint32_t i = 0; i < 100; i += 4)
        Store32(source + i, 0);

    // A curve with two points: always equally loud, no matter how far away. The game works this out by itself
    StoreFloat(points, zero);
    StoreFloat(points + 4, one);
    StoreFloat(points + 8, one);
    StoreFloat(points + 12, one);
    Store32(curve, points);
    Store32(curve + 4, 2);
    for (uint32_t i = 0; i < kOutputs; ++i)
        StoreFloat(angles + i * 4, zero);  // all channels come from the same direction

    Copy(source + 4, sound + 32, 24);   // forward and up
    Copy(source + 28, sound + 8, 24);   // place and speed
    Store32(source + 60, channels);
    StoreFloat(source + 64, zero);
    Store32(source + 68, angles);
    Store32(source + 72, curve);
    Store32(source + 88, curve);
    StoreFloat(source + 92, Real(kLargest));

    for (uint32_t i = 0; i < 48; i += 4)
        Store32(result + i, 0);
    Store32(result, out);  // the volumes go there directly
    Store32(result + 8, channels);
    Store32(result + 12, kOutputs);
    Call(ctx, base, x3daudio_calculate, listener, passedOn, source, kWhatToCalculate, result);
    StoreFloat(out + 52, Real(result + 24));
    StoreFloat(out + 56, Real(result + 36));
    const double loudness = Single(Real(sound + 60) * Real(result + 16)), echo = Single(Real(sound + 56) * Real(result + 20));
    if ((Load32(sound + 4) & kAtOnce) == 0)
    {
        const auto Approach = [&](uint32_t value, double goal, uint32_t step) {
            ctx.f1.f64 = goal;
            ctx.f2.f64 = Real(step);
            Call(ctx, base, real_approach, value);
        };
        Approach(out + 60, loudness, sound + 72);
        Approach(out + 64, echo, sound + 68);
    }
    else
    {
        StoreFloat(out + 60, loudness);
        StoreFloat(out + 64, echo);
    }
    StoreFloat(out + 48, Real(result + 28));
    return ctx.r3.u32;
})

// Shares a sound between the two loudspeakers that are next to its direction. The nearer one gets more of it.
//   In:  r3 speakers: the loudspeakers: {which there are, as bits, .., +8 place of the one for low tones, or -1}
//        r6 the bits
//        r7 table: table of volumes: {the table, .., +8 length of a row}
//        r8 channel: channel of the sound
//        f1 loudness: how loud
//        f2 the direction, an angle
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213C850, sound_share_between_speakers, {
    // Angles: the numbers in their names are degrees; L is left, R is right
    constexpr uint32_t kFront = 0x82000AF8, kBack = 0x82000B58, kL22 = 0x820009F8, kR22 = 0x82000A00, kL45 = 0x82000970, kR45 = 0x82000B10;
    constexpr uint32_t kL90 = 0x82000A18, kR90 = 0x82000A90, kL135 = 0x820009FC, kR135 = 0x82000B04;
    constexpr uint32_t kMinusHalfTurn = 0x82000C20, kTurn = 0x82000AD4, kLessThanAll = 0x82000A3C, kMoreThanAll = 0x82000B94;  // .., .., -4, 4
    constexpr uint32_t kSmallest = 0x82000AB8, kOneHere = 0x82000AFC;
    constexpr uint32_t kSkipsCenter = 0x10000, kHasCenter = 0x4;
    const uint32_t speakers = ctx.r3.u32, bits = ctx.r6.u32, table = ctx.r7.u32, channel = ctx.r8.u32;
    const double loudness = ctx.f1.f64, direction = ctx.f2.f64;
    GuestFrame frame(ctx, base, 320);
    ppc::FlushModeOff flushModeOff(ctx);

    // The angles at which the loudspeakers stand, in the order of their channels. One in the front center can be left out
    const uint32_t which = Load32(speakers);
    const bool skipsCenter = (bits & kSkipsCenter) != 0;
    uint32_t angles[7] = {};
    uint32_t count = 0;
    const auto Use = [&](std::initializer_list<uint32_t> list) {
        count = 0;
        for (const uint32_t angle : list)
            angles[count++] = angle;
    };
    // Each setup of loudspeakers has its own set of bits
    switch (which)
    {
    case 0x3:
    case 0xB:
        Use({kL90, kR90});
        break;
    case 0x33:
    case 0x3B:
        Use({kL45, kR45, kL135, kR135});
        break;
    case 0x3F:
        if (skipsCenter)
            Use({kL45, kR45, kL135, kR135});
        else
            Use({kL45, kR45, kFront, kL135, kR135});
        break;
    case 0xFF:
        if (skipsCenter)
            Use({kL45, kR45, kL135, kR135, kL22, kR22});
        else
            Use({kL45, kR45, kFront, kL135, kR135, kL22, kR22});
        break;
    case 0x107:
        if (skipsCenter)
            Use({kL45, kR45, kBack});
        else
            Use({kL45, kR45, kFront, kBack});
        break;
    case 0x60F:
        if (skipsCenter)
            Use({kL45, kR45, kL90, kR90});
        else
            Use({kL45, kR45, kFront, kL90, kR90});
        break;
    case 0x63F:
        if (skipsCenter)
            Use({kL45, kR45, kL135, kR135, kL90, kR90});
        else
            Use({kL45, kR45, kFront, kL135, kR135, kL90, kR90});
        break;
    default:
        break;
    }

    // The nearest one on each side of the direction
    const double front = Real(kFront), half = Real(kBack), minusHalf = Real(kMinusHalfTurn), turn = Real(kTurn);
    int32_t before = -1, after = -1;
    double toBefore = Real(kLessThanAll), toAfter = Real(kMoreThanAll);
    for (uint32_t i = 0; i < count; ++i)
    {
        double angle = Single(direction - Real(angles[i]));
        if (angle > half)
            angle = Single(angle - turn);
        else if (angle < minusHalf)
            angle = Single(angle + turn);
        if (!(angle > front) && angle > toBefore)
        {
            before = int32_t(i);
            toBefore = angle;
        }
        else if (!(angle < front) && angle < toAfter)
        {
            after = int32_t(i);
            toAfter = angle;
        }
    }
    // How far away are both, without the sign?
    if (toBefore < front)
        toBefore = -toBefore;
    if (toAfter < front)
        toAfter = -toAfter;
    // Nothing on one side: then the first one plays all of it
    if (before == -1 || after == -1)
        before = after = 0;

    // The channels of the center and of the low tones stand behind the first two, and are not in the list
    const auto SkipBehind = [&](int32_t place) {
        if (before > place)
            ++before;
        if (after > place)
            ++after;
    };
    if (skipsCenter)
        SkipBehind(1);
    if (Load32(speakers + 8) != kNone)
        SkipBehind((which & kHasCenter) != 0 ? 2 : 1);

    const auto VolumeOf = [&](int32_t speaker) { return Load32(table) + (Load32(table + 8) * uint32_t(speaker) + channel) * 4; };
    const auto Add = [&](int32_t speaker) {
        const uint32_t volume = VolumeOf(speaker);
        StoreFloat(volume, Single(Real(volume) + loudness));
    };
    // It comes right from one of them: only this one plays it
    if (const double nothing = Real(kSmallest); toBefore < nothing)
        Add(before);
    else if (toAfter < nothing)
        Add(after);
    else
    {
        // The angle between both is stretched to a quarter turn; its tangent tells how both share the sound
        ctx.f1.f64 = Single(Single(toBefore * Real(kR90)) / Single(toAfter + toBefore));
        Call(ctx, base, game_tan);
        const double ratio = Single(ctx.f1.f64), first = Single(loudness / Single(ratio + Real(kOneHere)));
        const uint32_t volume = VolumeOf(before);
        StoreFloat(volume, Single(first + Real(volume)));
        const uint32_t otherVolume = VolumeOf(after);
        StoreFloat(otherVolume, Single(ratio * first + Real(otherVolume)));
    }
    return ctx.r3.u32;
})

// Finds out for a sound that begins, whether it is only heard in the headset of one controller, and how it is played again and again.
//   In:  r4 sound: {list in the upper two bits, place in this list}
//        r6 out: where to put the result: {.., +1056 controller or -1, +1060 how often again or -1, +1064 (byte) a switch}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213D580, sound_get_playing_options, {
    constexpr uint32_t kEntrySize = 76;
    constexpr uint32_t kFirstHeadset = 245;  // the game's own names: controller_0_headset to controller_3_headset
    enum : uint32_t { kInGlobals = 1, kInScenario = 2 };
    const uint32_t sound = ctx.r4.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 16);
    // Sounds are listed in two places: for the whole game and for this level
    const auto ListOf = [&](uint32_t where) {
        if (where == kInScenario)
            return Load32(Load32(kScenario) + 1508);
        if (where == kInGlobals && Load32(Load32(kGameGlobalsTag) + 188) != 0)
            if (const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 192); settings != 0)
                return Load32(settings + 28);
        return kNone;
    };
    const uint32_t list = ListOf(sound >> 30);
    const uint32_t name = list == kNone ? kNone : Load32(Load32(TagData(list) + 4) + (sound & 0x3FFFFFFF) * kEntrySize);
    const uint32_t controller = name - kFirstHeadset;
    Store32(out + 1056, controller <= 3 ? controller : kNone);

    // How often is it played?
    const uint32_t playback = Call(ctx, base, sound_get_playback, kNone, sound);  // {.., +12 bits, +16 how many times}
    if (playback == 0 || Load32(playback + 16) != 1)
    {
        Store32(out + 1060, kNone);
        return ctx.r3.u32;
    }
    Store32(out + 1060, Load32(playback + 16) - 1);
    Store8(out + 1064, Load32(playback + 12) & 1);
    return ctx.r3.u32;
})

// Checks a piece of sound that is given to the sound system, and tells the sound that it begins. When the numbers of the piece don't fit
// together, the original gives back a lock at each mistake (the messages that belong to it aren't in the finished game).
//   In:  r3 sound: the playing sound
//        r4 the piece: {.., +12 length, +16 how often a part is repeated, +20 begin and +24 end of this part, +28 begin and +32 end of
//          what is played}
//        r5 the bits
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8213E8E0, sound_piece_begin, {
    constexpr uint32_t kIsLast = 0x1, kIsChecked = 0x10, kMayRepeatNothing = 0x20;
    constexpr uint32_t kTell = 84, kPieceComes = 24, kListIsNew = 32;  // a function of the sound, and what it is told
    const uint32_t sound = ctx.r3.u32, piece = ctx.r4.u32, bits = ctx.r5.u32 & 0xFF;
    GuestFrame frame(ctx, base, 48);
    const auto Check = [&](bool isRight) {
        if (!isRight)
            ReleaseSoundLock(ctx, base);
    };
    const uint32_t length = Load32(piece + 12), repeats = Load32(piece + 16), repeatBegin = Load32(piece + 20), repeatEnd = Load32(piece + 24);
    const uint32_t begin = Load32(piece + 28);
    // All begins and ends must lie inside of the piece
    if ((bits & kIsChecked) == 0)
    {
        if (Load32(piece + 32) == 0)
            Store32(piece + 32, length);  // no end: all of it
        if (repeats != 0)
        {
            Check(repeatBegin < length);
            Check(repeatEnd <= length);
        }
        Check(begin < length);
        Check(Load32(piece + 32) <= length);
    }
    // The part that is repeated must not be empty, and must not be over already
    if (repeats != 0 && (bits & kMayRepeatNothing) == 0)
    {
        Check(repeatEnd > repeatBegin);
        Check(begin < repeatEnd);
    }
    if (const uint32_t end = Load32(piece + 32); end != 0)
        Check(end > (repeats != 0 ? repeatBegin : begin));

    const auto Tell = [&](uint32_t what, uint32_t more) { CallMethod(ctx, base, sound, kTell, what, more); };
    // All is well: the sound begins
    Tell(kPieceComes, (bits & kIsLast) != 0 ? 8 : 0);
    const uint32_t list = sound + 16, first = Load32(list);
    if (first == list || first == Load32(list + 8))
        Tell(kListIsNew, 0);
    return 0;
})

// Collects all pieces of the level that are in a region that can be seen, and brings a list of kept pieces up to date with them.
//   In:  r3 region: {.., +4, .., +8, .., +108 kept pieces, .., +208, .., +771, .., +776, .., +778 (1 byte each)}
//        r4 passedOn: passed on to the collector if the region wants it
//        r5 giver: who gives the pieces: {functions: how many, how many at least, collect}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213F958, visibility_region_collect, {
    constexpr uint32_t kCollectorFunctions = 0x82001180, kTableSize = 0x2000;
    const uint32_t region = ctx.r3.u32, passedOn = ctx.r4.u32, giver = ctx.r5.u32;
    GuestFrame frame(ctx, base, 24736);
    if (!True(Call(ctx, base, visibility_region_is_done, region + 8)))
        return ctx.r3.u32;
    const uint32_t round = region + 208, kept = region + 108;
    const uint32_t hasRoom = frame.Address(0), found = frame.Address(8), collector = frame.Address(16);
    Call(ctx, base, cache_begin_round, kept, round);
    Store8(hasRoom, 1);
    const auto AskGiver = [&](uint32_t function) { return int32_t(CallMethod(ctx, base, giver, function)); };
    const int32_t all = AskGiver(0), atLeast = AskGiver(4);

    // If there is no more room in the list, only the most important ones are collected
    for (int32_t i = 0; i < (Load8(hasRoom) != 0 ? all : atLeast); ++i)
    {
        // {functions, passed on, two numbers, three tables, how many or -1}
        Store32(collector, kCollectorFunctions);
        Store32(collector + 4, Load8(region + 778) != 0 ? passedOn : 0);
        Store32(collector + 8, 0);
        Store32(collector + 12, 0);
        Store32(collector + 16 + 3 * kTableSize, kNone);
        for (uint32_t table = 0; table < 3; ++table)
            Call(ctx, base, memory_fill, collector + 16 + table * kTableSize, 0u, kTableSize);
        // Let it collect one group, and note the pieces of that as used
        CallMethod(ctx, base, giver, 8, uint32_t(i), collector);
        if (Load8(region + 776) == 0)
            continue;
        Store32(found + 4, 0xFFFF);
        Store32(found, collector + 16);
        Call(ctx, base, cache_entries_use, kept, found, round, region + 4, hasRoom);
    }
    if (Load8(kept + 93) != 0)
        Store8(region + 771, 1);
    Store8(kept + 94, 0);
    return ctx.r3.u32;
})

// Tries to take the lock of a holder of resources, without waiting.
//   In:  r3 holder, or -1
//   Out: r3 (bool) this thread has it now; also if there is no holder
// (name unconfirmed)
H3_REPLACE_INT(82142278, resource_holder_try_lock, {
    constexpr uint32_t kHolderSize = 36;
    const uint32_t holder = ctx.r3.u32;
    if (holder == kNone)
        return 1;
    GuestFrame frame(ctx, base, 32);
    // Another thread has it: don't wait. Else note who has it now, and that it was taken once more
    const uint32_t data = kLockOwners + holder * kHolderSize;
    if (Call(ctx, base, __imp__RtlTryEnterCriticalSection, data + 8) == 0)
        return 0;
    atomics::Exchange(base, data, TlsSlot(ctx, tls::kThreadIndex));
    atomics::Add(base, data + 4, 1);
    return 1;
})

// Prepares memory of a picture or of points so that the processor can write there: waits until the graphics chip doesn't need it any more, throws the
// copy away that the chip keeps, and notes which part will be changed.
//   In:  r3 resource {kind and bits, .., +8 and +12 when the chip needed it last, .., +20 and +24 which parts were changed}; r4 passed on; r5 to r7
//        where its two memories begin; r8 address; r9 size; r10 bits; the ninth value is passed on to the chip
//   Out: r3 = the address by which to write there
// (name unconfirmed)
H3_REPLACE_INT(82145CA0, graphics_resource_lock, {
    enum : uint32_t { kNotChanged = 0x1, kKeepsCopy = 0x2, kDirectly = 0x10, kOnlyReads = 0x1000 };  // bits of r10
    constexpr uint32_t kKind = 0xF, kPicture = 4, kIsPartOfOther = 0x40000000, kNotesChanges = 0x200000, kOneLock = 256;
    constexpr uint32_t kDeviceThread = 0x2A88, kThrownAway = 0x2E28, kDirectMemory = 0xC0000000, kPage = 4096;
    const uint32_t resource = ctx.r3.u32, passedOn = ctx.r4.u32, hasSecond = ctx.r5.u32, begin = ctx.r6.u32, secondBegin = ctx.r7.u32;
    const uint32_t size = ctx.r9.u32, bits = ctx.r10.u32, forChip = Load32(ctx.r1.u32 + 84);
    uint32_t address = ctx.r8.u32;
    GuestFrame frame(ctx, base, 96);

    // A picture can be a part of another one, whose use counts
    uint32_t owner = resource;
    if ((Load32(resource) & kKind) == kPicture && (Load32(resource) & kIsPartOfOther) != 0 && Load32(resource + 24) != 0)
        owner = Load32(resource + 24);
    if (const uint32_t lastUse = Load32(owner + ((bits & (kDirectly | kOnlyReads)) != 0 ? 12 : 8)); lastUse != 0)
        Call(ctx, base, rasterizer_wait_for_fence, Load32(Load32(kGraphicsDevice)), lastUse, passedOn);

    if ((bits & (kKeepsCopy | kDirectly)) == 0)
    {
        const uint32_t device = Load32(Load32(kGraphicsDevice)), from = ToGraphicsAddress(address), to = from + size;
        if (Load32(device + kDeviceThread) == Call(ctx, base, get_current_thread_id))
        {
            uint32_t command = Load32(device + 48);
            if (command > Load32(device + 56))
                command = Call(ctx, base, device_begin_command_part, device);
            // Commands for the chip: write these registers, then wait until it is done
            const uint32_t firstPage = from & ~(kPage - 1), length = ((to + kPage - 1) & ~(kPage - 1)) - firstPage;
            const uint32_t words[] = {0xA31, forChip, 0x10A2F, length, firstPage, 0xC0043C00, 3, 0xA31, 0, 0x80000000, 8};
            uint32_t at = command;
            for (const uint32_t word : words)
                Store32(at += 4, word);
            Store32(device + 48, at);
        }
        else
            Call(ctx, base, sub_825A3900, device + kThrownAway, from, to);  // the thread of the device does it later
    }

    const bool isDirect = (bits & kDirectly) != 0;
    if ((isDirect || (Load32(resource) & kNotesChanges) != 0) && (bits & kNotChanged) == 0)
    {
        // {first, last} piece of 128 bytes that was changed
        const bool isSecond = hasSecond != 0 && secondBegin != 0;
        const uint32_t offset = address - (isSecond ? secondBegin : begin), noted = resource + (isSecond ? 24 : 20);
        const uint32_t before = Load32(noted), firstBefore = before >> 16, lastBefore = before & 0xFFFF;
        const uint32_t first = offset >> 7, last = (offset + size + 127) >> 7;
        Store32(noted, (first < firstBefore ? first : firstBefore) << 16 | (last > lastBefore ? last : lastBefore));
    }
    if (isDirect)
        address = ToGraphicsAddress(address) + kDirectMemory;
    atomics::Add(base, resource, kOneLock);
    return address;
})

// Waits until the graphics chip has come to a certain point of its work.
//   In:  r3 device {.., +0x2A90 where the chip writes how far it is, .., +0x2A9C the newest point}; r4 point, or 0; r5 passed on
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(82145ED8, rasterizer_wait_for_fence, {
    constexpr uint32_t kProgress = 0x2A90, kNewest = 0x2A9C, kDoesNotSend = 0x33A0;
    const uint32_t device = ctx.r3.u32, point = ctx.r4.u32, passedOn = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // The numbers go round, so how far both are behind the newest one is compared
    const auto IsDone = [&] {
        const uint32_t newest = Load32(device + kNewest);
        return newest - point >= newest - Load32(Load32(device + kProgress));
    };
    if (point == 0 || IsDone())
        return ctx.r3.u32;
    if (point == Load32(device + kNewest))
    {
        // It isn't even on the way to the chip
        if (Load32(device + kDoesNotSend) != 0)
            return ctx.r3.u32;
        Call(ctx, base, device_begin_command_part, device);
    }
    if (IsDone())
        return ctx.r3.u32;
    const uint32_t waiting = frame.Address(0);
    Call(ctx, base, device_wait_begin, waiting, device, passedOn);
    while (!IsDone())
        if (Call(ctx, base, sub_825A7EC8, waiting) == 0)
            break;
    Call(ctx, base, device_wait_end, waiting);
    return ctx.r3.u32;
})
