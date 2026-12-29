// How creatures know the world around them: the surface on which somebody stands, whom they look at first, which seats are free, what they do next,
// and how fast they may drive.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82088C60, tag_resource_data_get);
H3_GAME_FUNCTION(82099EE0, object_get_lightmap_probe);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(8209F668, object_get_collision_model_info);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820B2258, collision_surface_bsp2d_find);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B48C8, object_find_player_inside);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B6B68, actor_behavior_definition_at);
H3_GAME_FUNCTION(820BB720, vehicle_get_speed_behind_others);
H3_GAME_FUNCTION(820D1468, arc_cosine_clamped);
H3_GAME_FUNCTION(820D4C50, ai_handle_get_actor);
H3_GAME_FUNCTION(82505DD8, ai_reference_contains_squad);
H3_GAME_FUNCTION(8251AEF8, vehicle_seat_get_next_user);
H3_GAME_FUNCTION(8256A538, object_get_level_way_part);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // A creature's knowledge of somebody: a prop {.., +2 state, +6 kind of view, .., +12 clump, +16 the object, +20 its tracking, .., +28 how well it
    // is seen, +29 .., +31 bits, .., +52 distance, +56 how important}. What a whole group knows about somebody is a clump
    constexpr uint32_t kPropSize = 60, kClumpSize = 196, kTrackingSize = 256;

    // An optional number with a sign: 1 only when it is between 0 and 1
    double KeepBetweenZeroAndOne(double value, double zero, double one)
    {
        if (value > zero)
            return value < one ? value : one;
        return zero;
    }

    // Which of the kinds of behaviors is allowed? {.., +4 where it may be used, one bit each, +8 its name, .., +20 the function that starts it}
    constexpr uint32_t kBehaviorCount = 197;
    bool BehaviorIsUsable(uint32_t definition, int32_t behavior)
    {
        if (Load32(definition + 8) == Load32(kBehaviorRound))
            return false;
        const uint32_t needed = Load32(kBehaviorMask);
        if ((Load32(definition + 4) & needed) != needed)
            return false;
        return (Load32(kBehaviorsAllowed + uint32_t(behavior >> 5) * 4) >> (behavior & 31) & 1) != 0;
    }
}

// Finds on which surface for ways somebody is: of the level, of a building that is used several times, or of an object that moves (an
// elevator).
//   In:  r3 part: which part of the level, or -1: that of the object
//        r4 surface: the surface for collisions
//        r5 building: which building, or -1
//        r6 object: which object, or -1
//        r7 key: which part of the object: {node, permutation, region, model}, one byte each
//        r8 place: where
//   Out: r3 = {part of the level, +2 surface}, 2 bytes each, or -1 if there is none
// (name unconfirmed)
H3_REPLACE_INT(820B1F00, pathfinding_surface_find, {
    constexpr uint32_t kEntrySize = 24, kMatrixSize = 52;
    uint32_t part = ctx.r3.u32;
    const uint32_t surface = ctx.r4.u32, building = ctx.r5.u32, object = ctx.r6.u32, key = ctx.r7.u32, place = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    if (object != kNone && int16_t(part) == -1)
        part = uint32_t(int32_t(int8_t(Load8(ObjectEntry(ctx, object) + 4))));

    const auto Find = [&] {
        const int32_t which = int16_t(part);
        if (which == -1)
            return kNone;
        const uint32_t ways = Call(ctx, base, structure_bsp_get_pathfinding_data, part);
        if (ways == 0)
            return kNone;
        uint32_t collision, bases, matrix;  // the shape, where its surfaces begin in the list of ways, and where it stands
        if (object != kNone)
        {
            // {.., +4 how many shapes, +8 the shapes, 24 bytes each {key, .., +8 bases}}
            const int32_t index = int16_t(Call(ctx, base, object_get_level_way_part, object, part));
            if (index < 0 || index >= int32_t(Load32(ways + 60)))
                return kNone;
            const uint32_t entry = Load32(ways + 64) + uint32_t(index) * kEntrySize, shapes = Load32(entry + 8);
            // Find the ways of this part of the object
            uint32_t shape = 0;
            for (int32_t i = 0; shape == 0; ++i)
            {
                if (i >= int32_t(Load32(entry + 4)))
                    return kNone;
                if (Load32(shapes + uint32_t(i) * kEntrySize) == key)
                    shape = shapes + uint32_t(i) * kEntrySize;
            }
            const uint32_t info = frame.Address(16);
            if (!True(Call(ctx, base, object_get_collision_model_info, info, object)))
                return kNone;
            const uint32_t data = Data(ctx, object), node = key & 0xFF, permutation = key >> 8 & 0xFF, region = key >> 16 & 0xFF, model = key >> 24;
            if (node >= uint32_t(Short(data + 314)) / kMatrixSize)
                return kNone;
            const uint32_t regions = Load32(Load32(Load32(info + 8) + 36) + model * 16 + 8);
            // Its shape is in the model, and it stands where the node is now
            collision = Load32(regions + region * 40 + 8) + permutation * 100 + 4;
            if (collision == 0)
                return kNone;
            matrix = data + uint32_t(Short(data + 316)) + node * kMatrixSize;
            bases = shape + 8;
        }
        else if (building != kNone)
        {
            // A building stands several times in the level. Its shape is there only once, its place each time
            const int32_t which3 = int32_t(building);
            if (which3 < 0 || which3 >= int32_t(Load32(ways + 84)))
                return kNone;
            const int32_t index = Short(Load32(ways + 88) + building * 4);
            if (index < 0 || index >= int32_t(Load32(ways + 60)))
                return kNone;
            const uint32_t shapes = Load32(Load32(ways + 64) + uint32_t(index) * kEntrySize + 8);
            const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + uint32_t(which) * 108 + 12));
            if (which3 >= int32_t(Load32(level + 432)))
                return kNone;
            matrix = Load32(level + 436) + building * 120;
            const uint32_t resource = level + 880;
            const uint32_t loaded = Load32(resource + 20) != 0 ? Call(ctx, base, tag_resource_data_get, resource + 12)
                : Load32(resource + 4);
            collision = Load32(loaded + 16) + uint32_t(Short(matrix + 52)) * 184 + 20;
            bases = shapes + 8;
        }
        else
        {
            // The level itself has no place of its own
            collision = Load32(kStructureTable + (TlsSlot(ctx, tls::kThreadIndex) * 64 + uint32_t(which)) * 4);
            if (collision == 0 || surface == kNone)
                return kNone;
            matrix = 0;
            bases = ways + 24;
        }
        // Of a surface for collisions, look for the piece that is right for this place
        return Call(ctx, base, collision_surface_bsp2d_find, ways, collision, surface, bases, place, matrix);
    };
    const uint32_t found = Find() & 0xFFFF;
    return found == 0xFFFF ? kNone : (part & 0xFFFF) << 16 | found;
})

// Works out how important somebody is for a creature: that decides whom it looks at and fights. Those that are near, in front of a friend's gun, or
// that it has already chosen count more. (The parts have weights of 8, 2, 8, 2, 4 and 7: together 31.)
//   In:  r3 creature; r4 what it knows of the other one: its prop
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B3C10, actor_update_prop_importance, {
    constexpr uint32_t kHarmless = 0x820239EF;  // for each posture 20 bytes {(byte) 1 for those who can't fight, such as the injured}
    constexpr uint32_t kNotBehind = 0x40;                          // a bit of the tracking
    constexpr uint32_t kQuarter = 0x82033BC0, kTenth = 0x82022DBC, kTwo = 0x820242D8, kFour = 0x8202A1A4, kEight = 0x82026480;
    const uint32_t handle = ctx.r3.u32, propHandle = ctx.r4.u32;
    GuestFrame frame(ctx, base, 240);
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), two = Real(kTwo);
    const uint32_t prop = TlsElement(ctx, kProps, propHandle, kPropSize), actor = Actor(ctx, handle);
    const uint32_t clump = TlsElement(ctx, tls::kProps, Load32(prop + 12), kClumpSize), tracking = Load32(prop + 20);
    // What is known: of its own if the creature follows it itself, or else what the group knows
    const uint32_t trackingEntry = tracking == kNone ? 0 : Element(TlsSlot(ctx, kTrackings), tracking, kTrackingSize);
    const uint32_t known = tracking == kNone ? clump + 84 : trackingEntry + 4;
    const uint32_t own = trackingEntry == 0 ? 0 : trackingEntry + 116;
    const int32_t view = int8_t(Load8(prop + 6)), seen = int8_t(Load8(prop + 28));
    const uint32_t object = Load32(prop + 16);
    const auto Clamp = [&](double value) { return KeepBetweenZeroAndOne(value, zero, one); };
    const auto Finish = [&](double importance, bool canFight) {
        StoreFloat(prop + 56, importance);
        Store8(prop + 31, canFight ? Load8(prop + 31) | 1 : Load8(prop + 31) & ~1u);
        Store8(prop + 31, Load8(prop + 31) & 0xF7);
        const uint32_t clumpNow = TlsElement(ctx, tls::kProps, Load32(prop + 12), kClumpSize);
        if (Real(clumpNow + 16) < importance)
            StoreFloat(clumpNow + 16, importance);
        return ctx.r3.u32;
    };
    if (Load8(clump + 46) != 0 || seen <= 0)
        return Finish(zero, false);

    // Can the creature fight against it now?
    const uint32_t data = Data(ctx, object);
    bool isOwnVehicle = false;
    if (Load8(data + 154) == 0 && Load32(actor + 20) != kNone)
        isOwnVehicle = Load32(actor + 20) == Call(ctx, base, object_get_lightmap_probe, object);
    const auto CanFight = [&] {
        constexpr uint32_t kStates = 0x42, kFiveSeconds = 0x82024264;
        constexpr uint32_t kFromLevel = 1 << 0 | 1 << 1;  // +155 of an object: where it comes from. 0 and 1: the level itself brought it along
        if (Load8(clump + 43) == 0 || isOwnVehicle || (ShiftBit(uint32_t(int32_t(int8_t(Load8(prop + 2))))) & kStates) == 0)
            return false;
        if (Load8(known + 100) != 0)
        {
            // Lost: only for five seconds
            const uint32_t since = Load32(known + 92);
            if (since == kNone)
                return false;
            const uint32_t clock = TlsSlot(ctx, kGameTime);
            const double ticks = Single(double(Short(clock + 4)));
            if (int32_t(Load32(clock + 12) - since) >= int32_t(objects::TruncateToInt32(Single(ticks * Real(kFiveSeconds) + half))))
                return false;
            if ((ShiftBit(uint32_t(int32_t(int8_t(Load8(data + 155))))) & kFromLevel) != 0)
                return false;
        }
        if (const uint32_t posture = Load32(known + 96); posture != 0 && Load8(kHarmless + posture * 20) != 0)
            return false;
        if (Load8(actor + 903) != 0)
            return true;
        // Creatures of a scene (with a number) fight only among themselves
        if (const uint32_t other = Load32(clump + 36); other != kNone)
            return Load16(actor + 1216) == Load16(Actor(ctx, other) + 1216);
        return Load16(actor + 1216) == 0xFFFF || Load8(actor + 1218) != 0;
    };
    const bool canFight = CanFight();

    double closeness = zero, howSeen = zero, isChosen = zero, danger = zero, aimsAtIt = zero;
    if (canFight)
    {
        // Can it be hit with the hands, or is it the driver of the own vehicle?
        const auto CanBeHit = [&] {
            if (Load8(actor + 7) != 0)
                return zero;
            if (Load8(actor + 902) != 0)
            {
                if (Load32(actor + 904) != Load32(known + 68))
                    return zero;
                const uint32_t body = Data(ctx, Load32(actor + 20)), vehicle = Load32(body + 16);
                const int32_t seat = Short(body + 582);
                if (vehicle == kNone || seat == -1)
                    return half;
                const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676);
                return Call(ctx, base, unit_rider_in_seat, vehicle, Load16(seats + uint32_t(seat) * 228 + 66)) == object ? one : half;
            }
            if (True(Call(ctx, base, actor_has_weapon_that_shoots, handle)))
                return zero;
            double reach = two;
            if (const uint32_t charge = Call(ctx, base, actor_get_charge_properties, handle); charge != 0 && Real(charge + 4) > two)
                reach = Real(charge + 4);
            if (Load32(known + 68) != kNone || True(Call(ctx, base, prop_is_attached, propHandle)) || !(Real(prop + 52) < reach))
                return zero;
            if (seen >= 1 && seen <= 2)
                return one;
            return own == 0 || (Load16(own) & kNotBehind) == 0 ? one : zero;
        };
        closeness = Single(CanBeHit() * Real(kFour));

        // How well does it see it?
        const auto HowWellSeen = [&] {
            constexpr uint32_t kLittle = 0x8202B10C, kSome = 0x82022518, kEnough = 0x82022514, kAimsAway = 0x820008C8, kAims = 0x820018E8;
            if (Load8(known + 100) != 0)
                return Real(kLittle);
            const bool isBusy = Load8(actor + 7) != 0;
            if (((!isBusy && view == 3) || view == 2) && !True(Call(ctx, base, record_object_is_creature, actor)))
                return one;
            if (seen < 1)
                return zero;
            if (isBusy)
                return Real(kSome);
            if (seen > 2)
                return own == 0 || (Load16(own) & kNotBehind) != 0 ? Real(kLittle) : Real(kSome);
            // The nearer the better, up to four units
            double near = zero;
            if (Real(prop + 52) < Real(kFour))
            {
                const double part = Single(Real(prop + 52) * Real(kQuarter));
                near = Single(-(part * part - one));
            }
            double least = Real(kEnough);
            if (view == 1)
                least = own != 0 && int8_t(Load8(own + 52)) <= 1 ? Real(kAims) : Real(kAimsAway);
            return least > near ? least : near;
        };
        howSeen = Single(HowWellSeen() * Real(0x820397E8));  // 7

        // It is the one that the creature has chosen already
        if (propHandle == Load32(actor + 1196) && Load8(known + 100) == 0)
        {
            if ((Load16(actor + 1188) >> 2 & 1) == 0)
                isChosen = seen >= 1 && seen <= 2 ? one : half;
            else
                isChosen = Real(kTenth);
        }
        isChosen = Single(isChosen * two);
        if (own != 0)
            danger = Clamp(Single(Real(own + 68) * Real(kTenth)));
        danger = Single(danger * two);
    }

    // The nearer the more important
    const bool isCreature = True(Call(ctx, base, record_object_is_creature, actor));
    const double distance = Real(prop + 52);
    const double nearness = isCreature ? Single(Real(0x82000960) / Single(distance * Real(0x8203AA48) + one))
                                       : Single(one / Single(distance * Real(kTenth) + one));
    const double nearPart = Single(Clamp(nearness) * Real(kEight));
    if (canFight)
    {
        // Was it told to fight just this one?
        const auto IsWanted = [&] {
            const uint32_t wanted = Load32(actor + 1192), other = Load32(clump + 36);
            if (wanted == kNone || other == kNone)
                return false;
            switch (wanted >> 29)
            {
            case 1:
            case 2:
            case 5:
            {
                const uint32_t squad = Load32(Actor(ctx, other) + 48);
                ctx.r3.u64 = squad != kNone ? Call(ctx, base, ai_reference_contains_squad, squad, wanted) : 0;
                break;
            }
            case 3:
            case 4:
                ctx.r3.u64 = Call(ctx, base, ai_handle_get_actor, wanted) == other ? 1 : 0;
                break;
            default:
                ctx.r3.u64 = 0;
                break;
            }
            return True(ctx.r3.u32);  // (the answer also stays in r3, as in the original)
        };
        // Does the player with whom it rides look at it?
        const auto IsInPlayersView = [&] {
            constexpr uint32_t kHundred = 0x82022BA4, kFifty = 0x82033B90, kPerFifty = 0x82035544;
            const uint32_t vehicle = Load32(actor + 904), found = frame.Address(0), way = frame.Address(0);
            if (!(distance < Real(kHundred)))
                return zero;
            if (vehicle == kNone)
            {
                ctx.r3.u64 = vehicle;  // stays there, as in the original
                return zero;
            }

            Call(ctx, base, object_find_player_inside, vehicle, found, 0u);
            if (Load32(found) == kNone)
                return zero;
            const uint32_t player = Data(ctx, Load32(found));
            if (True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), Load32(player + 376))))
                return zero;
            if (own != 0)
                Copy(way, own + 40, 12);
            else
            {
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(way + axis, Single(Real(known + 4 + axis) - Real(actor + 856 + axis)));
                Call(ctx, base, vector3d_normalize, way);
            }
            const Vector to = ReadVector(way), looks = ReadVector(player + 400);
            const double ahead = Single(to.x * looks.x + Single(looks.z * to.z + Single(looks.y * to.y)));
            double part = ahead < zero ? zero : ahead;
            if (Real(prop + 52) > Real(kFifty))
            {
                const double farther = Single(Real(prop + 52) - Real(kFifty));
                part = Single(Single(-(farther * Real(kPerFifty) - one)) * part);
            }
            return Clamp(part);
        };
        if (Load8(known + 108) != 0 || IsWanted())
            aimsAtIt = one;
        else if (Load8(clump + 45) == 0)
            aimsAtIt = IsInPlayersView();
        else
            aimsAtIt = Real(0x82022838);  // 0.05
        if (const int32_t group = Short(actor + 1190); group != -1 && Short(clump + 40) == group && !(aimsAtIt > half))
            aimsAtIt = half;
        aimsAtIt = Single(aimsAtIt * Real(kEight));
    }
    const double sum = Single(Single(Single(Single(Single(nearPart + danger) + aimsAtIt) + isChosen) + closeness) + howSeen);
    return Finish(Single(sum * Real(0x82000B9C)), canFight && (Load8(prop + 2) == 1 || Load8(prop + 29) != 0));
})

// Is a seat of a vehicle (or a thing that somebody wants to use) taken for a creature? A seat is also taken when a player of its side stands next to
// it and wants to get in, when somebody sits there, or when another creature is on its way to it.
//   In:  r3 creature, or -1; r4 vehicle; r5 which seat; r6 the creature's side
//   Out: r3 (bool) it is taken
// (name unconfirmed)
H3_REPLACE_INT(820B5A38, vehicle_seat_is_taken, {
    constexpr uint32_t kViewSize = 44, kViewCount = 4, kPlayerSize = 880, kCampaign = 1, kVehicle = 1;
    constexpr int32_t kSeatCount = 64, kIsNear = 3;  // how far it is on its way to the seat
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, side = ctx.r6.u32, seatValue = ctx.r5.u32;
    const int32_t seat = ctx.r5.s16;
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, vehicle);
    if ((Load32(data + 276) >> 2 & 1) != 0)
        return 1;  // it is destroyed
    const auto IsSeatOfVehicle = [&] { return seat >= 0 && seat < kSeatCount && Load8(ObjectEntry(ctx, vehicle) + 3) == kVehicle; };
    const uint32_t rider = IsSeatOfVehicle() ? Call(ctx, base, unit_rider_in_seat, vehicle, seatValue) : kNone;

    // The players' friends leave the seat to a player
    const bool isCampaign = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign;
    if (!isCampaign || !True(Call(ctx, base, teams_are_enemies, side, 1u)))
    {
        for (uint32_t i = 0; i < kViewCount; ++i)
        {
            const uint32_t view = TlsSlot(ctx, tls::kAiPlayerStates) + i * kViewSize, player = Load32(view);
            if (player == kNone || Load32(view + 4) != vehicle || Short(view + 8) != seat || Short(view + 10) <= 0)
                continue;
            if (!True(Call(ctx, base, teams_are_enemies, side, Load32(TlsElement(ctx, kPlayers, player, kPlayerSize) + 312))))
                return 1;
        }
        if (rider != kNone && Load32(Data(ctx, rider) + 380) != kNone)
            return 1;
    }

    // Does the creature go there already?
    const uint32_t actor = handle == kNone ? 0 : Actor(ctx, handle);
    const uint32_t unit = actor == 0 ? kNone : Load32(actor + 20);
    const auto GoesThere = [&] { return actor != 0 && Short(actor + 1374) == seat && Load32(actor + 1364) == vehicle; };
    if (GoesThere() && Short(actor + 1376) >= kIsNear && (Load16(actor + 1372) & 4) != 0)
        return 0;
    if (IsSeatOfVehicle())
    {
        const bool isReserved = (Load32(data + uint32_t((seat >> 5) + 324) * 4) >> (seat & 31) & 1) != 0;
        if (isReserved && !GoesThere())
            return 1;
        const uint32_t other = Call(ctx, base, vehicle_seat_get_next_user, vehicle, uint32_t(seat), side);
        if (rider != kNone && rider != unit)
            return 1;
        if (other != kNone && other != handle && Short(Actor(ctx, other) + 1376) >= kIsNear)
            return 1;
    }
    // Didn't it work there a moment ago?
    return actor != 0 && Short(actor + 1396) > 0 && Load32(actor + 1388) == vehicle && Short(actor + 1392) == seat ? 1 : 0;
})

// What a creature does is made of several levels: a behavior, and in it a more exact one, and so on. When the one on a level has just
// begun, this lets it choose the one on the next level.
//   In:  r3 handle: the creature
//        r4 level: which level (2 bytes)
//        r6 out: where to put the behavior that was chosen, or -1 (2 bytes)
//   Out: r3 = its number, -1 if there is none, -2 if there was no choice, -3 if the present one shall be kept
// (name unconfirmed)
H3_REPLACE_INT(820B6938, actor_choose_next_behavior, {
    constexpr uint32_t kHasBegun = 1, kHasChosen = 2, kLevels = 628, kFirstLevel = 116;  // {behavior, +2 the next one, +4 state, ..}
    enum : int32_t { kNothing = -1, kNoChoice = -2, kKeepsNext = -3 };
    const uint32_t handle = ctx.r3.u32, out = ctx.r6.u32, actor = Actor(ctx, handle);
    const int32_t level = ctx.r4.s16;
    GuestFrame frame(ctx, base, 96);
    const auto LevelAt = [&](int32_t which) {
        return which >= 0 && which < 8 ? actor + uint32_t(Short(actor + kLevels + uint32_t(which) * 2)) + kFirstLevel : 0;
    };
    const uint32_t present = LevelAt(level);
    // It has chosen already
    if (Load16(present + 4) != kHasBegun)
    {
        Store16(out, 0xFFFF);
        return kNone;
    }
    const auto HasNone = [&] {
        Store16(present + 2, 0xFFFF);
        Store16(out, 0xFFFF);
        return kNone;
    };
    const int32_t nextLevel = int16_t(level + 1);
    const uint32_t next = LevelAt(nextLevel);
    const int32_t behavior = Short(next);
    if (behavior < 0 || behavior >= int32_t(kBehaviorCount))
        return HasNone();
    const uint32_t definition = Call(ctx, base, actor_behavior_definition_at, actor, uint32_t(nextLevel));
    if (definition == 0 || !BehaviorIsUsable(definition, behavior))
        return HasNone();

    // Each behavior can have a function that chooses the next one
    const uint32_t choose = Load32(definition + 20);
    const uint32_t answer = choose != 0 ? CallIndirect(ctx, base, choose, handle, next) : uint32_t(kNoChoice);
    const int32_t chosen = int16_t(answer);
    if (chosen == kNoChoice)
    {
        Store16(out, Load16(next));
        return answer;
    }
    // Only once
    Store16(present + 4, kHasChosen);
    if (chosen >= 0 && chosen < int32_t(kBehaviorCount))
    {
        if (!BehaviorIsUsable(Load32(kBehaviorTable + uint32_t(chosen) * 12), chosen))
            return HasNone();
        Store16(out, answer);
        return answer;
    }
    HasNone();
    return chosen == kKeepsNext ? answer : kNone;
})

// Works out how fast a creature drives now: slower in front of a corner, when it turns, near its goal and behind other vehicles.
//   In:  r3 handle: the creature
//        r4 vehicle: its vehicle
//        r5 place: where it is
//        r6 the passed on
//        r7 goes: in which direction it goes
//        r8 wants: in which direction it wants to go
//        r9 after: the direction after the next point, or 0
//        f1 distance: how far that point is
//        on the stack noCorners: 1 if corners don't matter (1 byte)
//   Out: f1 = its speed, 1 is the usual one
// (name unconfirmed)
H3_REPLACE_FLOAT(820BB3B0, actor_get_driving_speed, {
    constexpr uint32_t kTwo = 0x820242D8, kThird = 0x820008D8, kPerPi = 0x820008D4, kMinusOne = 0x82032938;
    // How the vehicle is driven {.., +36 and +44 distances, .., +108 slowest near the goal, +112 slowest in a corner, +116 slowest when it turns}
    const uint32_t handle = ctx.r3.u32, vehicle = ctx.r4.u32, place = ctx.r5.u32, passedOn = ctx.r6.u32, goes = ctx.r7.u32, wants = ctx.r8.u32,
                   after = ctx.r9.u32;
    const bool noCorners = Load8(ctx.r1.u32 + 87) != 0;
    const double distance = ctx.f1.f64;
    GuestFrame frame(ctx, base, 240);
    ppc::FlushModeOff flushModeOff(ctx);
    const double one = Real(kOne), zero = Real(kZero), two = Real(kTwo);
    const uint32_t data = Data(ctx, vehicle), actor = Actor(ctx, handle);
    const uint32_t driving = Call(ctx, base, actor_get_vehicle_properties, handle, Load32(data));

    double wanted = one;  // what a script has asked for
    if (Load8(actor + 1631) != 0 && Real(actor + 1632) != zero)
        wanted = Real(actor + 1632);

    double turn = one, side = one;
    if (!noCorners)
    {
        // The more it has to turn, the slower
        const double x = Real(wants), y = Real(wants + 4), slowest = Real(driving + 116);
        const double ahead = Single(Real(goes + 4) * y + Single(Real(goes) * x));
        turn = Single(Single(one - slowest) * (ahead > zero ? ahead : zero) + slowest);
        if (Load8(data + 154) == 1)
        {
            // On wheels: by the way it moves now
            const uint32_t moves = frame.Address(16);
            Store64(moves, Load64(data + 120));
            Call(ctx, base, vector2d_normalize, moves);
            side = Single(Single(Single(y * Real(moves + 4) + Single(x * Real(moves))) + two) * Real(kThird));
        }
    }

    // In front of a corner
    const double brakes = Real(driving + 44);
    double corner = one;
    if (const double twice = Single(brakes * two); after != 0 && distance < twice)
    {
        const double slowest = Real(driving + 112);
        double cosine = Single(Real(wants + 4) * Real(after + 4) + Single(Real(wants) * Real(after)));
        if (cosine > Real(kMinusOne))
        {
            if (!(cosine < one))
                cosine = 1.0;
        }
        else
            cosine = -1.0;
        ctx.f1.f64 = Single(cosine);
        Call(ctx, base, arc_cosine_clamped);
        double angle = Single(ctx.f1.f64 * Real(kPerPi));
        if (angle > one)
            angle = one;
        const double straight = Single(one - angle);
        const double through = Single(Single(Single(one - slowest) * straight) * straight + slowest);
        corner = Single(Single(Single(Single(distance * distance) * Single(one - through)) / Single(twice * twice)) + through);
    }

    // Near its goal, and behind others
    const auto HasGoal = [&] { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; };
    double most = one, others = one;
    if (HasGoal())
    {
        const bool hasOwnSpeed = (Load16(actor + 1726) >> 2 & 1) != 0;
        const double x = Single(Real(actor + 1856) - Real(place)), y = Single(Real(actor + 1860) - Real(place + 4));
        const auto SlowDown = [&](double away, double slowest) {
            if (away < brakes)
                most = Single(Single(Single(one - slowest) / brakes) * away + slowest);
        };
        if (hasOwnSpeed)
        {
            if (const double atGoal = Real(actor + 1756); atGoal != zero)
                SlowDown(Single(std::sqrt(Single(x * x + Single(y * y)))), Single(atGoal / wanted));
        }
        else
            SlowDown(Single(std::sqrt(Single(y * y + Single(x * x)))), Real(driving + 108));
    }
    if (HasGoal())
    {
        Store32(frame.Address(12), 0);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = Real(driving + 36);
        ctx.f2.f64 = Real(driving + 44);
        ctx.f3.f64 = two;
        ctx.f4.f64 = two;
        Call(ctx, base, vehicle_get_speed_behind_others, handle, vehicle, 0u, 0u, 0u, 0u, passedOn);
        others = ctx.f1.f64;
    }
    // The slowest of them all
    double speed = corner > most ? most : corner;
    if (!(turn > speed))
        speed = turn;
    if (speed > others)
        speed = others;
    return Single(Single(speed * side) * wanted);
})
