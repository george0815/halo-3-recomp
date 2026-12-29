// Several functions that have to do with time or with small tables: how far loading has come, values that scripts change
// slowly, flashes that fade out, a script's thread that goes on.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;

    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealTen = 0x82022850;  // 10.0
    constexpr uint32_t kRealOneAndHalf = 0x82026484;  // 1.5
    constexpr uint32_t kRealRadiusSquared = 0x82000A10;  // 2.25
    constexpr uint32_t kRealQuantizeScale = 0x82000A80;  // 65535.0
    constexpr uint32_t kVectorForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kVectorUpAxis = 0x8203AAD8;  // (0, 1, 0): left
    constexpr uint32_t kVectorDown = 0x8203AB18;  // (0, 0, -1): down
    constexpr uint32_t kFetchedPlane = 0x827E8C48;  // the plane that was fetched last
}

// Gives how far loading a level has come, 0 to 1.
//   In:  r3 where to put it, or 0
//   Out: r3 = 1, or 0 when nothing is loaded
// (name unconfirmed)
H3_REPLACE_INT(821F5280, loading_progress_get, {
    const uint32_t progress = ctx.r3.u32;
    constexpr int32_t kNothing = 0, kUnpacks = 15;  // steps of loading
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t step = int32_t(Load32(kLevelCopying + 12320));
    const uint32_t isLoading = step == kNothing ? Load8(kLevelCopying + 12876) != 0 : 1;
    // Only the last step takes long. While it runs the unpacker counts; then it is done
    double value = Real(kZero);
    if (step >= kUnpacks)
    {
        value = Real(kOne);
        if (Load8(kLevelUnpacker + 21) != 0)
        {
            const uint32_t done = Load32(kLevelUnpacker + 8), all = Load32(kLevelCopying + 12308);
            value = ClampToUnit(Single(Single(double(done)) / Single(double(all))));
            // The original leaves both numbers on the stack; so do we
            Store64(ctx.r1.u32 - 16, done);
            Store64(ctx.r1.u32 - 8, all);
        }
    }
    if (progress != 0)
        StoreFloat(progress, value);
    return isLoading;
})

// Gives a number of an object (for its looks) that a script changes slowly from one value to another.
//   In:  r3 object; r4 name; r5 where to put the number; r6 where to put its place in the table
//   Out: r3 = 1, or 0 when there is none; the place is NONE then
// (name unconfirmed)
H3_REPLACE_INT(8232FF10, fade_value_get, {
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, number = ctx.r5.u32, place = ctx.r6.u32;
    constexpr uint32_t kChanges = 32, kChangeBytes = 20;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(place, kNone);
    if (object == kNone)
        return 0;
    // The table: 32 times {name, from, to, when it began, ticks that it takes}, then the object of each
    const uint32_t table = TlsSlot(ctx, tls::kObjectScripting), objects = table + kChanges * kChangeBytes;
    for (uint32_t i = 0; i < kChanges; i++)
    {
        const uint32_t change = table + i * kChangeBytes;
        if (Load32(objects + i * 4) != object || Load32(change) != name)
            continue;
        const int32_t passed = int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - Load32(change + 12)), ticks = int32_t(Load32(change + 16));
        const double from = Real(change + 4), to = Real(change + 8);
        Store32(place, i);
        if (passed >= ticks || ticks == 0)
            StoreFloat(number, to);
        else
        {
            // What part of the time is over? Just as far it is between both values
            const double part = Single(ToReal(uint32_t(passed)) / ToReal(uint32_t(ticks)));
            StoreFloat(number, Single(part * Single(to - from) + from));
            // The original leaves both times on the stack; so do we
            Store64(ctx.r1.u32 - 32, uint64_t(int64_t(passed)));
            Store64(ctx.r1.u32 - 24, uint64_t(int64_t(ticks)));
        }
        return 1;
    }
    return 0;
})

namespace
{
    // a1 * a2 + b1 * b2 + c1 * c2. Only the first product is rounded alone, as in the original
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }

    bool AreSame(uint32_t one, uint32_t two, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; i++)
        {
            if (Load8(one + i) != Load8(two + i))
                return false;
        }
        return true;
    }
}

// Finds an earlier hit of the same kind near this one, so that both can be handled together; or notes a new one.
//   In:  r3 table {8 times 52 bytes {+0 kind, +4 to +16 what else must be the same, +24 position, +40 the parts that it has hit, +48 how
//          many}, +416 how many}; r4 hit {+0 kind, +8 to +19 and +136 what must be the same, +32 the part, +36 position}
//   Out: r3 = its place, or NONE when the table is full
// (name unconfirmed)
H3_REPLACE_INT(8233DEA8, keyed_record_find_or_add, {
    const uint32_t table = ctx.r3.u32, hit = ctx.r4.u32;
    constexpr uint32_t kHits = 8, kHitBytes = 52;
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t before = int32_t(Load32(table + 416));
    for (int32_t i = 0; i < int32_t(Load32(table + 416)); i++)
    {
        const uint32_t earlier = table + uint32_t(i) * kHitBytes;
        if (Load32(earlier) != Load32(hit) || !AreSame(earlier + 4, hit + 8, 12) || Load8(earlier + 16) != Load8(hit + 136))
            continue;
        // Is it less than 1.5 away? Compare the squares: that saves a square root
        const double dx = Single(Real(earlier + 24) - Real(hit + 36)), dy = Single(Real(earlier + 28) - Real(hit + 40));
        const double dz = Single(Real(earlier + 32) - Real(hit + 44));
        if (!(Sum(dz, dz, dx, dx, dy, dy) < Real(kRealRadiusSquared)))
            continue;
        // And did it hit the same part?
        for (uint32_t n = 0; int32_t(n) < int32_t(Load32(earlier + 48)); n++)
        {
            if (Load16(earlier + 40 + n * 2) == Load16(hit + 32))
                return uint32_t(i);
        }
    }
    // New: is there room for it?
    if (before >= int32_t(kHits))
        return kNone;
    Store32(table + 416, uint32_t(before) + 1);
    Store32(table + uint32_t(before) * kHitBytes + 20, 0);
    return uint32_t(before);
})

// Makes a point smaller, to send or save it: instead of three reals, how far it is in a box, 0 to 65535 each.
//   In:  r3 where to put it (three times 16 bits); r4 box {smallest and largest x, y, z}; r5 point
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82335F20, point_quantize_in_box, {
    const uint32_t out = ctx.r3.u32, box = ctx.r4.u32, point = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    double sizes[3];
    for (uint32_t i = 0; i < 3; i++)
        sizes[i] = Single(Real(box + i * 8 + 4) - Real(box + i * 8));
    Store16(out + 4, 0);
    Store16(out + 2, 0);
    Store16(out, 0);
    // Where in the box is the point, from 0 at one side to 1 at the other? A box that is flat in a direction gives 0
    for (uint32_t i = 0; i < 3; i++)
    {
        if (!(sizes[i] > Real(kZero)))
            continue;
        const double inside = Single(Single(Real(kOne) / sizes[i]) * Single(Real(point + i * 4) - Real(box + i * 8)));
        const int64_t whole = ppc::Fctidz(Single(ClampToUnit(inside) * Real(kRealQuantizeScale)));
        Store16(out + i * 2, uint32_t(whole));
        // The original leaves the number on the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(whole));
    }
    return out;
})

// Lets two values (a flash on a shield, for example) fade out. Each first stays for a while and then goes down.
//   In:  r3 definition {+48 how long the first stays, +52 how long it takes to fade, +56 and +60 the same for the second, in seconds}, or 0;
//        r4 1 end the first now; r5 and r6 the values; r7 counter in ticks (1 byte), -1 when it is over
//   Out: r3 = 1, or 0 when it is over
// (name unconfirmed)
H3_REPLACE_INT(82338E98, decay_counters_step, {
    const uint32_t definition = ctx.r3.u32, endFirst = ctx.r4.u32, first = ctx.r5.u32, second = ctx.r6.u32, counter = ctx.r7.u32;
    constexpr int32_t kOver = -1, kMostTicks = 127;
    ppc::FlushModeOff flushModeOff(ctx);
    if (Byte(counter) == kOver)
        return 0;
    // Without a definition the first begins to fade at once and the second after 2 seconds; each takes 2 seconds
    const double two = Real(kRealTwo);
    double firstStays = Real(kZero), firstFades = two, secondStays = two, secondFades = two;
    if (definition != 0)
    {
        firstStays = Real(definition + 48);
        firstFades = Real(definition + 52);
        secondStays = Real(definition + 56);
        secondFades = Real(definition + 60);
    }
    // One more tick. It stops at 127, because it is only a byte
    Store8(counter, uint32_t(std::min(Byte(counter) + 1, kMostTicks)));
    const auto Fade = [&](uint32_t value, double stays, double fades) {
        if (!(Real(value) > Real(kZero)))
            return;
        // Does it still stay? Seconds times ticks per second, plus a half to round to the nearest
        const uint32_t perSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4),
                       ticks = ToWhole(Single(ToReal(perSecond) * stays + Real(kHalf)));
        // The original leaves both numbers on the stack; so do we
        Store64(ctx.r1.u32 - 16, uint64_t(ticks) << 32 | perSecond);
        if (Byte(counter) < int32_t(ticks))
            return;
        // So much less in each tick, but never below 0
        double left = Real(kZero);
        if (fades > Real(kAlmostNothing))
        {
            left = Single(Real(value) - Single(Real(kOne) / Single(ToReal(perSecond) * fades)));
            if (left < Real(kZero))
                left = Real(kZero);
        }
        StoreFloat(value, left);
    };
    Fade(first, firstStays, firstFades);
    Fade(second, secondStays, secondFades);
    if (True(endFirst))
        StoreFloat(first, Real(kZero));
    // It is over when both are 0
    if ((True(endFirst) || Real(first) == Real(kZero)) && Real(second) == Real(kZero))
        Store8(counter, kOver);
    return 1;
})

// Sets the numbers that some particle systems are drawn with back to the usual ones: three directions, a place, and sizes.
//   In:  r3 the settings of the particle system {+64 its size}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8223BC40, particle_draw_globals_reset, {
    const uint32_t settings = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t camera = kParticleCamera;
    StoreFloat(camera, Real(kOne));
    // Down, the two other directions, and the place 0, 0, 0
    constexpr uint32_t kVectors[] = {kVectorDown, kVectorUpAxis, kVectorForward, kZeroVector};
    for (uint32_t i = 0; i < 4; i++)
        Copy(camera + 4 + i * 12, kVectors[i], 12);
    // One and a half times as large as the system, unless it is larger already
    double size = Single(Real(settings + 64) * Real(kRealOneAndHalf));
    if (Real(camera + 56) > size)
        size = Real(camera + 56);
    StoreFloat(camera + 52, Real(kRealTen));
    StoreFloat(camera + 56, size);
    StoreFloat(camera + 60, size);
    return settings;
})

namespace
{
    // A thread of a script has a stack of its own. This is the call that it is in now {+36 what it calls, +50 the call before it}
    uint32_t TopCall(uint32_t thread)
    {
        return thread + SignedShort(thread + 16);
    }
    // Takes that call off the stack
    void EndCall(uint32_t thread)
    {
        Store16(thread + 16, Load16(TopCall(thread) + 50));
    }

    // Is a call one of the function "sleep until"? Among the script functions it has number 21
    bool IsSleepUntil(uint32_t call)
    {
        constexpr uint32_t kSleepUntil = 21, kNodeBytes = 24;
        const uint32_t node = Load32(call + 36);
        return node != kNone && Load16(Element(Load32(kScriptNodes), node, kNodeBytes) + 2) == kSleepUntil;
    }
}

// Lets a thread of a script that is waiting go on, by a script's order: what it waited for counts as done.
//   In:  r3 thread {+8 until which tick it waits, -1 or -3 when it doesn't, +12 the same from before the order to sleep, +16 its topmost call,
//          +29 flags: 2 sleeps because of an order, 32 was woken}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8224D940, script_thread_wake, {
    const uint32_t threadId = ctx.r3.u32;
    constexpr uint32_t kThreadBytes = 1316, kSleepsByOrder = 2, kWasWoken = 32;
    const uint32_t thread = TlsElement(ctx, tls::kScriptThreads, threadId, kThreadBytes);
    const int32_t waitsUntil = int32_t(Load32(thread + 8));
    if (waitsUntil == -1 || waitsUntil == -3)
        return threadId;
    Store32(thread + 8, 0);
    if ((Load8(thread + 29) & kSleepsByOrder) != 0)
    {
        // It was asleep because of an order from outside: back to what it did before
        Store32(thread + 8, Load32(thread + 12));
        Store8(thread + 29, (Load8(thread + 29) & ~kSleepsByOrder) | kWasWoken);
        return threadId;
    }
    // Is it in "sleep until"? That is over then. Or it is in the condition of one: end both
    const uint32_t call = TopCall(thread);
    if (IsSleepUntil(call))
        EndCall(thread);
    else if (Short(call + 50) != -1 && IsSleepUntil(thread + SignedShort(call + 50)))
    {
        EndCall(thread);
        EndCall(thread);
        Store8(thread + 29, Load8(thread + 29) & ~1u);
    }
    Store8(thread + 29, Load8(thread + 29) | kWasWoken);
    return call;
})

// Collects everything about a surface of the level: for when something has hit it.
//   In:  r3 where to put it {tag, map of surfaces, which part, which piece, which surface, surface, plane, material}; r4 which part of the
//          level; r5 which movable piece, or NONE; r6 which surface
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8222D9D0, surface_reference_build, {
    const uint32_t out = ctx.r3.u32, part = ctx.r4.u32, piece = ctx.r5.u32, surface = ctx.r6.u32;
    constexpr uint32_t kPartBytes = 108, kPieceBytes = 184, kSurfaceBytes = 12, kPlaneBytes = 16, kOtherSide = 0x8000;
    ppc::FlushModeOff flushModeOff(ctx);
    Store32(out, TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartBytes + 12)));
    // Each thread has a table of its own (256 bytes). Pieces that are there several times have their own map of surfaces
    const uint32_t table = kStructureTable + TlsSlot(ctx, tls::kThreadIndex) * 256;
    const uint32_t map = piece != kNone ? Load32(table + 68 + part * 12) + piece * kPieceBytes + 20 : Load32(table + part * 4);
    Store32(out + 4, map);
    Store32(out + 8, part);
    Store32(out + 12, piece);
    Store32(out + 16, surface);
    const uint32_t entry = Load32(map + 64) + surface * kSurfaceBytes;
    Store32(out + 20, entry);
    // Two surfaces can share a plane, one for each side; the highest bit says that it is the other side: turn it round
    const uint32_t number = Load16(entry), plane = Load32(map + 16) + (number & ~kOtherSide) * kPlaneBytes;
    if ((number & kOtherSide) != 0)
    {
        for (uint32_t i = 0; i < kPlaneBytes; i += 4)
            StoreFloat(kFetchedPlane + i, -Real(plane + i));
    }
    else
        Copy(kFetchedPlane, plane, kPlaneBytes);
    Copy(out + 24, kFetchedPlane, kPlaneBytes);
    Store32(out + 40, Load16(Load32(out + 20) + 2));
    return out;
})
