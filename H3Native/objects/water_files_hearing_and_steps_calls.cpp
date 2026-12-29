// Shapes for the physics, effects of a picture, what AI characters hear, where a line meets water, reading of files, and steps of feet.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(820B16F8, actor_is_deaf);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(82101AF8, map_reader_begin);
H3_GAME_FUNCTION(82101C28, file_read);
H3_GAME_FUNCTION(82101DB0, set_last_error_from_status);
H3_GAME_FUNCTION(82101E00, get_last_error_thunk);
H3_GAME_FUNCTION(82122330, biped_foot_touches_ground);
H3_GAME_FUNCTION(821493C0, visible_lists_clear);
H3_GAME_FUNCTION(82149B38, particle_systems_update);  // decal_systems_step
H3_GAME_FUNCTION(8214B590, effects_update_all);
H3_GAME_FUNCTION(8214B6E8, light_volume_systems_update);
H3_GAME_FUNCTION(8214BF30, beam_systems_update);
H3_GAME_FUNCTION(8214C058, decals_step);  // object_notes_step
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(82234438, effect_update_marker_locations);
H3_GAME_FUNCTION(8223B938, effect_update_light);
H3_GAME_FUNCTION(82502E70, actor_end_waiting);
H3_GAME_FUNCTION(82514BD8, actor_hear_about_enemy);
H3_GAME_FUNCTION(8251BC58, actor_hear_from_friend);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_8267B930);
PPC_EXTERN_FUNC(__imp__NtWaitForSingleObjectEx);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // Reads and writes with the state of a request in it {status, +4 how many bytes, +8 place in the file (low), +12 (high), +16 event}
    enum : uint32_t { kPending = 259, kEndOfFile = 0xC0000011 };
}

// Makes the shapes of a list usable after they were loaded with a map: gives each its functions and the address of its corners.
//   In:  r3 the list {how many, +4 where: 64 bytes each {functions, +6 (short) kind of memory, .., +32 corners, +36 and +40 how many, .., +48 how
//        many and +52 where the corners were loaded}}
//   Out: r3 as it came
H3_REPLACE_INT(820F6988, physics_shapes_prepare, {
    constexpr uint32_t kFunctions = 0x82040478, kShapeSize = 64, kNotOwnMemory = 0x80000000, kInMap = 128;
    const uint32_t list = ctx.r3.u32;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
    {
        const uint32_t shape = Load32(list + 4) + i * kShapeSize;
        if (shape != 0)
        {
            const uint32_t count = Load32(shape + 48);
            // Addresses in the file mean nothing here, so they are written anew
            Store32(shape, kFunctions);
            Store32(shape + 32, Load32(shape + 52));
            Store32(shape + 36, count);
            Store32(shape + 40, count | kNotOwnMemory);
        }
        // (The original does this even without a shape)
        Store16(shape + 6, kInMap);
    }
    return list;
})

// Brings everything small and short-lived up to date before a picture is drawn: effects, particles, their trails, and marks on surfaces.
//   In:  f1 how many seconds have passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F7E08, effects_update_for_picture, {
    constexpr uint32_t kEffectSize = 156, kCountsSize = 64;
    const double seconds = ctx.f1.f64;
    GuestFrame frame(ctx, base, 48);
    const auto WithSeconds = [&](PPCFunc& function, uint32_t data) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, function, data);
    };
    // Nothing is counted or seen yet
    Call(ctx, base, memory_fill, kParticleCamera, 0u, kCountsSize);
    Call(ctx, base, visible_lists_clear);
    uint32_t effect = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), kNone);
    // Each effect: its light and its places
    while (effect != kNone)
    {
        const uint32_t data = TlsElement(ctx, tls::kEffects, effect, kEffectSize);
        WithSeconds(effect_update_light, data);
        Call(ctx, base, effect_update_marker_locations, data);
        const uint32_t effects = TlsSlot(ctx, tls::kEffects), next = Call(ctx, base, data_next_index, effects, (effect + 1) & 0xFFFF);
        effect = next == kNone ? kNone : uint32_t(Load16(Element(effects, next, Load32(effects + 36)))) << 16 | next;
    }
    // Then the parts of effects that live on their own
    WithSeconds(particle_systems_update, ctx.r3.u32);
    WithSeconds(effects_update_all, ctx.r3.u32);
    WithSeconds(light_volume_systems_update, ctx.r3.u32);
    WithSeconds(beam_systems_update, ctx.r3.u32);
    WithSeconds(decals_step, ctx.r3.u32);
    return ctx.r3.u32;
})

// Lets an AI character hear of something that others of its group have noticed.
//   In:  r3 the character; r4 who tells it, or -1; r5 the object; r6 what the other one knows about it, or -1; r7 the news {(short) kind: 0 something
//        was done to a friend, 1 there is an enemy, 3 the object was noticed, 4 the object is to be watched for some seconds, .., +4 more about it}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FB278, actor_hear_news, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kFriend = 0, kEnemy = 1, kNoticed = 3, kWatch = 4 };
    constexpr uint32_t kActorSize = 2700, kSleeps = 255, kFourSeconds = 0x8202A1A4;
    const uint32_t actor = ctx.r3.u32, teller = ctx.r4.u32, object = ctx.r5.u32, known = ctx.r6.u32, news = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    // Some don't hear anything, and others sleep
    if (True(Call(ctx, base, actor_is_deaf, actor)))
        return ctx.r3.u32;
    const uint32_t data = TlsElement(ctx, kActors, actor, kActorSize);
    if (Load8(data + 880) == kSleeps)
        return ctx.r3.u32;
    switch (uint32_t(Short(news)))
    {
    case kFriend:
        return Call(ctx, base, actor_hear_from_friend, actor, teller, news + 4);
    case kEnemy:
        return Call(ctx, base, actor_hear_about_enemy, actor, known, teller);
    case kNoticed:
    {
        constexpr uint32_t kHears = 3;
        Call(ctx, base, actor_learn_about_object, actor, object, kHears, kNone, 0u, kNone, kNone, kNone);
        return Call(ctx, base, actor_end_waiting, actor);
    }
    case kWatch:
    {
        // {(short) how long already, (short) how long at most, +4 what it does, +8 the object}
        constexpr uint32_t kWatches = 7;
        const uint32_t watching = data + 2192;
        // Already watching something
        if (Short(watching) > 0)
            break;
        const double perSecond = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));
        Store16(watching + 2, uint32_t(objects::TruncateToInt32(Single(perSecond * Real(kFourSeconds) + Real(kHalf)))));
        Store32(watching + 4, kWatches);
        Store32(watching + 8, object);
        Store16(watching, 0);
        return 0;
    }
    default:
        break;
    }
    return ctx.r3.u32;
})

// Finds where a straight line enters water, in all parts of the level that are loaded.
//   In:  r3 where the line begins; r4 where to and how far; r5 the result {place, +12 which way the surface looks, +24 how far (0 to 1; 1 without
//        water), +28 which part of the level, +32 which water there, +36 (short) material, +40 how the water flows, +52 nothing (three times 0)}
//   Out: r3 = 1 if it enters water; 0 if not, or if it begins in the water already
// (name unconfirmed)
H3_REPLACE_INT(820FBBD0, line_find_water, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPartSize = 108, kWaterSize = 44, kPlaneSize = 16, kWaterMaterial = 1344;
    constexpr uint32_t kOnSurface = 0x82000984, kAngle = 0x82000AD0;         // -0.001; 2 / pi
    constexpr uint32_t kMostFound = 1024, kNotAllocated = 0x80000000, kForLists = 21;
    const uint32_t result = ctx.r5.u32;
    const uint32_t startAt = ctx.r3.u32, wayAt = ctx.r4.u32;
    GuestFrame frame(ctx, base, 4432);
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t end = frame.Address(48), begin = frame.Address(64), search = frame.Address(80);
    const uint32_t found = frame.Address(128);  // {where the list is, +4 how many, +8 for how many there is room}, then the list itself
    StoreFloat(result + 24, one);
    bool hits = false, isInside = false;

    // A body of water is bounded by planes {direction, +12 distance}. The line is inside where it is behind all of them
    const auto TestWater = [&](uint32_t part, uint32_t which, uint32_t water) {
        const int32_t count = int32_t(Load32(water + 20));
        const Vector start = ReadVector(startAt), way = ReadVector(wayAt);
        double enters = zero, leaves = one;
        Vector place{};
        uint32_t entered = 0;  // the plane where it comes in, or 0
        int32_t behind = 0;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t planeAt = Load32(water + 24) + uint32_t(i) * kPlaneSize;
            const Vector plane = ReadVector(planeAt);
            const double distance = Real(planeAt + 12), alongX = Single(plane.x * start.x);
            const double startsAt = Single(Single(Single(plane.y * start.y + Single(plane.z * start.z)) + alongX) - distance);
            const double slope = Single(plane.x * way.x + Single(plane.z * way.z + Single(plane.y * way.y)));
            double crosses = zero;
            if (slope != zero)
                crosses = -Single(Single(Single(Single(start.z * plane.z + Single(start.y * plane.y)) + alongX) - distance) / slope);
            // The line begins behind this plane: here it can only go out, not in
            if (!(startsAt > Real(kOnSurface)))
            {
                ++behind;
                if (crosses > zero && crosses < leaves)
                    leaves = crosses;
            }
            else if (crosses > enters)
            {
                place = {Single(way.x * crosses + start.x), Single(way.y * crosses + start.y), Single(way.z * crosses + start.z)};
                enters = crosses;
                entered = planeAt;
            }
            else if (!(crosses > zero))
            {
                entered = 0;  // it goes away from this one
                break;
            }
        }
        if (behind == count)
        {
            isInside = true;
            hits = false;
            return;
        }
        if (entered == 0 || enters > one || !(enters < Real(result + 24)) || leaves < enters)
            return;
        hits = true;
        WriteVector(result, place);
        Copy(result + 12, entered, 12);
        StoreFloat(result + 24, enters);
        Store32(result + 28, part);
        Store32(result + 32, which);
        Store16(result + 36, Load16(Load32(kGameGlobalsTag) + kWaterMaterial));
        Copy(result + 52, kZeroVector, 12);
        const double flow = Single(Single(Real(water + 16) * Real(kAngle)) * Real(kWaterSpeedMost) + Real(kWaterSpeedLeast));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(result + 40 + axis, Single(Real(water + 4 + axis) * flow));
    };

    for (uint32_t part = 0; part < 32 && !isInside; ++part)
    {
        if ((Load32(kActiveParts) >> part & 1) == 0)
            continue;
        const uint32_t design = Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + 28);
        if (design == kNone)
            continue;
        // {.., +28 .., +32 a tree for searching, .., +56 the waters}
        const uint32_t waters = Load32(((design << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4);
        if (waters == 0 || Load32(waters + 28) == 0)
            continue;

        // The physics finds those that are near the line
        const Vector start = ReadVector(startAt), way = ReadVector(wayAt);
        WriteVector(begin, start);
        StoreFloat(begin + 12, zero);
        WriteVector(end, {Single(start.x + way.x), Single(way.y + start.y), Single(way.z + start.z)});
        StoreFloat(end + 12, zero);
        Store32(found, found + 12);
        Store32(found + 4, 0);
        Store32(found + 8, kNotAllocated | kMostFound);
        ctx.f1.f64 = zero;
        Call(ctx, base, sub_8267B930, search, Load32(waters + 32), begin, end, 0u, found);
        const uint32_t list = Load32(found);
        const int32_t count = int32_t(Load32(found + 4));
        for (int32_t i = 0; i < count && !isInside; ++i)
        {
            const uint32_t which = Load32(list + uint32_t(i) * 4);
            TestWater(part, which, which * kWaterSize + Load32(waters + 56));
        }
        // If there wasn't enough room, the list got its own memory
        if (const uint32_t room = Load32(found + 8); (room & kNotAllocated) == 0)
            ReleaseMemory(ctx, base, found, room << 2, kForLists);
    }
    return hits ? 1 : 0;
})

// Begins to read a piece of a map: first finds out in which file it is.
//   In:  r3 the reader (see map_reader_begin); r4 an object that knows the files; r5 the request {the memory for it (address, size), +8 which piece
//        (64 bits), +16 where in the piece, +20 how many bytes}; r6 the state of the request
//   Out: r3 = 1 if it has begun, else 0
// (name unconfirmed)
H3_REPLACE_INT(82101960, map_reader_begin_piece, {
    const uint32_t reader = ctx.r3.u32, files = ctx.r4.u32, request = ctx.r5.u32, state = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t place = frame.Address(0);  // {file, +4 where in it}
    const h3::native::Whole piece{Load64(request + 8)};
    if (!True(CallMethod(ctx, base, files, 0, piece, place)))
        return 0;
    const h3::native::Whole memory{Load64(request)};
    return Call(ctx, base, map_reader_begin, reader, Load32(place), Load32(request + 16) + Load32(place + 4), Load32(request + 20), memory,
        state);
})

// Begins to read from one of the map files. The game goes on meanwhile; the system notes in the state when it is done.
//   In:  r3 the reader {.., +8 for each file {handle, +4 how often it was read, ..} (12 bytes), .., +392 how many reads are running, +396 .., +404
//        the last file and +408 the last place}; r4 which file; r5 where in it; r6 how many bytes; r7 the memory {address, size} (64 bits); r8 the
//        state of the request {status, +4 how many bytes, +8 where, .., +20 how many are wanted, +24 2: runs, 0: failed}
//   Out: r3 = 1 if it has begun, else 0
// (name unconfirmed)
H3_REPLACE_INT(82101AF8, map_reader_begin, {
    constexpr uint32_t kSector = 4096, kIsPending = 997, kRuns = 2, kFailed = 0;
    const uint32_t reader = ctx.r3.u32, which = ctx.r4.u32, wanted = ctx.r6.u32, state = ctx.r8.u32, file = reader + which * 12 + 8;
    const uint32_t address = uint32_t(ctx.r7.u64 >> 32), room = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    // Fill in the request: from where, and how much
    Store32(state + 8, ctx.r5.u32);
    Store32(state + 12, 0);
    Store32(state + 16, 0);
    Store32(state + 20, wanted);
    // The disc and the hard disk can only read whole sectors
    const uint32_t whole = (wanted + kSector - 1) & ~(kSector - 1);
    const uint32_t isDone = Call(ctx, base, file_read, Load32(file), address, std::min(whole, room), frame.Address(0), state);
    const uint32_t error = Call(ctx, base, get_last_error_thunk);
    const bool runs = isDone != 0 || error == kIsPending;
    // Count it, for the file and for all
    if (runs)
    {
        Store32(reader + 392, Load32(reader + 392) + 1);
        Store32(file + 4, Load32(file + 4) + 1);
        const int32_t mode = int32_t(Load32(reader + 396));
        // (What the numbers of +396 mean isn't known)
        if (mode < 3)
        {
            Store32(reader + 404, which);
            Store32(reader + 408, Load32(state + 8));
            if (mode < 1)
                Store32(reader + 396, 1);
        }
    }
    atomics::Barrier();
    atomics::Exchange(base, state + 24, runs ? kRuns : kFailed);
    return runs ? 1 : 0;
})

// Reads from a file, as a function of the system library: either waits until it is done, or begins and notes the end in a request's state.
//   In:  r3 the file's handle; r4 the memory; r5 how many bytes; r6 where to put how many were read, or 0; r7 the state of the request, or 0 to wait
//   Out: r3 = 1 if it is done, else 0; the reason can be asked for with get_last_error
// (Windows: ReadFile)
H3_REPLACE_INT(82101C28, file_read, {
    constexpr uint32_t kFileFunctions = 0x827207CC, kRead = 16;
    const uint32_t file = ctx.r3.u32, memory = ctx.r4.u32, size = ctx.r5.u32, countAt = ctx.r6.u32, state = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const auto SetCount = [&](uint32_t count) {
        if (countAt != 0)
            Store32(countAt, count);
    };
    const auto Failed = [&](uint32_t status) {
        Call(ctx, base, set_last_error_from_status, status);
        return 0u;
    };
    const auto Read = [&](uint32_t event, uint32_t context, uint32_t stateAt, uint32_t placeAt) {
        return CallIndirect(ctx, base, Load32(Load32(kFileFunctions) + kRead), file, event, 0u, context, stateAt, memory, size, placeAt);
    };
    // Nothing was read yet
    SetCount(0);
    // Doesn't wait: the state says where in the file, and which event tells the end
    if (state != 0)
    {
        const uint32_t event = Load32(state + 16), place = frame.Address(8);
        Store32(state, kPending);
        Store32(place + 4, Load32(state + 8));
        Store32(place, Load32(state + 12));
        const uint32_t status = Read(event, (event & 1) != 0 ? 0 : state, state, place);
        // Done at once
        if (int32_t(status) >= 0 && status != kPending)
        {
            SetCount(Load32(state + 4));
            return 1;
        }
        if (status == kEndOfFile)
            SetCount(0);
        return Failed(status);
    }

    // Waits: begins to read, and if that goes on, waits for the file
    const uint32_t ownState = frame.Address(0);  // {status, +4 how many bytes}
    uint32_t status = Read(0, 0, ownState, 0);
    if (status == kPending)
    {
        status = Call(ctx, base, __imp__NtWaitForSingleObjectEx, file, 1u, 0u, 0u);
        if (int32_t(status) >= 0)
            status = Load32(ownState);
    }
    if (int32_t(status) >= 0)
    {
        Store32(countAt, Load32(ownState + 4));
        return 1;
    }
    // At the end there is just nothing more to read; that is no failure
    if (status == kEndOfFile)
    {
        Store32(countAt, 0);
        return 1;
    }
    constexpr uint32_t kSeverity = 0xC0000000, kWarning = 0x80000000;
    // Even after a warning something can have been read
    if ((status & kSeverity) == kWarning)
        Store32(countAt, Load32(ownState + 4));
    return Failed(status);
})

// Makes sound and dust when an animation says that a foot touches the ground.
//   In:  r3 the character {.., +120 its speed (three numbers), .., +336 (short) where its animations are, .., +1171 (byte)}; r4 the event {.., +4
//        kind, 0 for simple ones, +8 (short) which: 2 left foot, 3 right foot, 9 and 10 the whole body}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82101E28, character_step_event, {
    enum : uint32_t { kLeftFoot = 2, kRightFoot = 3, kBody1 = 9, kBody2 = 10 };
    constexpr uint32_t kFast = 0x82000A10;  // 2.25: 1.5 * 1.5
    const uint32_t character = ctx.r3.u32, event = ctx.r4.u32, data = Data(ctx, character);
    // Another kind of event, or an object without animations
    if (Load32(event + 4) != 0 || Load16(data + 336) == 0xFFFF)
        return character;
    ppc::FlushModeOff flushModeOff(ctx);
    const double x = Real(data + 120), y = Real(data + 124), z = Real(data + 128);
    const uint32_t isFast = Single(z * z + Single(x * x + Single(y * y))) > Real(kFast) ? 1 : 0;
    // (What this byte is for isn't known)
    Store8(data + 1171, 127);
    const auto Touch = [&](uint32_t what, uint32_t foot) {
        ctx.f1.f64 = Real(kOne);
        return Call(ctx, base, biped_foot_touches_ground, character, what, foot);
    };
    // What touches the ground? 0 is slow, 1 is fast, 3 and 7 are the whole body
    switch (Load16(event + 8))
    {
    case kLeftFoot:
        return Touch(isFast, 0);
    case kRightFoot:
        return Touch(isFast, 1);
    case kBody1:
        return Touch(3, 2);
    case kBody2:
        return Touch(7, 2);
    default:
        return character;
    }
})
