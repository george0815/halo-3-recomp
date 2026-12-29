// Functions for the AI: jumping to a place in all the ways that characters know, and questions about somebody that decide which sentences
// fit.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AE098, object_or_carrying_vehicle);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(82119EA0, player_get_representation);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(825016D0, actor_get_gravity_scale);
H3_GAME_FUNCTION(825172F8, actor_jump_distance_get);
H3_GAME_FUNCTION(825291E0, path_edge_find_crossing);
H3_GAME_FUNCTION(82557F90, clump_compare_strength);
H3_GAME_FUNCTION(82564098, actor_is_scary);
H3_GAME_FUNCTION(8256A038, pathfinding_hint_reference_valid);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace way_links = h3::native::way_links;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }

    // What an object is a part of: its parent, as long as it is fixed to that one
    uint32_t WholeOf(const PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kIsPart = 1u << 26;
        while (object != kNone && (Load32(Data(ctx, object) + 4) & kIsPart) != 0)
            object = Load32(Data(ctx, object) + 16);
        return object;
    }

    // An action that a character's body should do {which one, ..}, 52 bytes, empty but for its number
    constexpr uint32_t kActionSize = 52;
    uint32_t BeginAction(uint32_t action, uint32_t which)
    {
        for (uint32_t at = 0; at < kActionSize; at += 4)
            Store32(action + at, 0);
        Store32(action, which);
        return action;
    }
}

// Lets a character jump to a place: over an edge that the level's makers have marked, from a wall, with a long leap, or with a usual jump.
//   In:  r3 the character; r4 which marked edge, or 0; r5 (byte) the height is limited, see r6; r6 (byte) one bit for each of 6 heights
//        that are allowed; r7 the place; r8 where in the map of ways that is; r9 (byte) it may take a higher jump than the first that fits
//   Out: r3 (bool) = 1 when it jumps
// (name unconfirmed)
H3_REPLACE_INT(82517540, actor_jump_to_place, {
    enum EdgeBits : uint32_t { kHasDirection = 2, kIsTurned = 4, kIsNarrow = 16, kCanVault = 32 };
    enum BodyState : uint32_t { kUsualState = 0, kPerched = 5 };
    constexpr uint32_t kLeapsAnywhere = 32, kHeights = 6, kSentinel = 24;  // of its jumping values; the kind of a flood stalker
    constexpr uint32_t kALittle = 0x82042914, kMore = 0x82022DB8, kForward = 0x8202B10C;  // 0.03; 0.4; 0.15
    constexpr uint32_t kAbove = 0x82022514, kDown = 0x82058A18, kLower = 0x8203385C;      // 0.6; -0.4; 0.2
    constexpr uint32_t kTolerance = 0x8202B210, kLeast = 0x8202B128, kTicks = 0x8202A1A4;  // 1.25; 1.2; 4
    constexpr uint32_t kTwo = 0x820242D8, kUp = 0x8203AAE4, kForwards = 0x8203AACC;
    constexpr uint64_t kLevelAndObjects = 2057ull << 32 | 1;  // what can be in the way
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t actor = ctx.r3.u32, edgeAt = ctx.r4.u32, allowed = ctx.r6.u32, place = ctx.r7.u32, pathPlace = ctx.r8.u32;
    const bool isLimited = True(ctx.r5.u32);
    bool mayGoHigher = True(ctx.r9.u32);
    const uint32_t data = Actor(ctx, actor), own = data + 856;
    GuestFrame frame(ctx, base, 752);
    const uint32_t isStrong = frame.Address(49), upwards = frame.Address(52), direction = frame.Address(64), speedAt = frame.Address(84);
    const uint32_t alongAt = frame.Address(88), to = frame.Address(96);
    // How it jumps {bits, +4 how much farther, .., +26 (2 bytes) how many heights}
    const uint32_t values = Call(ctx, base, character_get_movement_properties, Load32(data + 92));
    Store8(isStrong, 0);
    StoreFloat(upwards, Real(kZero));
    Call(ctx, base, ai_point_get_world_position, place, to);
    Call(ctx, base, actor_jump_distance_get, actor, isStrong);
    double speed = ctx.f1.f64;
    const bool leaps = values != 0 && (Load32(values) & kLeapsAnywhere) != 0;
    if (leaps)
        mayGoHigher = false;

    // How high may it jump? The game's globals have a speed for each height {.., +200 how many, +204 {.., +148 six speeds}}
    const uint32_t globals = Load32(kGameGlobalsTag);
    const auto HeightSpeed = [&](uint32_t height) {
        const bool exists = globals != 0 && int32_t(Load32(globals + 200)) > 0;
        return exists ? Real(Load32(globals + 204) + 148 + height * 4) : Real(kZero);
    };
    bool canJump = true, isLowest = false;
    int32_t steps = 3;
    if (isLimited)
    {
        canJump = false;
        if (values != 0)
        {
            const int32_t highest = int16_t(std::min(Short(values + 26), int32_t(kHeights)) - 1);
            const int32_t bits = int8_t(allowed);
            if (mayGoHigher)
            {
                const uint32_t shift = uint32_t(highest + 1) & 63;
                canJump = int16_t(((shift < 32 ? 1u << shift : 0u) - 1) | uint32_t(bits)) != 0;
                if (canJump)
                    isLowest = (bits & 1) != 0;
            }
            else
            {
                int32_t height = 0;
                while (height < int32_t(kHeights) && (bits >> height & 1) == 0)
                    ++height;
                if (height < int32_t(kHeights))
                {
                    canJump = true;
                    steps = height + 1;
                    isLowest = height == 0;
                    const int32_t used = std::min(height, highest);
                    speed = used >= 0 ? HeightSpeed(uint32_t(used)) : Real(kZero);
                }
            }
        }
    }
    if (Load8(isStrong) != 0)
        mayGoHigher = true;
    if (!canJump && !leaps)
        return 0;

    // The edge {(2 bytes) its kind, .., +8 (2 bytes) its direction, +12 bits}, 20 bytes each
    double usedSpeed = speed, margin = Real(kALittle);
    uint32_t edge = 0, jumps = 0;
    if (edgeAt != 0 && True(Call(ctx, base, pathfinding_hint_reference_valid, edgeAt)))
    {
        // {.., +52 points, 12 bytes each, .., +76 edges}
        const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, Load16(edgeAt));
        edge = Load32(ground + 76) + uint32_t(int32_t(Short(edgeAt + 2)) * 20);
        if (edge != 0 && (Load32(edge + 12) & kIsNarrow) != 0)
            margin = Real(kMore);
    }
    if (edge != 0 && (Load32(edge + 12) & kCanVault) != 0 && Load32(data + 904) == kNone)
    {
        // Vault over it: from the nearest point on this side to that on the other side
        const uint32_t nearAt = direction, farAt = frame.Address(368), from = frame.Address(144), over = frame.Address(128);
        const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, Load16(edgeAt));
        ctx.f1.f64 = Real(values + 4);
        Store32(frame.Address(4), 0);
        if (True(Call(ctx, base, path_edge_find_crossing, ground, edge, place, pathPlace, 1u, nearAt, 0u, farAt)))
        {
            Call(ctx, base, ai_point_get_world_position, nearAt, from);
            Call(ctx, base, ai_point_get_world_position, farAt, over);
            StoreFloat(direction, Single(Real(over) - Real(from)));
            StoreFloat(direction + 8, Real(kZero));
            StoreFloat(direction + 4, Single(Real(over + 4) - Real(from + 4)));
            Call(ctx, base, vector3d_normalize, direction);
            if (ctx.f1.f64 > Real(kZero))
            {
                // Where is its upper side?
                const uint32_t answer = frame.Address(448), start = frame.Address(112), line = frame.Address(160);
                StoreFloat(line, Real(kZero));
                StoreFloat(line + 4, Real(kZero));
                StoreFloat(line + 8, Real(kDown));
                Store16(answer + 32, kNone);
                StoreFloat(start, Single(Real(direction) * Real(kForward) + Real(from)));
                StoreFloat(start + 4, Single(Real(direction + 4) * Real(kForward) + Real(from + 4)));
                StoreFloat(start + 8, Single(Single(Real(direction + 8) * Real(kForward) + Real(from + 8)) + Real(kAbove)));
                if (True(Call(ctx, base, collision_test_vector, Whole{ kLevelAndObjects }, 0u, start, line, kNone, kNone, kNone, answer)))
                    Copy(start, answer + 8, 12);
                else
                    StoreFloat(start + 8, Single(Real(start + 8) - Real(kLower)));
                const uint32_t vault = BeginAction(frame.Address(176), actions::kVault);
                Copy(vault + 16, direction, 12);
                Copy(vault + 4, start, 12);
                Store32(vault + 28, 0xFFFF);
                jumps = Call(ctx, base, object_submit_action, Load32(data + 20), vault);
            }
        }
        if (!True(jumps))
            margin = Real(kMore);
    }

    // How fast does it have to jump, and in which direction? On the stack: where the direction goes, the speed up and that along the ground
    const auto Aim = [&](double fast, double gravity, uint32_t needed, uint32_t up, uint32_t along) {
        ctx.f1.f64 = fast;
        ctx.f2.f64 = gravity;
        Store32(frame.Address(4), direction);
        Store32(frame.Address(12), 0);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(28), 0);
        Store32(frame.Address(36), up);
        Store32(frame.Address(44), along);
        return Call(ctx, base, aim_with_gravity, 0u, 0u, own, to, needed, 0u, 0u, 1u);
    };
    const auto Gravity = [&] {
        Call(ctx, base, actor_get_gravity_scale, actor);
        return ctx.f1.f64;
    };
    bool isLongLeap = false;
    if (!True(jumps))
    {
        double up = 0.0, along = 0.0;
        bool isFound = false;
        if (!leaps || (steps <= 4 && isLimited))
        {
            jumps = Aim(speed, Gravity(), upwards, speedAt, alongAt);
            const double needed = Real(upwards);
            if (mayGoHigher || needed < Single(speed * Real(kTolerance)))
            {
                const uint32_t otherUp = frame.Address(140);
                const double faster = Single(margin + needed);
                if (True(Aim(faster, Gravity(), frame.Address(128), otherUp, upwards)))
                {
                    along = Real(upwards);
                    up = Real(otherUp);
                    jumps = 1;
                    usedSpeed = faster;
                    isFound = true;
                }
            }
        }
        if (!isFound)
        {
            up = Real(speedAt);
            along = Real(alongAt);
        }
        if (!True(jumps) && leaps)
        {
            // Those that leap are light while they do that
            jumps = Aim(speed, Real(kHalf), speedAt, upwards, alongAt);
            if (!True(jumps))
            {
                speed = Single(Real(speedAt) + margin);
                jumps = Aim(speed, Real(kHalf), speedAt, upwards, alongAt);
            }
            if (True(jumps))
            {
                jumps = 1;
                along = Real(alongAt);
                up = Real(upwards);
                usedSpeed = speed;
                isLongLeap = true;
            }
        }
        if (!True(jumps))
            return jumps;

        const uint32_t unit = Load32(data + 20), body = Data(ctx, unit), state = Load32(body + uint32_t(Short(body + 358)));
        if (state == kPerched)
        {
            const uint32_t jump = BeginAction(frame.Address(384), actions::kPerchJump);
            Copy(jump + 4, to, 12);
            jumps = Call(ctx, base, object_submit_action, unit, jump);
        }
        else if (Load16(data + 4) == kSentinel)
        {
            // This one vanishes and comes out there. How fast is in its character, or in the one that this is made from
            const uint32_t phase = BeginAction(frame.Address(304), 0);
            double seconds = Real(kOne);
            for (uint32_t character = Load32(data + 92); character != kNone;)
            {
                const uint32_t definition = TagOf(character);  // {.., +16 made from, .., +336 how many, +340 {.., +12 seconds}}
                if (int32_t(Load32(definition + 336)) > 0)
                {
                    if (Load32(definition + 340) != 0)
                        seconds = Real(Load32(definition + 340) + 12);
                    break;
                }
                character = Load32(definition + 16);
            }
            StoreFloat(phase + 16, seconds);
            Store32(phase, actions::kPhase);
            Copy(phase + 4, to, 12);
            jumps = Call(ctx, base, object_submit_action, unit, phase);
        }
        else if (edge != 0 && Load16(edge) == way_links::kWallJump && !isLongLeap)
        {
            const uint32_t leap = BeginAction(frame.Address(240), 0);
            uint32_t way = kUp;
            if ((Load32(edge + 12) & kHasDirection) != 0 && (Load32(edge + 12) & kIsTurned) == 0)
            {
                const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, Load16(edgeAt));
                Copy(direction, Load32(ground + 52) + Load16(edge + 8) * 12, 12);
                Call(ctx, base, vector3d_normalize, direction);
                way = direction;
            }
            Copy(leap + 16, way, 12);
            Store32(leap, actions::kLeapAnticipation);
            Copy(leap + 4, to, 12);
            jumps = Call(ctx, base, object_submit_action, unit, leap);
        }
        else if (!isLowest && usedSpeed > Single(HeightSpeed(0) * Real(kLeast)))
        {
            // More than a hop: the movement code does this jump
            StoreFloat(data + 1604, along);
            Store8(data + 1592, 1);
            Store8(data + 1595, 1);
            StoreFloat(data + 1608, up > Real(kLeast) ? up : Real(kLeast));
            Store32(data + 1612, kNone);
            StoreFloat(direction + 8, Real(kZero));
            Store8(data + 1594, isLongLeap ? 1 : 0);
            Call(ctx, base, vector2d_normalize, direction);
            if (!(ctx.f1.f64 > Real(kZero)))
            {
                // Straight up: then where it looks, or forwards
                Copy(direction, data + 940, 12);
                if (Real(direction + 8) != Real(kZero))
                {
                    StoreFloat(direction + 8, Real(kZero));
                    Call(ctx, base, vector2d_normalize, direction);
                    if (!(ctx.f1.f64 > Real(kZero)))
                        Copy(direction, kForwards, 12);
                }
            }
            Store64(data + 1596, Load64(direction));
        }
        else if ((Load32(data + 1720) & 32) == 0 && state == kUsualState)
        {
            // Just a hop: run on past the place. Note the line that it must cross, and for how long at most
            constexpr uint32_t kIsRunning = 32, kIsLate = 8;
            StoreFloat(direction, Single(Real(to) - Real(own)));
            StoreFloat(direction + 4, Single(Real(to + 4) - Real(own + 4)));
            StoreFloat(direction + 8, Real(kZero));
            Call(ctx, base, vector3d_normalize, direction);
            const double farther = Real(values + 4), distance = Single(ctx.f1.f64 + farther);
            const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
            const uint32_t lineAt = data + 2080;
            Copy(lineAt, direction, 12);
            const double ticks = Single(Single(Single(farther + distance) * Real(kTicks)) * ticksPerSecond + Real(kHalf));
            StoreFloat(lineAt + 12,
                Single(Real(own) * Real(lineAt) + Single(Real(lineAt + 8) * Real(own + 8) + Single(Real(lineAt + 4) * Real(own + 4)))));
            StoreFloat(lineAt + 16, distance);
            Store32(data + 1720, (Load32(data + 1720) & ~kIsLate) | kIsRunning);
            Store16(lineAt + 20, ToWhole(ticks));
        }
    }

    // Characters on foot don't get hurt when they come down within the next two seconds
    if (const uint32_t unit = Load32(data + 20); True(jumps) && Load8(ObjectEntry(ctx, unit) + 3) == 0)
    {
        const double ticks = Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * Real(kTwo));
        Store8(Data(ctx, unit) + 1714, uint32_t(std::min(ppc::Fctiwz(Single(ticks + Real(kHalf))), 0xFFFF)));
    }
    return jumps;
})

// Checks one condition of a sentence that somebody could say: who or what is somebody?
//   In:  r3 (2 bytes) the condition, see below; r4 the object, or NONE; r5 where a number is that says how fitting the sentence is, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8251EA28, vocalization_object_condition_holds, {
    // For kIsBody0 and kIsBody1 see player_get_representation: the first is the Master Chief
    enum Condition : uint32_t
    {
        kAnything = 0, kIsPlayer = 1, kIsAi = 2, kIsStandingBiped = 3, kIsOtherBiped = 4, kIsVehicle = 5, kIsProjectile = 6, kIsSomebody = 7,
        kIsFlyingVehicle = 8, kIsSeated = 9, kIsInFlyingVehicle = 10, kHasMark826 = 11, kDrives = 12, kShootsFromVehicle = 13, kIsPassenger = 14,
        kGroupFights = 15, kGroupIsNotAlone = 16, kGroupLoses = 17, kIsBody0 = 18, kIsBody1 = 19, kIsOfTeam6 = 20, kIsScary = 21,
        kHasNoCompanion = 22, kIsMale = 23, kIsFemale = 24, kIsGrenade = 25, kIsInvisible = 26, kIsOfTeam4 = 27, kIsFlood = 28,
        kHasFreeSeat = 29
    };
    enum ObjectKind : int32_t { kBiped = 0, kVehicle = 1, kProjectile = 5 };
    constexpr uint32_t kUnitKinds = 4099, kCreatureKind = 1u << 11, kFlying = 5, kFloodKinds = 0x700000, kLess = 0x82022510;  // 0.8
    constexpr uint32_t kDamageKinds = 0x82033FB0, kDamageKindCount = 61, kGrenadeDamage = 4, kGroupSize = 264, kMostSeats = 64;
    const uint32_t condition = uint32_t(int32_t(int16_t(ctx.r3.u32))), object = ctx.r4.u32, fitting = ctx.r5.u32;
    if (object == kNone)
        return condition == kAnything ? 1 : 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1616);
    const uint32_t data = Data(ctx, object);
    const int32_t kind = int8_t(Load8(data + 154));
    const uint32_t kindBit = (uint32_t(kind) & 63) < 32 ? 1u << (kind & 31) : 0;

    // A unit {.., +16 what it is in, .., +364 its AI character, .., +380 its player, .., +582 (2 bytes) its seat}, or 0
    const uint32_t unit = (kindBit & kUnitKinds) != 0 ? data : 0;
    uint32_t character = kNone;
    if (unit == 0)
    {
        if ((kindBit & kCreatureKind) != 0 && Load32(data + 368) == 0)
            character = Load32(data + uint32_t(Short(data + 374)) + 4);
    }
    else
        character = Load32(unit + 364);
    const uint32_t ai = character != kNone ? Actor(ctx, character) : 0;

    const auto IsFlying = [&](uint32_t part) {
        return Call(ctx, base, vehicle_get_physics_type, Call(ctx, base, object_or_carrying_vehicle, part)) == kFlying;
    };
    // The vehicle that it sits in {.., +664 who drives, +668 who shoots}, or 0
    const auto OwnVehicle = [&]() -> uint32_t {
        if (unit == 0 || Load16(unit + 582) == 0xFFFF || Load8(ObjectEntry(ctx, Load32(unit + 16)) + 3) != kVehicle)
            return 0;
        return Data(ctx, Load32(unit + 16));
    };
    // The group of characters that it belongs to {.., +60 (2 bytes) how it goes}, or NONE
    const uint32_t group = ai != 0 ? Load32(ai + 108) : kNone;
    // 1 means that the group fights
    const auto GroupState = [&] { return Load16(TlsElement(ctx, kActorSquads, group, kGroupSize) + 60); };
    // The definition of its voice {.., +16 bits: 1 it is a woman's, .., +32 which voice}, or 0
    const auto Voice = [&]() -> uint32_t {
        const uint32_t voice = unit != 0 ? Load32(data + uint32_t(Short(data + 1022))) : kNone;
        return voice != kNone ? TagOf(voice) : 0;
    };

    switch (condition)
    {
        case kAnything:
            if (fitting != 0)
                StoreFloat(fitting, Single(Real(fitting) * Real(kLess)));
            return 1;
        case kIsPlayer: return unit != 0 && Load32(unit + 380) != kNone ? 1 : 0;
        case kIsAi: return ai != 0 ? 1 : 0;
        case kIsStandingBiped: return kind == kBiped && (Load32(data + 276) & 4) == 0 ? 1 : 0;
        case kIsOtherBiped: return kind == kBiped && (Load32(data + 276) & 4) != 0 ? 1 : 0;
        case kIsVehicle: return kind == kVehicle && Call(ctx, base, vehicle_get_physics_type, object) != kFlying ? 1 : 0;
        case kIsProjectile: return kind == kProjectile ? 1 : 0;
        case kIsSomebody: return ai != 0 || (unit != 0 && Load32(unit + 380) != kNone) ? 1 : 0;
        case kIsFlyingVehicle: return unit != 0 && Load8(unit + 154) == kVehicle && IsFlying(object) ? 1 : 0;
        case kIsSeated: return unit != 0 && Short(unit + 582) != -1 ? 1 : 0;
        case kIsInFlyingVehicle: return OwnVehicle() != 0 && IsFlying(Load32(unit + 16)) ? 1 : 0;
        case kHasMark826: return ai != 0 ? Load8(ai + 826) : 0;
        case kDrives:
        {
            const uint32_t vehicle = OwnVehicle();
            return vehicle != 0 && Load32(vehicle + 664) == object ? 1 : 0;
        }
        case kShootsFromVehicle:
        {
            const uint32_t vehicle = OwnVehicle();
            return vehicle != 0 && Load32(vehicle + 668) == object ? 1 : 0;
        }
        case kIsPassenger:
        {
            const uint32_t vehicle = OwnVehicle();
            return vehicle != 0 && Load32(vehicle + 664) != object && Load32(vehicle + 668) != object ? 1 : 0;
        }
        case kGroupFights: return group != kNone && GroupState() == 1 ? 1 : 0;
        case kGroupIsNotAlone: return group != kNone && GroupState() == 1 && int16_t(Call(ctx, base, clump_compare_strength, group)) == 1
            ? 1 : 0;
        case kGroupLoses: return group != kNone && GroupState() == 1 && int16_t(Call(ctx, base, clump_compare_strength, group)) == 2 ? 1
            : 0;
        case kIsBody0:
        case kIsBody1:
            if (unit == 0 || Load32(unit + 380) == kNone)
                return 0;
            return Call(ctx, base, player_get_representation, Load32(unit + 380)) == condition - kIsBody0 ? 1 : 0;
        case kIsOfTeam6: return ai != 0 && Load16(ai + 32) == 6 ? 1 : 0;
        case kIsScary: return ai != 0 && unit != 0 ? Call(ctx, base, actor_is_scary, Load32(unit + 364)) : 0;
        case kHasNoCompanion:
        {
            // Nobody else drives or shoots in the vehicle that it drives or shoots in
            const uint32_t vehicle = OwnVehicle();
            if (vehicle == 0 || (Load32(vehicle + 668) != object && Load32(vehicle + 664) != object))
                return 0;
            const uint32_t count = frame.Address(0), seats = frame.Address(784);  // {object, +4 (2 bytes) which seat, +8 its settings}
            Store16(count, 0);
            Call(ctx, base, vehicle_list_seats, Call(ctx, base, object_get_outermost_vehicle, Load32(unit + 16)), seats, count, kMostSeats,
                0u);
            for (int32_t i = 0; i < Short(count); ++i)
            {
                const uint32_t seat = seats + uint32_t(i) * 12, part = Load32(seat);
                const uint32_t rider = Call(ctx, base, unit_rider_in_seat, part, Load16(seat + 4));
                if (rider != kNone && rider != object && (Load32(Data(ctx, part) + 668) == rider || Load32(Data(ctx, part) + 664) == rider))
                    return 0;
            }
            return 1;
        }
        case kIsMale:
        {
            const uint32_t voice = Voice();
            return voice != 0 ? ~Load32(voice + 16) & 1 : 0;
        }
        case kIsFemale:
        {
            const uint32_t voice = Voice();
            return voice != 0 ? Load32(voice + 16) & 1 : 0;
        }
        case kIsGrenade:
        {
            const uint32_t damage = kind == kProjectile ? Load8(TagOf(Load32(data)) + 424) : kDamageKindCount;
            return damage < kDamageKindCount && Load32(kDamageKinds + damage * 4) == kGrenadeDamage ? 1 : 0;
        }
        case kIsInvisible: return unit != 0 ? Load32(unit + 372) >> 3 & 1 : 0;
        case kIsOfTeam4: return unit != 0 && Load32(unit + 376) == 4 ? 1 : 0;
        case kIsFlood:
        {
            const uint32_t type = ai != 0 ? uint32_t(int32_t(Short(ai + 4))) & 63 : 32;
            return type < 32 && (1u << type & kFloodKinds) != 0 ? 1 : 0;
        }
        case kHasFreeSeat:
        {
            // A player's vehicle in which somebody else could sit
            constexpr uint32_t kIsNoPassengerSeat = 1u << 11;
            if (unit == 0 || Load32(unit + 380) == kNone || Load32(unit + 16) == kNone || Load16(unit + 582) == 0xFFFF)
                return 0;
            const uint32_t count = frame.Address(0), seats = frame.Address(16);
            Store16(count, 0);
            Call(ctx, base, vehicle_list_seats, WholeOf(ctx, Load32(unit + 16)), seats, count, kMostSeats, 0u);
            for (int32_t i = 0; i < Short(count); ++i)
            {
                const uint32_t seat = seats + uint32_t(i) * 12;
                if ((Load32(Load32(seat + 8)) & kIsNoPassengerSeat) == 0 &&
                    Call(ctx, base, unit_rider_in_seat, Load32(seat), Load16(seat + 4)) == kNone)
                    return 1;
            }
            return 0;
        }
        default: return 0;
    }
})
