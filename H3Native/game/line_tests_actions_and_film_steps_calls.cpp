// Asking the physics library what a line hits, what a player can pick up or enter nearby, and parts of the recording of films.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_films.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts

H3_GAME_FUNCTION(8208C860, event_manager_get_input);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(8209E280, segment_clip_to_bounds);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A62F8, film_write_step);
H3_GAME_FUNCTION(821DD460, player_check_seats_nearby);
H3_GAME_FUNCTION(821DD5E0, player_check_vehicle_nearby);
H3_GAME_FUNCTION(821DD7D8, player_check_character_nearby);
H3_GAME_FUNCTION(821DD8D8, player_check_control_nearby);
H3_GAME_FUNCTION(821DD9D0, player_consider_taking_weapon);
H3_GAME_FUNCTION(821DDBD8, player_check_equipment_nearby);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(82220B48, bits_read_speed);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
PPC_EXTERN_FUNC(__imp__KeTlsSetValue);

namespace
{
    using h3::native::objects::ShiftBit;
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    namespace atomics = h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    // Four numbers in a row; the physics library works with such groups
    void StoreVector(uint32_t to, double x, double y, double z, double w)
    {
        StoreFloat(to, x);
        StoreFloat(to + 4, y);
        StoreFloat(to + 8, z);
        StoreFloat(to + 12, w);
    }
}

// Tests a straight line against pieces of the level that stand in one of its clusters, with the help of the physics library.
//   In:  r3 a structure's data {.., +4 definition {.., +184 the clusters, 220 bytes each {.., +116 the shape of the pieces in it, .., +144 how
//        many}}}; r4 (short) the cluster; r5 bits; r6 kinds of surfaces; r7 where the line begins; r8 where to and how far; r9 the answer {.., +4 how
//        far, ..}
//   Out: r3 (bool) something was hit
// (name unconfirmed)
H3_REPLACE_INT(8209EB08, cluster_pieces_line_test, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kClusterSize = 220, kCollectorFunctions = 0x82001F98, kCastRay = 12;
    constexpr int32_t kNoFilter = -20;
    const uint32_t structure = ctx.r3.u32, cluster = ctx.r4.u32, bits = ctx.r5.u32, stages = ctx.r6.u32;
    const uint32_t start = ctx.r7.u32, way = ctx.r8.u32, hit = ctx.r9.u32;
    Store16(ctx.r1.u32 + 30, cluster);  // (kept in the caller's part of the stack)
    const uint32_t data = Load32(Load32(structure + 4) + 184) + (cluster & 0xFF) * kClusterSize, shape = data + 116;
    if (int32_t(Load32(data + 144)) <= 0)
        return 0;
    GuestFrame frame(ctx, base, 400);
    const uint32_t body = frame.Address(16), collector = frame.Address(80), line = frame.Address(128), standing = frame.Address(176);
    const double zero = Real(kZero), one = Real(kOne);

    // The line: {from, to, two words that are 0}
    const double x = Real(start), y = Real(start + 4), z = Real(start + 8);
    StoreVector(line, x, y, z, zero);
    StoreVector(line + 16, Single(x + Real(way)), Single(y + Real(way + 4)), Single(z + Real(way + 8)), zero);
    Store32(line + 32, 0);
    Store32(line + 36, 0);

    // The pieces: {shape, which part of it, how it is turned and where, ..}
    Store32(body, shape);
    Store32(body + 4, kNone);
    Store32(body + 8, standing);
    for (uint32_t i = 12; i < 32; i += 4)
        Store32(body + i, 0);
    Store8(body + 25, uint32_t(kNoFilter));
    StoreVector(standing, one, zero, zero, zero);
    StoreVector(standing + 16, zero, one, zero, zero);
    StoreVector(standing + 32, zero, zero, one, zero);
    StoreVector(standing + 48, zero, zero, zero, zero);

    // Who is told about each hit, and notes the nearest: {functions, how far at most, .., +28 (bool) there was one, +32 the answer}
    Store32(collector, kCollectorFunctions);
    Store32(collector + 4, Load32(hit + 4));
    Store32(collector + 8, bits);
    Store32(collector + 12, stages);
    Store32(collector + 16, start);
    Store32(collector + 20, way);
    Store32(collector + 24, structure);
    Store8(collector + 28, 0);
    Store32(collector + 32, hit);
    CallMethod(ctx, base, shape, kCastRay, line, body, collector);
    return Load8(collector + 28);
})

// Tests a straight line against everything that moves in the physics library: characters, vehicles, boxes.
//   In:  r3 what to look for (two words of bits); r4 kinds of surfaces; r5 where the line begins; r6 where to and how far; r7, r8 and r9 objects that
//        don't count; r10 the answer {.., +4 how far, ..}
//   Out: r3 (bool) something was hit
// (name unconfirmed)
H3_REPLACE_INT(8209EC98, physics_world_line_test, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsAsking = 548;  // (bool) of the thread; the physics library's world
    constexpr uint32_t kSecondSlot = 0x827CE57C;
    constexpr uint32_t kWorldBox = 0x321B4, kCollectorFunctions = 0x82000D28, kCastRays = 64, kCollectorSize = 56;
    const uint64_t lookFor = ctx.r3.u64;
    const uint32_t stages = ctx.r4.u32, start = ctx.r5.u32, way = ctx.r6.u32, hit = ctx.r10.u32;
    const uint32_t firstIgnored = ctx.r7.u32, secondIgnored = ctx.r8.u32, thirdIgnored = ctx.r9.u32;
    const uint32_t isAsking = Load32(ctx.r13.u32) + kIsAsking;
    GuestFrame frame(ctx, base, 288);
    Store8(isAsking, 1);

    // The library needs memory of its own for each thread
    if (Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot)) == 0)
    {
        Call(ctx, base, __imp__KeTlsSetValue, Load32(kPhysicsMemorySlot), kPhysicsThreadMemory);
        Call(ctx, base, __imp__KeTlsSetValue, Load32(kSecondSlot), kPhysicsThreadMonitor);
    }
    const auto Test = [&]() -> uint32_t {
        // The physics isn't there
        if (Load32(kPhysicsMemoryKind) == 0)
            return 0;
        const uint32_t world = TlsSlot(ctx, tls::kObjectBroadphase), outAt = frame.Address(0), inAt = frame.Address(4);
        ctx.f1.f64 = Real(hit + 4);
        if (!True(Call(ctx, base, segment_clip_to_bounds, world + kWorldBox, start, way, 0u, inAt, outAt)))
            return 0;
        // Only the part of the line that is inside the world
        const double in = Real(inAt), out = Real(outAt), length = Single(out - in);
        const double divisor = length > Real(kAlmostNothing) ? length : Real(kAlmostNothing);
        const uint32_t collector = frame.Address(48), rays = frame.Address(112), ends = frame.Address(144);
        Store32(collector, kCollectorFunctions);
        Store8(collector + 4, 0);
        Store64(collector + 8, lookFor);
        Store32(collector + 16, stages);
        Store32(collector + 20, start);
        Store32(collector + 24, way);
        Store32(collector + 28, firstIgnored);
        Store32(collector + 32, secondIgnored);
        Store32(collector + 36, thirdIgnored);
        Store32(collector + 40, hit);
        StoreFloat(collector + 44, in);
        StoreFloat(collector + 48, Single(Real(kOne) / divisor));
        StoreFloat(collector + 52, Real(kOne));

        // {from, how many lines, where their ends are, how large each is, ..}
        const auto StorePoint = [&](uint32_t to, double along) {
            const auto At = [&](uint32_t i) { return Single(Real(way + i) * along + Real(start + i)); };
            StoreVector(to, At(0), At(4), At(8), Real(kZero));
        };
        StorePoint(rays, in);
        Store32(rays + 16, 1);
        Store32(rays + 20, ends);
        Store32(rays + 24, 16);
        Store32(rays + 28, 0);
        StorePoint(ends, out);
        CallMethod(ctx, base, world, kCastRays, rays, collector, kCollectorSize);
        return Load8(collector + 4);
    };
    const uint32_t result = Test();
    Store8(isAsking, 0);
    return result;
})

// Do the menus use a player's controller now, so that it doesn't move the character?
//   In:  r3 the menus' manager {.., +268 for each controller since how many frames nothing was pressed, .., +293 (bool) the sound stays faded out};
//        r4 which controller
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(820A0198, menus_use_controller, {
    constexpr uint32_t kScreens = 4, kScoreboard = 0x100BB;  // numbers of names
    const uint32_t manager = ctx.r3.u32, controller = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t press = Call(ctx, base, event_manager_get_input, manager, controller, 0u);
    const uint32_t startMenu = Call(ctx, base, slot_list_find_last, manager, kScreens, menu::kStartMenu);
    if (Load8(manager + 293) != 0 || startMenu != 0)
        return 1;
    if (press != 0)
    {
        // The list of players doesn't stop the game
        const uint32_t window = Load32(press + 64);
        return window != kScoreboard && window != menu::kScoreboardHalf ? 1 : 0;
    }
    return int32_t(Load32(manager + 268 + controller * 4)) > 1 ? 0 : 1;
})

// Looks for what a player can do at the present place: pick up a weapon, get into a vehicle, press a switch, and so on.
//   In:  r3 player; r4 where to put the best {what, +4 the object or -1, +8 -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A0A58, player_find_possible_action, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPlayerSize = 880, kMostObjects = 64, kReach = kHalf;
    enum : uint32_t  // types of objects, one bit each
    {
        kInteresting = 0x15DF,
        kNever = 0xA20,
        kVehicle = 0x2,
        kMustBeNear = 0x184,
        kUnits = 0x1003
    };
    const uint32_t player = ctx.r3.u32, best = ctx.r4.u32;
    Store32(best, 0);
    Store32(best + 4, kNone);
    Store32(best + 8, kNone);
    const uint32_t unit = Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 40);
    // Whoever isn't there or sits in a vehicle can't do any of that
    if (unit == kNone)
        return ctx.r3.u32;
    const uint32_t unitData = Data(ctx, unit), place = unitData + 32;
    if (Load32(unitData + 16) != kNone)
        return ctx.r3.u32;  // it sits in something
    GuestFrame frame(ctx, base, 400);
    const uint32_t objects = frame.Address(0);
    const double reach = Single(Real(unitData + 44) + Real(kReach));
    // Up to 64 objects that are near
    ctx.f1.f64 = reach;
    int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, kInteresting, unitData + 28, place, 0u, objects, kMostObjects));

    const auto IsNear = [&](uint32_t data) {
        const double most = Single(Real(data + 44) + reach);
        const double z = Single(Real(data + 40) - Real(place + 8)), x = Single(Real(data + 32) - Real(place));
        const double y = Single(Real(data + 36) - Real(place + 4));
        return !(Single(y * y + Single(x * x + Single(z * z))) > Single(most * most));
    };
    const auto TypeOf = [](uint32_t data) { return ShiftBit(Load8(data + 154)); };
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t object = Load32(objects + uint32_t(i) * 4), data = Data(ctx, object), type = TypeOf(data);
        const bool mustBeNear = (type & kMustBeNear) != 0;
        // Some must be near in fact, not only their boxes
        if ((type & kNever) != 0 || (mustBeNear && !IsNear(data)))
            continue;
        const auto Ask = [&](PPCFunc& function) { Call(ctx, base, function, player, object, best); };
        uint32_t skipped = kNever;
        bool hasParts = false;  // also look at what is fixed to it
        switch (Load8(data + 154))
        {
        case 0:
            Ask(player_check_character_nearby);
            break;
        case 1:
            Ask(player_check_vehicle_nearby);
            skipped |= kVehicle;
            hasParts = true;
            break;
        case 2:
            Ask(player_consider_taking_weapon);
            break;
        case 3:
            Ask(player_check_equipment_nearby);
            break;
        case 4:
        case 8:
            Ask(player_check_control_nearby);
            break;
        default:
            hasParts = true;
            break;
        }
        if (hasParts)
            // Seats and weapons that are fixed to it, one after the other
            for (uint32_t part = Load32(data + 12); part != kNone && uint32_t(count) < kMostObjects;)
            {
                const uint32_t partData = Data(ctx, part);
                if ((TypeOf(partData) & skipped) == 0 && (!mustBeNear || IsNear(partData)))
                    Store32(objects + uint32_t(count++) * 4, part);
                part = Load32(partData + 8);
            }
        if ((type & kUnits) != 0)
            Ask(player_check_seats_nearby);
    }
    return ctx.r3.u32;
})

// Empties what a player wants to do in a step of the game: nothing is pressed, no weapon is chosen, nothing is aimed at.
//   In:  r3 where, 116 bytes {.., +4 (byte), .., +54 (short), +56 and +57 (bytes), +58 and +60 (shorts), +64 a possible action {what, object, ..},
//        +76 what is aimed at, 36 bytes}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A1970, player_action_clear, {
    const uint32_t action = ctx.r3.u32, possible = action + 64, target = action + 76;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, memory_fill, action, 0u, 116u);
    // -1 in each size: nobody, no weapon, no grenade and the like
    Store8(action + 4, 255);
    Store16(action + 54, 0xFFFF);
    Store8(action + 56, 0xFF);
    Store8(action + 57, 0xFF);
    Store16(action + 58, 0xFFFF);
    Store16(action + 60, 0xFFFF);
    // Nothing aimed at, and nothing that could be done
    for (uint32_t i = 0; i < 36; i += 4)
        Store32(target + i, 0);
    Store32(target + 4, kNone);
    Store32(target + 8, kNone);
    Store32(target, kNone);
    Store32(possible, 0);
    Store32(possible + 4, kNone);
    Store32(possible + 8, kNone);
    return ctx.r3.u32;
})

// Reads from a film or a packet of the network what a player aims at.
//   In:  r3 bitstream; r4 where to put it {the player or -1, +4 the object or -1, +8 which marker, +12 and +16 how near the middle, +20 the place,
//        +32 bits: 4 there is a place}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820A3258, bitstream_read_aim_target, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kFractionBits = 4, kPlaceBits = 8, kHasPlace = 4, kPlaceName = 0x82040934, kLeast = 0x820334A8, kMost = 0x82022BBC;
    const uint32_t stream = ctx.r3.u32, target = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const auto ReadBool = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto ReadBits = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto ReadFraction = [&] {
        const uint32_t value = ReadBits(kFractionBits);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kOne);
        Call(ctx, base, real_dequantize, value, 0u, 0u, kFractionBits, 0u);
        return ctx.f1.f64;
    };
    // Nothing, unless the message says something else
    for (uint32_t i = 0; i < 36; i += 4)
        Store32(target + i, 0);
    Store32(target + 4, kNone);
    Store32(target + 8, kNone);
    Store32(target, kNone);
    // Is there an object? Then how near it is to the middle, the place on it, and which one it is
    if (ReadBool())
    {
        StoreFloat(target + 12, ReadFraction());
        StoreFloat(target + 16, ReadFraction());
        const uint32_t bits = ReadBits(3);
        Store32(target + 32, bits);
        if ((bits & kHasPlace) != 0)
        {
            ctx.f1.f64 = Real(kLeast);
            ctx.f2.f64 = Real(kMost);
            Call(ctx, base, bits_read_speed, stream, kPlaceName, target + 20, 0u, 0u, kPlaceBits);
        }
        const uint32_t object = ReadBits(32);
        // Which object, and at which of its markers
        Store32(target + 4, object);
        if (object != kNone && ReadBool())
            Store32(target + 8, ReadBits(5));
    }
    if (ReadBool())
    {
        // Only the place in the table is sent; the rest of the handle is looked up
        const uint32_t index = ReadBits(4), table = TlsSlot(ctx, kPlayers);
        Store32(target, index != kNone ? Load16(Load32(table + 68) + Load32(table + 36) * index) << 16 | index : kNone);
    }
    return 1;
})

// Writes a step of the game into the film that is recorded. When that doesn't work, the recording ends.
//   In:  r3 what the players did in this step
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A6230, film_record_step, {
    constexpr uint32_t kIsOpen = 1;
    const uint32_t step = ctx.r3.u32;
    if (Load8(kSimulationIsFilmed) == 0)
        return step;
    GuestFrame frame(ctx, base, 32);
    // It worked: tell others how far the film is
    if (Load32(kFilmFile) == kIsOpen && True(Call(ctx, base, film_write_step, kFilmFile, step)))
    {
        atomics::Exchange(base, kFilmTick, Load32(kFilmFileTick));
        return ctx.r3.u32;
    }
    if (Load8(kSimulationIsFilmed) != 0)
    {
        Call(ctx, base, film_file_close);
        Store8(kSimulationIsFilmed, 0);
    }
    return ctx.r3.u32;
})
