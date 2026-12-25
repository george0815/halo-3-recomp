// Several functions around what is seen on the screen: where a point is on it, colors, orders to the graphics chip; and
// some for the menus, for controllers and for network games.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <optional>

PPC_EXTERN_FUNC(sub_82081358);  // sin
PPC_EXTERN_FUNC(sub_82081428);  // cos
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820ADE58);  // matrix4x3_transform_point
PPC_EXTERN_FUNC(sub_820BB2A8);  // vector3d_angle_between_any: angle between vectors
PPC_EXTERN_FUNC(sub_820E0E18);  // zone_contains_object
PPC_EXTERN_FUNC(sub_82117F70);  // scenario_zone_set_fully_loaded
PPC_EXTERN_FUNC(sub_82117FF8);  // zone_set_state_needs_switch
PPC_EXTERN_FUNC(sub_823C9F90);  // bit_vector16_first_set: the first peer of a session
PPC_EXTERN_FUNC(sub_823C9FE0);  // bit_vector16_next_set: and the next
PPC_EXTERN_FUNC(sub_824825A8);
PPC_EXTERN_FUNC(sub_82489A40);  // widget_get_controller

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::cseries::PushFrame;
    using h3::native::cseries::StoreOverlay;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }

    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kCamera = 0x828C46DC;  // what is drawn now: the camera (+332 where, +344 forward, +356 up), and for whom

    uint64_t Bits(double value)
    {
        uint64_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    void CopyVector(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // Copies a result from a GuestFrame buffer to where the caller wants it. It is read from the game's memory itself:
    // the overlay would answer with the registers that we have noted as saved at the same addresses
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// Gives a direction between two others, as if one were turned towards the other.
//   In:  r3 and r4 directions, 1 long; r6 where to put it; f1 how far, 0 the first to 1 the second
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8219CCA8, vector3d_slerp, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t near = ctx.r3.u32, far = ctx.r4.u32, out = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 144);
    double part = ctx.f1.f64;
    Store64(memory, ctx.r1.u32 - 48, Bits(ctx.f31.f64));
    Call(ctx, base, sub_820BB2A8, near, far);
    // Begin with the nearer one: that is more exact
    if (part > Real(kHalf))
    {
        part = Single(Real(kOne) - part);
        uint32_t other = near;
        near = far;
        far = other;
    }
    // How far to turn?
    double angle = Single(ctx.f1.f64 * part);
    GuestFrame buffer(ctx, base, 32);
    uint32_t axis = buffer.Address(0), turned = buffer.Address(16);
    double x = Real(near), y = Real(near + 4), z = Real(near + 8), bx = Real(far), by = Real(far + 4), bz = Real(far + 8);
    // The cross product gives the axis: at right angles to both
    h3::GuestRef<float>(axis) = float(Single(bz * y - Single(by * z)));
    h3::GuestRef<float>(axis + 4) = float(Single(bx * z - Single(x * bz)));
    h3::GuestRef<float>(axis + 8) = float(Single(x * by - Single(bx * y)));
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(turned + i) = Load32(near + i);
    CopyVector(memory, out, near);
    Call(ctx, base, sub_8209B308, axis);
    // Both directions are the same: nothing to turn
    if (ctx.f1.f64 == 0.0)
        return frame + 80;
    ctx.f1.f64 = angle;
    // Cosine and sine of the angle
    Call(ctx, base, sub_82081428);
    double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, sub_82081358);
    ctx.f1.f64 = Single(ctx.f1.f64);
    ctx.f2.f64 = cosine;
    Call(ctx, base, sub_8209B278, turned, axis);
    CopyOut(memory, out, turned);
    return out;
})

// Sets the color for drawing: red, green, blue and how solid, each 0 to 1.
//   In:  r3 state {+44 color}; r4 color
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82191810, render_set_color, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, copy = ctx.r1.u32 - 16;
    bool inside = true;
    for (uint32_t i = 0; i < 16; i += 4)
    {
        double value = Real(ctx.r4.u32 + i);
        if (std::isnan(value))
            return std::nullopt;
        // Are all of them between 0 and 1 already?
        inside = inside && value >= 0.0 && value <= 1.0;
    }
    for (uint32_t i = 0; i < 16; i += 4)
    {
        double value = Real(ctx.r4.u32 + i);
        uint32_t bits = Load32(ctx.r4.u32 + i);
        if (!inside && !(value > 0.0))
            // If not: too small becomes 0, too large 1
            bits = Load32(kZero);
        else if (!inside && value >= 1.0)
            bits = Load32(kOne);
        memory.Store32(copy + i, bits);
    }
    for (uint32_t i = 0; i < 16; i += 4)
        memory.Store32(state + 44 + i, memory.Load32(copy + i));
    return state;
})

// Orders the graphics chip to write what it has in its cache to memory, and to wait until that is done. It does so by
// adding commands to a list that the chip reads.
//   In:  r3 device; r4 where in the list; r5 flags: 1 leave out the first command, 2 begin, 4 wait, upper byte what
//        to write; r6 and r7 which part of memory
//   Out: r3 = where in the list now
// (name unconfirmed)
H3_REPLACE_STORES(82192DC0, d3d_write_cache_flush, {
    StoreOverlay memory(stores);
    uint32_t device = ctx.r3.u32, cursor = ctx.r4.u32, flags = ctx.r5.u32, kind = flags >> 24 & 0x3F;
    // Add some words to the list
    auto put = [&](std::initializer_list<uint32_t> words) {
        for (uint32_t word : words)
            memory.Store32(cursor += 4, word);
    };
    // The fence's physical address.
    // The chip writes a number to memory when it is done. It uses other addresses than the processor
    uint32_t fence = Load32(device + 10900);
    fence = ((((fence >> 20) + 512) & 0x1000) + (fence & 0x1FFFFFFF)) | 2;
    Store64(memory, ctx.r1.u32 - 16, ctx.r30.u64);
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    // Neither is both
    if ((flags & 6) == 0)
        flags |= 6;
    if ((flags & 2) != 0)
    {
        // "put" writes commands for the graphics chip into its list, one word after another. The numbers are the
        // chip's own commands
        memory.Store8(device + 10943, uint8_t(memory.Load8(device + 10943) | 8));
        if ((flags & 1) == 0)
            put({1480, 0x20000});
        put({0x1057C, ctx.r6.u32, ctx.r7.u32});
        if (kind == 0)
            kind = 4;
        uint32_t predicate = Load32(device + 12708);
        put({1400, kind, predicate | 0xC0043C00, 19, fence, kind, kNone, 256});
        put({predicate | 0xC0005400, kind, 1118, kind});
    }
    if ((flags & 4) != 0)
    {
        memory.Store8(device + 10943, uint8_t(memory.Load8(device + 10943) & 0xF7));
        // Wait until the number is there
        put({0xC0043C01, 19, fence, 0, kNone, 256, 1404, 0x0BADF00D});
    }
    return cursor;
})

// Works out where on the screen a point is seen.
//   In:  r3 camera; r4 projection: a matrix that makes far things small; r5 rectangle on the screen, or 0 for the
//        camera's; r6 point as seen from the camera; r7 where to put x and y
//   Out: r3 = 1 when it is on the screen, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8218B848, camera_project_point, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t projection = ctx.r4.u32, rectangle = ctx.r5.u32 != 0 ? ctx.r5.u32 : ctx.r3.u32 + 84;
    uint32_t point = ctx.r6.u32, out = ctx.r7.u32, scratch = ctx.r1.u32 - 32;
    double depth = Real(point + 8), least = Real(kMinusOne), most = Real(kOne), half = Real(kHalf);
    Store64(memory, ctx.r1.u32 - 8, ctx.r31.u64);
    memory.StoreFloat(scratch, float(depth));
    // It is behind the camera. In front the depth is below 0
    if (!std::isfinite(depth) || !(depth < Real(kZero)))
    {
        memory.Store32(out, Load32(kZero));
        memory.Store32(out + 4, Load32(kZero));
        return 0;
    }
    // The part of the screen, for example a half in split screen
    int32_t top = Short(rectangle), left = Short(rectangle + 2);
    int32_t height = Short(rectangle + 4) - top, width = Short(rectangle + 6) - left;
    double over = Single(least / depth);
    // Dividing by the depth makes far things small
    double x = Single(Real(projection + 120) * Real(point) + Single(Real(projection + 152) * depth));
    double y = Single(Real(projection + 140) * Real(point + 4) + Single(Real(projection + 156) * depth));
    x = Single(x * over);
    y = -Single(y * over);
    // The original leaves its numbers on the stack; so do we
    Store64(memory, scratch, uint64_t(int64_t(width)));
    Store64(memory, scratch + 8, uint64_t(int64_t(top)));
    // From -1 to 1 to pixels
    memory.StoreFloat(out, float(Single(Single(Single(x + most) * half) * double(width) + double(left))));
    memory.StoreFloat(out + 4, float(Single(Single(Single(y + most) * half) * double(height) + double(top))));
    return !(x < least) && !(x > most) && !(y < least) && !(y > most) ? 1u : 0u;
})

// Finds out whether a player is in a place where another part of the level has to be loaded.
//   In:  r3 player's unit; r4 where to put the place where loading begins; r5 where to put the place where the old
//        part is thrown out
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_STORES(821DC448, scenario_find_zone_switch, {
    StoreOverlay memory(stores);
    uint32_t object = ctx.r3.u32, beginOut = ctx.r4.u32, commitOut = ctx.r5.u32, begin = kNone, commit = kNone;
    uint32_t scenario = Load32(kScenario), current = Load32(0x8274B79C);  // which set of the level's parts is loaded
    PushFrame(memory, ctx, 20, 224);
    if (object == kNone)
        return 0;
    GuestFrame buffer(ctx, base, 48);
    uint32_t zones = buffer.Address(0);
    // What is loaded now
    const uint32_t state[] = {1, current, Load32(0x828A1ED4), Load32(0x828A1ECC), Load32(0x828A1ED0), Load32(0x828A1ED8),
        Load32(0x828A1EDC)};
    for (uint32_t i = 0; i < 7; i++)
        h3::GuestRef<uint32_t>(zones + i * 4) = state[i];
    // Is the unit in this trigger volume?
    auto holds = [&](int32_t volume) { return (Call(ctx, base, sub_820E0E18, volume, object) & 0xFF) != 0; };
    for (int32_t i = 0; i < int32_t(Load32(scenario + 632)) && i < 350; i++)
    {
        // Scripts can turn them off: one bit for each. >> 5 picks the word (32 bits in each), & 31 the bit
        if ((Load32(objects::TlsSlot(ctx, 124) + uint32_t((i >> 5) + 41) * 4) >> (i & 31) & 1) != 0)
            continue;
        uint32_t entry = Load32(scenario + 636) + uint32_t(i) * 8;
        int32_t volume = Short(entry + 4), commitZone = Short(entry + 6), beginZone = Short(entry + 2);
        if (volume == -1)
            continue;
        if (commitZone != -1)
        {
            // It is loaded already
            bool there = uint32_t(commitZone) == current && (Call(ctx, base, sub_82117F70, commitZone) & 0xFF) != 0;
            if (!there && holds(volume))
            {
                commit = uint32_t(i);
                continue;
            }
        }
        // Not that one. May loading begin here, and is the unit in this place?
        if (beginZone != -1 && (Call(ctx, base, sub_82117FF8, zones, beginZone) & 0xFF) != 0 && holds(volume))
            begin = uint32_t(i);
    }
    // Neither of the two: nothing to do
    if (commit == kNone && begin == kNone)
        return 0;
    memory.Store32(beginOut, begin);
    memory.Store32(commitOut, commit);
    return 1;
})

// Gives who is in a network game: consoles and players. Those who are about to leave don't count.
//   In:  r3 session; r5 to r10 and more on the stack: where to put host, number of the state, how many consoles,
//        which ones, their records, how many players, which ones, their records; each can be 0
//   Out: r3 = 1, or 0 when there is no such session now
// (name unconfirmed)
H3_REPLACE_STORES(823B3608, session_get_membership, {
    StoreOverlay memory(stores);
    uint32_t session = ctx.r3.u32, state = Load32(session + 0x679F8), membership = session + 32, sp = ctx.r1.u32;
    uint32_t hostOut = ctx.r5.u32, baseOut = ctx.r7.u32, peersOut = ctx.r10.u32, playersOut = Load32(sp + 100);
    const uint32_t outs[] = {ctx.r8.u32, ctx.r9.u32, Load32(sp + 84), Load32(sp + 92)};
    PushFrame(memory, ctx, 24, 160);
    // Not connected
    if (state < 4 || state >= 10)
        return 0;
    auto put = [&](uint32_t to, uint32_t value) {
        if (to != 0)
            memory.Store32(to, value);
    };
    put(hostOut, Load32(membership + 19060));
    put(baseOut, Load32(membership + 12));
    put(peersOut, membership + 40);
    put(playersOut, membership + 4528);
    if ((outs[0] | outs[1] | outs[2] | outs[3]) == 0)
        return 1;
    // Begin with all, and take away who leaves
    uint32_t peers = Load32(membership + 32), peerMask = Load32(membership + 36);
    uint32_t players = Load32(membership + 4520), playerMask = Load32(membership + 4524);
    uint32_t peer = Call(ctx, base, sub_823C9F90, membership);
    for (uint32_t steps = 0; peer != kNone; steps++)
    {
        if (steps > 1024)
            return std::nullopt;
        uint32_t entry = membership + peer * 280, peerState = Load32(entry + 76);
        // This one leaves: take away their players, too. There are four at most on one console
        if (peerState != 8 && peerState != 1 && peer != Load32(membership + 19060))
        {
            // One console less, and its bit off
            peers--;
            peerMask &= ~objects::ShiftBit(peer);
            for (uint32_t i = 300; i < 316; i += 4)
                if (uint32_t player = Load32(entry + i); player != kNone)
                {
                    players--;
                    playerMask &= ~objects::ShiftBit(player);
                }
        }
        peer = Call(ctx, base, sub_823C9FE0, membership, peer);
    }
    // Give out all four: how many consoles and which, how many players and which
    put(outs[0], peers);
    put(outs[1], peerMask);
    put(outs[2], players);
    put(outs[3], playerMask);
    return 1;
})

// Gives which of the four controllers have a user who is signed in and can play.
//   In:  r3 where to put it, one bit each
//   Out: r3 = 1 when there is any, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820928B0, controllers_get_active_mask, {
    StoreOverlay memory(stores);
    constexpr uint32_t kControllers = 0x82F02FD0;  // the controllers, 672 bytes each
    constexpr uint32_t kUsers = 0x831401E8;  // the players at this console, 2512 bytes each
    uint32_t out = ctx.r3.u32, mask = 0;
    PushFrame(memory, ctx, 25, 144);
    memory.Store32(out, 0);
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t user = kUsers + i * 2512, controller = kControllers + i * 672, device = Load32(controller + 8);
        // Not signed in
        if ((Call(ctx, base, sub_8208A4C8, user) & 0xFF) == 0 && (Load16(user) & 4) == 0)
            continue;
        // No controller. 0xCACACACA is what memory is filled with that was never used
        if (device > 3 || Load32(kControllers + 2696 + device * 40 + 4) == 0xCACACACA)
            continue;
        int32_t state = Short(controller + 630);
        if ((state < 1 || state > 3) && Load32(controller + 664) == kNone)
            continue;
        mask |= 1u << i;
        memory.Store32(out, mask);
    }
    return mask != 0 ? 1u : 0u;
})

// Works out where on the screen a flat picture (a "sprite", such as a glow) is seen, and how large.
//   In:  r3 point; r5 size; r6 where to put the place; r7 where to put the size
//   Out: r3 = 1, or 0 when it is behind the camera
// (name unconfirmed)
H3_REPLACE_STORES(8245BCC0, sprite_project, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    uint32_t point = ctx.r3.u32, size = ctx.r5.u32, position = ctx.r6.u32, extent = ctx.r7.u32;
    uint32_t view = Load32(kCamera) + 468;
    PushFrame(memory, ctx, 32, 128);
    Store64(memory, ctx.r1.u32 - 24, Bits(ctx.f30.f64));
    Store64(memory, ctx.r1.u32 - 16, Bits(ctx.f31.f64));
    GuestFrame buffer(ctx, base, 16);
    uint32_t local = buffer.Address(0);
    // From the world to how the camera sees it
    Call(ctx, base, sub_820ADE58, view, point, local);
    double x = Real(local), y = Real(local + 4), z = Real(local + 8);
    // One row of the camera's matrix, which makes far things small
    auto row = [&](uint32_t column) {
        double sum = Single(Real(view + column + 16) * y);
        sum = Single(Real(view + column + 32) * z + sum);
        sum = Single(Real(view + column) * x + sum);
        return Single(sum + Real(view + column + 48));
    };
    double depth = row(128), w = row(132), one = Real(kOne), scale = Real(0x8273A244);
    // Behind the camera
    if (!(depth > Real(kZero)))
        return 0;
    // Dividing by w makes far things small
    double over = Single(one / w), across = row(120);
    // The same for down, and the depth
    double down = Single(Real(view + 156) * z + Single(Real(view + 124) * x));
    down = Single(Single(Real(view + 140) * y + down) + Real(view + 172));
    depth = Single(over * depth);
    // How large is it on the screen? The size also gets smaller by w
    double width = Single(Single(Real(size) * over) * Real(view + 120));
    double height = Single(Single(Real(size + 4) * over) * Real(view + 140));
    // Store the place, and the depth, which is never more than 1
    memory.StoreFloat(position, float(Single(across * over)));
    memory.StoreFloat(position + 4, float(Single(down * over)));
    memory.StoreFloat(position + 8, float(Single((depth < one ? depth : one) * scale)));
    memory.StoreFloat(position + 12, float(Single(Single(scale / scale) * w)));
    memory.StoreFloat(extent, float(width));
    memory.StoreFloat(extent + 4, float(height));
    return 1;
})

// Whether some window of the console (a message, or signing in) or the menu is over the game now.
//   In:  r3 where to put whose controller it is, or 0
//   Out: r3 = 1 yes, 2 no
// (name unconfirmed)
H3_REPLACE_STORES(8208D1F0, overlapped_work_state_get, {
    StoreOverlay memory(stores);
    constexpr uint32_t kQueue = 0x83142940;  // lists of what the menu shows
    uint32_t out = ctx.r3.u32, game = objects::TlsSlot(ctx, 128);
    PushFrame(memory, ctx, 25, 144);
    if (out != 0)
        memory.Store32(out, 255);
    int32_t count = int32_t(Load32(kQueue + 224));
    uint32_t operation = count > 0 ? Load32(kQueue + 164 + uint32_t(count) * 4) : 0;
    for (uint32_t steps = 0; operation != 0; steps++)
    {
        if (steps > 1024)
            return std::nullopt;
        uint32_t type = Load32(operation + 64);
        // These four kinds don't count
        if (type < 0x1009D || type > 0x100A0)
        {
            if (out != 0)
                memory.Store32(out, Call(ctx, base, sub_82489A40, operation));
            return 1;
        }
        operation = Call(ctx, base, sub_824825A8, kQueue, 4u, operation);
    }
    // And is a game going on that isn't the main menu?
    bool running = game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    return running && Load32(game + 16) != 3 ? 2u : 1u;
})

// Sets from where each of up to four players hears.
//   In:  r4 listeners (48 bytes each); r5 which players, one bit each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82139880, sound_set_listeners, {
    StoreOverlay memory(stores);
    constexpr uint32_t kListeners = 0x829E1608;  // the listeners, as the sound system gets them
    memory.Store32(kListeners + 212, ctx.r5.u32);
    for (uint32_t i = 0; i < 4; i++)
        for (uint32_t word = 0; (ctx.r5.u32 >> i & 1) != 0 && word < 12; word++)
            // The sound library wants the two halves of the record the other way round
            memory.Store32(kListeners + 4 + i * 52 + word * 4, Load32(ctx.r4.u32 + i * 48 + (word + 6) % 12 * 4));
    return ctx.r3.u32;
})
