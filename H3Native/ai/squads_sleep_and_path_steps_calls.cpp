// Groups of AI characters: placing them, counting them, letting them sleep far away from the players. And characters that charge, use their
// equipment, get back to where they belong when nobody sees it, and the way that comes out of a search for one.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/string_names.h"
#include "types/variables_levels.h"
#include "types/way_links.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AACA8, game_get_difficulty);
H3_GAME_FUNCTION(820ADB80, actor_has_free_unit);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B3780, actor_can_search);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4838, record_object_is_creature);
H3_GAME_FUNCTION(820B57F0, objective_task_get);
H3_GAME_FUNCTION(820BF368, unit_get_head_position);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820C8A60, map_place_find_on_ground);
H3_GAME_FUNCTION(820CBA08, firing_places_begin);
H3_GAME_FUNCTION(820CBDB0, ai_group_iterator_next);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(820E32F8, object_restart_physics);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8211BDE8, actor_collect_firing_points);
H3_GAME_FUNCTION(8211EAC8, destination_initialize);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(8235A5E8, equipment_use);
H3_GAME_FUNCTION(824F8BD8, actor_arc_is_free);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(825008B8, actor_is_in_marked_part);
H3_GAME_FUNCTION(82502F20, actor_set_active_camouflage);
H3_GAME_FUNCTION(8250B490, actor_change_form);
H3_GAME_FUNCTION(8250B6E8, actor_may_change_form);
H3_GAME_FUNCTION(82529508, path_cross_edge);
H3_GAME_FUNCTION(82548C30, actor_area_is_closer_to);
H3_GAME_FUNCTION(8254A780, vehicle_find_free_seat);
H3_GAME_FUNCTION(8254AAE8, squad_place);
H3_GAME_FUNCTION(8254B578, squad_place_group);
H3_GAME_FUNCTION(8254D740, squad_wake_up);
H3_GAME_FUNCTION(8254D880, squad_let_sleep);
H3_GAME_FUNCTION(8254E000, squad_follow_player);
H3_GAME_FUNCTION(8254F518, actor_switch_berserk_weapon);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(825618E8, actor_has_firing_position_near);
H3_GAME_FUNCTION(82561BB8, places_add_moving_cover);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    namespace behaviors = h3::native::behaviors;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176;
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kFour = 0x8202A1A4, kFive = 0x82024264, kFifteen = 0x82022BBC;
    constexpr uint32_t kOneAndHalf = 0x82026484, k45Degrees = 0x82029244;
    constexpr uint32_t kNoneShort = 0xFFFF;

    // How many ticks a time is, rounded
    int32_t TicksOf(const PPCContext& ctx, double seconds)
    {
        const double perSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return int32_t(ppc::Fctiwz(Single(perSecond * seconds + Real(kHalf))));
    }

    // Is a bit set that belongs to this level of difficulty?
    bool IsForDifficulty(PPCContext& ctx, uint8_t* base, int32_t mask)
    {
        return (ShiftBit(uint32_t(int32_t(int16_t(Call(ctx, base, game_get_difficulty))))) & uint32_t(mask)) != 0;
    }

    // Does an actor walk along a path?
    bool IsOnPath(uint32_t actor) { return Load8(actor + 1836) != 0 && Load16(actor + 1828) == 1; }

    // The square of a vector's length. The game adds the parts in this order
    double SquareSum(double x, double y, double z) { return Single(x * x + Single(z * z + Single(y * y))); }

    // A search for a way {+0 how wide the character is, +12 the begin, +180 the places that it has looked at, 68 bytes each}. A place:
    // {+2 the one before, +8 part of the level and sector, +16 how one gets there, +18 and +20 over which edge, +24 where, +62 its step}
    uint32_t PlaceOf(uint32_t search, uint32_t which) { return search + 180 + uint32_t(int32_t(int16_t(which))) * 68; }
    bool HasSector(uint32_t sector) { return Load16(sector) != kNoneShort || Load16(sector + 2) != kNoneShort; }
}

// An actor that must not leave its area stays at the edge of it (its "perimeter") while its enemy is outside. This tells whether it goes on
// with that. It is over when it could reach the enemy again; when it has waited there too long, it takes cover or becomes furious.
//   In:  r3 handle: the actor: {.., +4 its kind, .., +60 has to stay in its area, .., +834 is furious, .., +1196 its enemy}
//        r4 state: what this behavior remembers: {.., +36 ticks until it looks for cover again, .., +40 how long it hasn't got nearer}
//   Out: r3 = -2 while it goes on, -1 when it is over, or 66: it has to save itself
// (name from the game's own list of behaviors: "perimeter")
H3_REPLACE_INT(825491B0, behavior_perimeter_check, {
    constexpr uint32_t kLooksForCover = 0x700000, kNeverImpatient = 0x780E00;  // kinds of actors, one bit each
    constexpr uint32_t kSwitches = 0x8315FBB8, kMayUseCover = 1 << 7;
    constexpr uint32_t kThreeQuarters = 0x82022B14, kEight = 0x82026480;
    const uint32_t handle = ctx.r3.u32, state = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t charge = Call(ctx, base, actor_get_charge_properties, handle);
    const uint32_t knownId = Load32(actor + 1196), known = TlsElement(ctx, kProps, knownId, 60);
    const uint32_t kind = ShiftBit(uint32_t(Short(actor + 4)));
    // A value of the tag, if it is set there
    const auto Setting = [&](uint32_t properties, uint32_t offset, uint32_t otherwise) {
        return properties != 0 && Real(properties + offset) > Real(kZero) ? Real(properties + offset) : Real(otherwise);
    };
    const auto WhenFurious = [&](double distance) { return Load8(actor + 834) != 0 ? Single(distance * Real(kThree)) : distance; };
    const auto Distance = [&] { return Real(known + 52); };

    // Flood that carries a weapon: is there cover near?
    if ((Load32(kSwitches) & kMayUseCover) != 0 && Short(state + 36) <= 0 &&
        !True(Call(ctx, base, unit_has_active_stimulus, Load32(actor + 20))) && (kind & kLooksForCover) != 0)
    {
        const uint32_t first = Byte(known + 30) >= 16 ? 0 : 2;  // the enemy has seen it, or not
        Store16(state + 36, ToWhole(Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) + Real(kHalf))));
        for (const uint32_t how : { first, 2 - first })
            if (True(Call(ctx, base, actor_may_change_form, handle, 0u, how)))
            {
                Call(ctx, base, actor_change_form, handle, how, 0u, 0u);
                return behaviors::kIsOver;
            }
    }

    uint32_t answer = behaviors::kGoOn;
    if (!True(Call(ctx, base, prop_is_attached, knownId)))
        if (Distance() < Single(WhenFurious(Setting(charge, 104, kFour)) * Real(kThreeQuarters)))
            answer = behaviors::kIsOver;
    if (answer == behaviors::kGoOn && Load8(actor + 60) != 0 && !True(Call(ctx, base, prop_is_attached, knownId)))
    {
        // It mustn't go too far away from its area
        const uint32_t place = Call(ctx, base, prop_reference_position, known);
        if (HasSector(place + 72))
        {
            ctx.f1.f64 = WhenFurious(Setting(charge, 100, kFive));
            ctx.f2.f64 = Real(kZero);
            if (True(Call(ctx, base, actor_has_firing_position_near, handle, place + 76, Load32(place + 72))))
                return behaviors::kIsOver;
            ctx.f1.f64 = Real(kOne);
            if (True(Call(ctx, base, actor_area_is_closer_to, handle, place + 4)))
                return behaviors::kIsOver;
        }
    }
    if ((kind & kNeverImpatient) != 0)
        return answer;

    const int32_t waited = Short(state + 40);
    if ((IsOnPath(actor) && waited <= 0) || Load8(known + 6) != 3)
    {
        if (waited > 0)
            Store16(state + 40, uint32_t(waited - 1));
        return answer;
    }
    // It sees the enemy, but can't get there
    Store16(state + 40, uint32_t(waited + 2));
    if (Short(state + 40) <= TicksOf(ctx, Setting(charge, 108, kTwo)) * 2)
        return answer;
    const uint32_t chargeNow = Call(ctx, base, actor_get_charge_properties, handle);
    double near = Real(kEight);
    if (chargeNow != 0 && Real(chargeNow + 104) > Real(kZero))
        near = Single(Real(chargeNow + 104) * Real(kOneAndHalf));
    if (!(Distance() < near))
        return behaviors::kSelfPreservation;
    Call(ctx, base, actor_switch_berserk_weapon, handle, 1u, 0u);
    return behaviors::kIsOver;
})

// Lets an actor use its equipment, such as a bubble shield, between itself and an enemy whom it sees well.
//   In:  r3 handle: the actor
//        r4 how: 0 throws it to the enemy, 1 drops it in front of the actor (2 bytes)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82549BD0, actor_use_equipment, {
    constexpr uint32_t kPerson = 1, kSeesWell = 5, kIsThrown = 2, kEquipmentTag = 0x65716970;  // "eqip"
    constexpr uint32_t kHasRange = 1 << 2, kUsesEquipment = 1 << 30;
    constexpr uint32_t kCosine30 = 0x82022160, kFastest = 0x820397E8, kABitMore = 0x82035544;  // 0.866, 7, 0.02
    const uint32_t handle = ctx.r3.u32, how = ctx.r4.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t enemy = Load32(actor + 1196), unit = Load32(actor + 20);
    // It must have an enemy, and its body must have time for it
    if (Load8(actor + 60) == 0 || enemy == kNone || True(Call(ctx, base, unit_has_active_stimulus, unit)))
        return ctx.r3.u32;
    const uint32_t seen = Call(ctx, base, prop_reference_get_visibility_record, enemy), known = TlsElement(ctx, kProps, enemy, 60);
    const uint32_t equipment = Load32(Data(ctx, unit) + 640);
    if (seen == 0 || Load8(known + 2) != kPerson || Short(seen + 2) < int32_t(kSeesWell) || equipment == kNone)
        return ctx.r3.u32;
    // Is it a kind that can be used like that?
    const uint32_t equipmentData = Data(ctx, equipment), tag = Load32(equipmentData);
    for (uint32_t i = 0;; ++i)
    {
        const uint32_t type = Call(ctx, base, equipment_definition_get_type, tag, i);
        if (type == kNone)
            return ctx.r3.u32;
        if (type == kIsThrown)
            break;
    }

    // Where was the enemy seen? The direction there, without the height
    const uint32_t target = frame.Address(64), way = frame.Address(80), head = frame.Address(96), place = frame.Address(112);
    Copy(place, seen + 24, 16);
    Call(ctx, base, ai_point_get_world_position, place, target);
    const double x = Real(target), y = Real(target + 4);
    StoreFloat(way, Single(x - Real(actor + 856)));
    StoreFloat(way + 4, Single(y - Real(actor + 860)));
    StoreFloat(way + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, way);
    if (!(ctx.f1.f64 > Real(kZero)))
        return ctx.r3.u32;
    // Only if it looks there
    const double wayX = Real(way), wayY = Real(way + 4), wayZ = Real(way + 8);
    const double upAndSide = Single(Real(actor + 944) * wayY + Single(Real(actor + 948) * wayZ));
    if (!(Single(Real(actor + 940) * wayX + upAndSide) > Real(kCosine30)))
        return ctx.r3.u32;

    double distance = Real(kZero), range = Real(kLargest);
    const uint32_t kind = uint32_t(int32_t(int16_t(how)));
    if (kind == 0)
    {
        // Two units in front of the enemy
        StoreFloat(target + 4, Single(ppc::Fnmsub(wayY, Real(kTwo), y)));
        StoreFloat(target + 8, Single(ppc::Fnmsub(wayZ, Real(kTwo), Real(target + 8))));
        StoreFloat(target, Single(ppc::Fnmsub(wayX, Real(kTwo), x)));
        distance = Real(known + 52);
    }
    else if (kind == 1)
    {
        StoreFloat(target, Single(Real(actor + 856) + wayX));
        StoreFloat(target + 4, Single(Real(actor + 860) + wayY));
        StoreFloat(target + 8, Single(Real(actor + 864) + wayZ));
    }
    if (kind <= 1)
    {
        Store16(place + 14, kNoneShort);
        Copy(place, target, 12);
    }
    const uint32_t spawned = Load32(Load32(TagData(tag) + 480) + 12);
    // The equipment makes an object, such as the shield. Its tag can say how far away that may be
    if (spawned != kNone)
    {
        const uint32_t tagKind = uint32_t(Short(Load32(kTagAddresses) + uint32_t(int32_t(int16_t(spawned))) * 8));
        if (Load32(Load32(Load32(kTagTable) + 4) + tagKind * 16) == kEquipmentTag && (Load16(TagData(spawned) + 438) & kHasRange) != 0)
            range = Real(TagData(spawned) + 444);
    }

    bool isPossible = true;
    if (distance > range)
    {
        // Too far to drop it: can it be thrown there? First how fast it has to be, then with a little more than that
        isPossible = false;
        const uint32_t rise = frame.Address(48), speedAt = frame.Address(52), time = frame.Address(56);
        const auto Aim = [&](double speed, uint32_t neededAt) {
            Store32(frame.Address(44), 0);
            Store32(frame.Address(36), 0);
            Store32(frame.Address(28), 0);
            Store32(frame.Address(20), rise);
            Store32(frame.Address(12), time);
            Store32(frame.Address(4), way);
            ctx.f1.f64 = speed;
            ctx.f2.f64 = Real(kOne);
            return True(Call(ctx, base, aim_with_gravity, ctx.r3.u32, ctx.r4.u32, head, target, neededAt, 0u, 0u, 0u));
        };
        Call(ctx, base, unit_get_head_position, unit, head);
        Aim(Real(kFastest), speedAt);
        if (Real(speedAt) < Real(kFastest))
        {
            const double speed = Single(Real(speedAt) + Real(kABitMore));
            if (Aim(speed, 0))
            {
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(target + i, Single(Real(way + i) * speed));
                ctx.f1.f64 = Real(rise);
                ctx.f2.f64 = -Real(TlsSlot(ctx, tls::kPhysicsConstants));
                isPossible = True(Call(ctx, base, actor_arc_is_free, handle, head, ctx.r5.u32, target, ctx.r7.u32, Load32(known + 16), 0u));
            }
        }
    }
    // Use it. The body gets the place from the actor
    if (!isPossible)
        return ctx.r3.u32;
    const uint32_t ownUnit = Load32(actor + 20), equipmentNow = Load32(Data(ctx, ownUnit) + 640);
    if (equipmentNow == kNone)
        return 0;
    if (True(Call(ctx, base, equipment_use, equipmentNow, ownUnit)))
    {
        Store32(actor + 1720, Load32(actor + 1720) | kUsesEquipment);
        Copy(actor + 2544, place, 16);
    }
    return ctx.r3.u32;
})

// Finds a free seat for a character that the level's makers want to place in a vehicle: the best one in all vehicles of that kind.
//   In:  r3 which: which entry of the level's list of vehicles (2 bytes)
//        r4 wanted: which kind of seat (2 bytes)
//        r5 first: the first vehicle
//        r6 seatTo: where to put the seat (2 bytes)
//   Out: r3 = the vehicle, or -1
// (name unconfirmed)
H3_REPLACE_INT(8254A8F8, vehicle_find_seat_to_place, {
    constexpr int32_t kNoSeat = 3, kOnFoot = 6;
    const uint32_t which = ctx.r3.u32, wanted = ctx.r4.u32, first = ctx.r5.u32, seatTo = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    // Not everybody is to sit
    if (int16_t(wanted) == kNoSeat || int16_t(wanted) == kOnFoot || first == kNone)
        return kNone;
    const uint32_t rankAt = frame.Address(0), objectAt = frame.Address(4);
    const uint32_t entry = Load32(Load32(kScenario) + 252) + uint32_t(int32_t(int16_t(which))) * 48;
    uint32_t best = kNone, bestSeat = 0;
    int32_t bestRank = 0x7FFF;
    // The vehicles hang on each other in a chain. Only those of the right kind count
    for (uint32_t vehicle = first; vehicle != kNone;)
    {
        const uint32_t data = Data(ctx, vehicle);
        if (Load32(entry + 12) == Load32(data))
        {
            Store16(rankAt, 0);
            Store32(objectAt, kNone);
            const uint32_t seat = Call(ctx, base, vehicle_find_free_seat, vehicle, wanted, objectAt, rankAt);
            // The smaller this number, the better the seat. 0 can't be beaten
            if (int16_t(seat) != -1 && Short(rankAt) < bestRank)
            {
                best = Load32(objectAt);
                bestSeat = seat;
                bestRank = Short(rankAt);
                if (bestRank == 0)
                    break;
            }
        }
        vehicle = Load32(data + 1284);
    }
    if (best != kNone)
        Store16(seatTo, bestSeat);
    return best;
})

// Places a squad that the level's makers have prepared, or some of its characters. If only a number is given they are taken by chance:
// first from places that must be used, then from others, then from any.
//   In:  r3 the squad
//        r4 group: which group of it, or -1 (2 bytes)
//        r5 place: which place there, or -1 (2 bytes)
//        r6: how many, or -1 for all (2 bytes)
//        r7 how: handed on
//        r8 more: handed on
//        r9 always: 1 to place them even if somebody sees it
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254AFF0, squad_place_members, {
    constexpr uint32_t kGroupSize = 96, kPlaceSize = 136, kMostGroups = 16, kIsImportant = 1 << 2;
    const uint32_t squad = ctx.r3.u32, group = ctx.r4.u32, place = ctx.r5.u32, how = ctx.r7.u32, more = ctx.r8.u32, always = ctx.r9.u32;
    int32_t count = int16_t(ctx.r6.u32);
    Store8(ctx.r1.u32 + 71, always);  // as the original does
    GuestFrame frame(ctx, base, 288);
    // Only while the AI is switched on
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return squad;
    const uint32_t doneAt = frame.Address(0), definition = Load32(Load32(kScenario) + 912) + (squad & 0xFFFF) * 64;
    Store8(doneAt, 1);
    bool isAllDone = true;
    // Places some of a group, and notes whether that could be done at once
    const auto PlaceGroup = [&](uint32_t which, uint32_t inPlace, uint32_t members) {
        const uint32_t placed = Call(ctx, base, squad_place_group, squad, which, inPlace, members, how, more, always & 0xFF, doneAt);
        isAllDone = isAllDone && Load8(doneAt) != 0;
        return placed;
    };
    const auto Groups = [&] { return int32_t(Load32(definition + 48)); };
    // The caller has said exactly which one
    if (int16_t(group) != -1 && int16_t(place) != -1)
    {
        if (int16_t(group) >= 0 && int16_t(group) < Groups())
            PlaceGroup(group, place, ctx.r6.u32);
    }
    else
    {
        // How many places each group has: such that must be used, others, and both
        int16_t important[kMostGroups] = {}, others[kMostGroups] = {}, all[kMostGroups] = {}, chosen[kMostGroups] = {};
        bool isClosed[kMostGroups] = {};
        const int32_t groups = Groups();
        for (int32_t i = 0; i < groups; ++i)
            if (const int32_t mask = Short(Load32(definition + 52) + uint32_t(i) * kGroupSize); mask > 0)
                // Some groups are only there if the game is easy, or hard
                isClosed[i] = !IsForDifficulty(ctx, base, mask);
        if (count != -1)
        {
            // Count the places. They, too, can depend on the difficulty
            int32_t sum = 0, sumImportant = 0;
            for (int32_t i = 0; i < groups; ++i)
            {
                if (isClosed[i])
                    continue;
                const uint32_t entry = Load32(definition + 52) + uint32_t(i) * kGroupSize;
                const int32_t places = int32_t(Load32(entry + 84));
                for (int32_t k = 0; k < places; ++k)
                {
                    const uint32_t one = Load32(entry + 88) + uint32_t(k) * kPlaceSize;
                    if (const int32_t mask = Short(one); mask != 0 && !IsForDifficulty(ctx, base, mask))
                        continue;
                    ++all[i];
                    if ((Load32(one + 36) & kIsImportant) != 0)
                        ++important[i];
                }
                others[i] = int16_t(all[i] - important[i]);
                sum = int16_t(sum + all[i]);
                sumImportant = int16_t(sumImportant + important[i]);
            }
            int32_t sumOthers = int16_t(sum - sumImportant);
            for (int32_t placed = 0; placed < count;)
            {
                // Choose the places one by one: a number by chance, and then the group in which this number is
                int16_t* const from = sumImportant > 0 ? important : sumOthers > 0 ? others : all;
                int32_t& left = sumImportant > 0 ? sumImportant : sumOthers > 0 ? sumOthers : sum;
                if (left <= 0)
                    break;
                const int32_t chance = int16_t(NextRandomBelow(TlsSlot(ctx, kRandomSeed), left));
                int32_t passed = 0;
                for (int32_t i = 0; i < Groups(); ++i)
                {
                    passed = int16_t(passed + from[i]);
                    if (passed <= chance)
                        continue;
                    ++placed;
                    ++chosen[i];
                    if (from != all)
                    {
                        --from[i];
                        --left;
                    }
                    break;
                }
            }
        }
        for (int32_t i = 0; i < Groups(); ++i)
        {
            // Now place them
            if (isClosed[i] || (count != -1 && chosen[i] <= 0))
                continue;
            const uint32_t placed = PlaceGroup(uint32_t(i), kNone, count == -1 ? kNone : uint32_t(int32_t(chosen[i])));
            if (count == -1)
                continue;
            count = int16_t(uint32_t(count) - placed);
            if (count <= 0)
                break;
        }
    }
    // Some have to wait, perhaps because a player is looking. The squad tries it again later
    if (!isAllDone)
        Call(ctx, base, squad_place, squad);
    return ctx.r3.u32;
})

// Lets AI characters sleep in parts of the level that no player sees, and wakes them up when a player comes near.
//   In:  nothing
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254BF90, ai_update_who_sleeps, {
    // Bits of a squad {+2 bits, +16 how many members, +48 ticks until it sleeps, +124 .., +128 ticks for which nobody saw it}
    constexpr uint32_t kIsAwake = 1 << 7, kStaysAwake = 1 << 9;
    constexpr uint32_t kSeenParts = 0xF838;           // where in the game's data: which parts players can see now, one bit each
    constexpr uint32_t kLevelSize = 108, kAreaSize = 108, kZoneSize = 64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t seen = TlsSlot(ctx, kGame) + kSeenParts, time = TlsSlot(ctx, kGameTime);
    const uint32_t search = frame.Address(32), places = frame.Address(64), partAt = frame.Address(8);
    const auto PerSecond = [&] { return Single(double(Short(time + 4))); };
    const int32_t passed = int32_t(ppc::Fctiwz(Single(PerSecond() + Real(kHalf))));
    const auto IsAiOn = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    const auto IsActorSeen = [&](uint32_t actor) { return Call(ctx, base, actor_is_in_marked_part, actor, seen); };

    // Is there an area of its zone in a part that is seen?
    const auto IsZoneSeen = [&](uint32_t zone) {
        const uint32_t level = Load16(zone + 36);
        if (level > 15 || (Load32(kActiveParts) & 1u << level) == 0)
            return false;
        const uint32_t tag = Load32(Load32(Load32(kScenario) + 24) + level * kLevelSize + 12);
        const int32_t words = int32_t(Load32(TagData(tag) + 180) + 31) >> 5;
        const uint32_t area = Load32(zone + 56) + uint32_t(Short(places + 4)) * kAreaSize;
        bool isSeen = false;
        for (int32_t i = words - 1; i >= 0; --i)
            isSeen = isSeen || (Load32(area + 60 + uint32_t(i) * 4) & Load32(seen + level * 32 + uint32_t(i) * 4)) != 0;
        return isSeen;
    };
    const auto IsSquadSeen = [&](uint32_t squad, uint32_t id) {
        if (Short(squad + 16) <= 0)
            return false;
        bool isSeen = (Load16(squad + 2) & kStaysAwake) != 0;
        if (!isSeen || Load32(squad + 124) == kNone)
            for (uint32_t actor = Load32(TlsElement(ctx, tls::kSquads, id, 176) + 108); actor != kNone; actor = Load32(Actor(ctx, actor) + 28))
                if (True(IsActorSeen(actor)))
                {
                    isSeen = true;
                    break;
                }
        if (isSeen)
        {
            Store16(squad + 128, 0);
            return true;
        }
        // Not for long: then those areas count to which it may go
        // Count how long nobody has seen it
        Store16(squad + 128, Load16(squad + 128) + uint32_t(passed));
        if (Short(squad + 128) >= Short(time + 4) * 20 || !True(Call(ctx, base, objective_task_reference_valid, squad)))
            return false;
        Call(ctx, base, firing_places_begin, places, uint32_t(int32_t(int16_t(id))), 7u, 3u, 0u, kNone);
        const auto Next = [&] { return int16_t(Call(ctx, base, ai_group_iterator_next, places)) != -1; };
        for (bool isThere = Next(); isThere && !isSeen; isThere = Next())
        {
            const uint32_t zone = Load32(Load32(kScenario) + 924) + Load16(places + 10) * kZoneSize;
            if (Load16(zone + 36) != kNoneShort)
                isSeen = IsZoneSeen(zone);
        }
        return isSeen;
    };

    if (IsAiOn())
        BeginTableSearch(search + 4, TlsSlot(ctx, tls::kSquads));
    while (IsAiOn())
    {
        const uint32_t squad = Call(ctx, base, data_iterator_next, search + 4), id = Load32(search + 8) & 0xFFFF;
        Store32(search, squad);
        Store32(search + 16, id);
        if (squad == 0)
            break;
        // A squad that is seen stays awake for 5 seconds more
        if (IsSquadSeen(squad, id))
        {
            Store16(squad + 48, uint32_t(TicksOf(ctx, Real(kFive))));
            if ((Load16(squad + 2) & kIsAwake) == 0)
                Call(ctx, base, squad_wake_up, id);
        }
        else if ((Load16(squad + 2) & kIsAwake) != 0)
        {
            if (const int32_t left = Short(squad + 48); left > passed)
                Store16(squad + 48, uint32_t(left - passed));
            else
                Call(ctx, base, squad_let_sleep, id);
        }
    }

    // Characters without a squad, each for itself
    const uint32_t now = Load32(time + 12);
    for (uint32_t id = Load32(TlsSlot(ctx, tls::kAiGlobals) + 20); id != kNone;)
    {
        const uint32_t actor = Actor(ctx, id), next = Load32(actor + 28);
        uint32_t isSeen = 0;
        if (True(Call(ctx, base, actor_has_free_unit, id)))
        {
            isSeen = IsActorSeen(id);
            if (True(isSeen))
                Store32(actor + 80, now);
            else if (Load8(actor + 9) != 0 && int32_t(now - Load32(actor + 80)) < TicksOf(ctx, Real(kFifteen)) && IsOnPath(actor))
            {
                // Does it go to a part that is seen?
                Call(ctx, base, ai_point_get_world_position, actor + 1856, search);
                Call(ctx, base, map_place_find_on_ground, search, partAt);
                const int32_t level = Byte(partAt);
                const uint32_t part = Load8(partAt + 1);
                if (level != -1)
                    isSeen = (Load32(seen + uint32_t(level) * 32 + (part >> 5) * 4) & 1u << (part & 31)) != 0 ? 1 : 0;
            }
        }
        Call(ctx, base, actor_set_active, id, isSeen);
        id = next;
    }
    return ctx.r3.u32;
})

// Counts who is still alive in a squad, how healthy they are, how alert, and where the middle of the squad is.
//   In:  r3 id: the squad
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254CA40, squad_update_state, {
    constexpr uint32_t kFights = 1 << 5, kIsPeaceful = 1 << 6, kIsChanged = 1 << 8, kFollowsPlayer = 1;
    const uint32_t id = ctx.r3.u32, squad = TlsElement(ctx, tls::kSquads, id, kSquadSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    // A squad: {.., +2 bits, .., +8 its strength at the beginning, .., +16 members, +18 those in swarms, +20 those with a body, +24 its
    // strength now, +30 how many can search, +32 its middle, .., +46 how alert, .., +92 since when it has its task, .., +132 whom it
    // follows}
    const uint32_t cursor = frame.Address(0), middle = squad + 32;
    const auto ForMembers = [&](uint32_t onlyWithBody, const auto& what) {
        Call(ctx, base, squad_actor_iterator_new, cursor, id, onlyWithBody);
        while (const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, cursor))
            what(actor);
    };
    const auto Add = [](uint32_t at, uint32_t more) { Store16(at, Load16(at) + more); };
    // Everything is counted anew
    StoreFloat(squad + 24, Real(kZero));
    for (const uint32_t offset : { 30u, 20u, 18u, 16u })
        Store16(squad + offset, 0);
    Store8(squad + 46, 0);
    Store16(squad + 2, Load16(squad + 2) & ~kFights);
    bool hasEnemy = false;
    ForMembers(0, [&](uint32_t actor) {
        // One character, or a swarm of small ones
        int32_t members = 0;
        if (const uint32_t unit = Load32(actor + 20); unit != kNone)
        {
            const uint32_t data = Data(ctx, unit);
            members = 1;
            Add(squad + 20, 1);
            StoreFloat(squad + 24, Single(Real(data + 248) * Real(data + 240) + Real(squad + 24)));
        }
        else if (const uint32_t swarm = Load32(actor + 24); swarm != kNone)
        {
            members = Short(TlsElement(ctx, tls::kSwarms, swarm, 52) + 20);
            Add(squad + 18, uint32_t(members));
        }
        Add(squad + 16, uint32_t(members));
        const uint32_t canSearch = Call(ctx, base, actor_can_search, Load32(cursor + 4)) & 0xFF;
        Add(squad + 30, canSearch * uint32_t(members));
        // Does it have an enemy, and how alert is it? The most alert one counts for the squad
        if (Load32(actor + 1196) == kNone)
            return;
        const uint32_t target = TlsElement(ctx, kTargets, Load32(TlsElement(ctx, kProps, Load32(actor + 1196), 60) + 12), 196);
        if (!True(Call(ctx, base, teams_are_allied, uint32_t(Short(actor + 32)), uint32_t(Short(target + 40)))))
            hasEnemy = true;
        if (Load8(actor + 9) == 0)
            return;
        if (Short(actor + 770) > Byte(squad + 46))
            Store8(squad + 46, Load16(actor + 770));
        if (Short(actor + 770) >= 7)
            Store16(squad + 2, Load16(squad + 2) | kFights);
    });
    if (hasEnemy)
        Store16(squad + 2, Load16(squad + 2) & ~kIsPeaceful);
    // Its strength is a part of what it had at the beginning
    if (Real(squad + 8) > Real(kZero))
    {
        const double part = Single(Real(squad + 24) / Real(squad + 8));
        StoreFloat(squad + 24, part < Real(kZero) ? Real(kZero) : part);
    }
    Store16(squad + 2, Load16(squad + 2) & ~kIsChanged);

    // The middle of those with a body, or of all
    Copy(middle, kZeroVector, 12);
    if (Short(squad + 16) > 0)
    {
        int32_t count = 0;
        const auto Sum = [&](uint32_t actor) {
            ++count;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(middle + i, Single(Real(actor + 856 + i) + Real(middle + i)));
        };
        ForMembers(1, Sum);
        if (count == 0)
            ForMembers(0, Sum);
        if (count > 0)
        {
            const double part = Single(Real(kOne) / Single(double(count)));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(middle + i, Single(Real(middle + i) * part));
        }
    }

    // A task that follows the players needs to know where they are
    if (True(Call(ctx, base, objective_task_reference_valid, squad)))
    {
        const uint32_t objective = Load32(Load32(kScenario) + 1824) + uint32_t(Short(squad + 96)) * 20;
        if (Load16(Load32(objective + 12) + uint32_t(Short(squad + 98)) * 204 + 8) != 0)
            if (const uint32_t task = Call(ctx, base, objective_task_get, squad); Load16(task + 8) == kFollowsPlayer)
            {
                const uint32_t time = TlsSlot(ctx, kGameTime), since = Load32(squad + 92);
                // For the first two seconds of a task it isn't asked again
                const auto Seconds = [&] {
                    return Single(ToReal(Load32(time + 12) - since) * Real(time + 8));
                };
                if (since != kNone && !(Seconds() > Real(kTwo)))
                    return ctx.r3.u32;
                ctx.f1.f64 = Real(task + 12);
                return Call(ctx, base, squad_follow_player, id, task + 180);
            }
    }
    Store32(squad + 132, kNone);
    return ctx.r3.u32;
})

// Lets all characters of a squad sleep.
//   In:  r3 id: the squad
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8254D880, squad_let_sleep, {
    constexpr uint32_t kIsAwake = 1 << 7;
    const uint32_t id = ctx.r3.u32, squad = TlsElement(ctx, tls::kSquads, id, kSquadSize);
    GuestFrame frame(ctx, base, 32);
    const uint32_t cursor = frame.Address(0);
    Store16(squad + 2, Load16(squad + 2) & ~kIsAwake);
    Call(ctx, base, squad_actor_iterator_new, cursor, id, 1u);
    while (const uint32_t actor = Call(ctx, base, squad_actor_iterator_next, cursor))
        // Those who sleep already need nothing
        if (Load8(actor + 9) != 0)
            Call(ctx, base, actor_set_active, Load32(cursor + 4), 0u);
    return ctx.r3.u32;
})

// Brings an actor back to the area where it has to be, if no player looks at the place where it would appear. This is for characters that
// have fallen out of the level or can't get back.
//   In:  r3 handle: the actor
//   Out: r3 = 1 if it was moved
// (name unconfirmed)
H3_REPLACE_INT(8254FE00, actor_teleport_back, {
    constexpr uint32_t kMostPoints = 512, kPointSize = 136, kCanHide = 1 << 9;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), data = Data(ctx, Load32(actor + 20));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 69968);
    const uint32_t countAt = frame.Address(0), search = frame.Address(16), head = frame.Address(32), points = frame.Address(144);
    const double size = Real(data + 44);
    Call(ctx, base, actor_set_conversation_target, handle, kNone);

    // The places to which it may go
    Store16(countAt, 0);
    const bool hasMovingCover = Load32(actor + 1452) != kNone, drives = Load32(actor + 1360) != kNone;
    if ((!hasMovingCover || !drives) && Load32(actor + 48) != kNone)
        Call(ctx, base, actor_collect_firing_points, handle, Load32(actor + 48), points, countAt, kMostPoints, 0u);
    if (hasMovingCover)
        Call(ctx, base, places_add_moving_cover, handle, points, countAt, kMostPoints, 0u);

    // Does a player see this place, or stand less than 2 away from it?
    const auto IsSeen = [&](uint32_t position) {
        BeginTableSearch(search + 4, TlsSlot(ctx, kPlayers));
        const auto NextPlayer = [&] {
            const uint32_t player = Call(ctx, base, data_iterator_next, search + 4);
            Store32(search, player);
            return player;
        };
        while (const uint32_t player = NextPlayer())
        {
            const uint32_t unit = Load32(player + 40);
            if (unit == kNone)
                continue;
            const uint32_t unitData = Data(ctx, unit), eyes = head + 96;
            Call(ctx, base, object_markers_get, unit, names::kHead, head, 1u, 0u);
            const double x = Single(Real(position) - Real(eyes)), y = Single(Real(position + 4) - Real(eyes + 4));
            const double z = Single(Real(position + 8) - Real(eyes + 8)), distance = Single(std::sqrt(SquareSum(x, y, z)));
            if (std::fabs(distance) < Real(kAlmostNothing) || distance < Real(kTwo))
                return true;
            const double scale = Single(Real(kOne) / distance);
            const double side = Single(Real(unitData + 416) * Single(y * scale));
            const double looks = Single(Single(scale * x) * Real(unitData + 412) + Single(Real(unitData + 420) * Single(z * scale) + side));
            // 45 degrees and what the character itself takes
            ctx.f1.f64 = size;
            ctx.f2.f64 = distance;
            Call(ctx, base, game_atan2);
            ctx.f1.f64 = Single(Single(ctx.f1.f64) + Real(k45Degrees));
            Call(ctx, base, math_cosine);
            if (looks > Single(ctx.f1.f64))
                return true;
        }
        return false;
    };
    // Of those that nobody sees, take the nearest one
    uint32_t best = 0;
    double nearest = Real(kLargest);
    const int32_t count = Short(countAt);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t position = points + uint32_t(i) * kPointSize + 12;
        if (IsSeen(position))
            continue;
        const auto Far = [&](uint32_t axis) { return Single(Real(actor + 856 + axis) - Real(position + axis)); };
        if (const double distance = SquareSum(Far(0), Far(4), Far(8)); distance < nearest)
        {
            nearest = distance;
            best = position;
        }
    }
    if (best == 0)
        return 0;

    // Move it, with everything on which it sits
    uint32_t root = kNone;
    for (uint32_t next = Load32(actor + 20); next != kNone; next = Load32(Data(ctx, next) + 16))
        root = next;
    // (The physics must not think that it has flown there)
    Call(ctx, base, object_move_and_tell, root, best, 0u, 0u, 0u, 0u);
    Call(ctx, base, object_restart_physics, root);
    // It has no way and no destination any more
    Store8(actor + 1836, 0);
    Store32(actor + 1892, kNone);
    for (const uint32_t offset : { 1896u, 2012u, 2014u, 1828u })
        Store16(actor + offset, 0);
    Call(ctx, base, destination_initialize, actor + 1724);
    // Who can be invisible appears that way
    if ((Load32(Call(ctx, base, character_get_general_properties, Load32(actor + 92))) & kCanHide) == 0)
        return 1;
    const uint32_t unit = Load32(actor + 20);
    if (unit != kNone && (Load32(Data(ctx, unit) + 372) >> 3 & 1) != 0)
        return 1;
    StoreFloat(data + 856, Real(kOne));
    ctx.f1.f64 = Real(kFour);
    Call(ctx, base, actor_set_active_camouflage, handle, 0u);
    return 1;
})

// Makes the steps of a path out of the places that a search for a way has found.
//   In:  r3 handle: the actor, or -1
//        r4 the search: {how wide the actor is, .., +12 from where, ..}
//        r5 the goal: {.., +20 its place}
//        r6 last: the last place that was found: from there it goes back to the first one
//        r8 steps: where to put the steps, 28 bytes each: {(2 bytes) how it goes on, +2 (2 bytes) bits, +4 a point at a wall, +8 and +10
//          over which edge (2 bytes each), +12 where}
//        r9 completeTo: where to put whether the path leads to the end, or 0
//        r10 linksTo: where to put how many doors and the like there are, or 0
//        on the stack links: where to put these, 8 bytes each
//   Out: r3 = how many steps
// (name unconfirmed)
H3_REPLACE_INT(82550A78, path_make_steps, {
    constexpr int32_t kMostSteps = 40, kMostLinks = 10;
    constexpr uint32_t kStepSize = 28, kIsNotOnFloor = 1 << 1;
    constexpr uint32_t kALittleMore = 0x8202B128, kFarForCreature = 0x82029738, kFar = 0x8202A318;  // 1.2, 300, 40
    const uint32_t handle = ctx.r3.u32, search = ctx.r4.u32, goal = ctx.r5.u32, last = ctx.r6.u32, steps = ctx.r8.u32;
    const uint32_t completeTo = ctx.r9.u32, linksTo = ctx.r10.u32, links = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t direction = frame.Address(24), levels = frame.Address(48), edges = frame.Address(128);
    const auto Step = [&](int32_t which) { return steps + uint32_t(which) * kStepSize; };
    // Over which edge between two sectors each step goes. These lists are in the game's memory: with a search that has been written over,
    // the original reads what an older function has left there, and so must this
    const auto Edge = [&](int32_t which) { return edges + uint32_t(which) * 4; };
    const auto Level = [&](int32_t which) { return levels + uint32_t(which) * 2; };
    const int32_t most = std::min(Short(PlaceOf(search, last) + 62) + 1, kMostSteps);
    for (int32_t i = 0; i < most; ++i)
    {
        Store32(Edge(i), kNone);
        Store16(Level(i), kNoneShort);
        Store16(Step(i), kNoneShort);
        Store16(Step(i) + 8, kNoneShort);
        Store16(Step(i) + 10, kNoneShort);
        Store16(Step(i) + 2, 0);
    }

    // From the end to the begin
    int32_t count = 0, linkCount = 0;
    bool isComplete = true;
    uint32_t after = 0;
    for (uint32_t id = last; int16_t(id) != -1;)
    {
        const uint32_t place = PlaceOf(search, id), kind = Load16(place + 16);
        if (linkCount < kMostLinks && HasSector(place + 8))
        {
            const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(place + 8)));
            const int32_t edge = int32_t(Load32(place + 20));
            bool isLink = kind != kNoneShort;
            if (!isLink && edge >= 0 && edge < int32_t(Load32(paths + 12)))
                isLink = (Load16(Load32(paths + 16) + uint32_t(edge) * 16 + 4) >> 5 & 1) != 0;
            if (isLink)
                Copy(links + uint32_t(linkCount++) * 8, place + 16, 8);
        }
        const auto Depth = [&] { return Short(place + 62); };
        if (Depth() >= kMostSteps)
            isComplete = false;
        else
        {
            if (count == 0)
                count = Depth() + 1;
            Copy(Step(Depth()) + 4, place + 8, 4);
            if (HasSector(place + 8))
            {
                const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(place + 8)));
                const uint32_t bits = Load16(Load32(paths + 4) + uint32_t(Short(place + 10)) * 8);
                if ((bits & ground_flags::kFloor) == 0)
                    Store16(Step(Depth()) + 2, Load16(Step(Depth()) + 2) | kIsNotOnFloor);
            }
            // A step ends where the next begins
            if (after == 0)
                Copy(Step(Depth()) + 12, goal + 20, 16);
            else
            {
                Copy(Step(Depth()) + 12, after + 24, 16);
                if (Load16(after + 16) == kNoneShort)
                {
                    Store32(Edge(Depth()), Load32(after + 20));
                    Store16(Level(Depth()), Load16(after + 18));
                }
            }
            if (kind == way_links::kJump || kind == way_links::kWallJump || kind == way_links::kHoist || kind == way_links::kRail)
            {
                // Something special, such as a jump: this is a step of its own
                const uint32_t special = Step(Depth() - 1);
                Store16(special, kind);
                Store16(special + 8, Load16(place + 18));
                Store16(special + 10, Load32(place + 20));
                // The link itself says where to cross the edge, only a rail doesn't
                if (kind != way_links::kRail)
                {
                    const uint32_t from = PlaceOf(search, Load16(place + 2));
                    Store32(frame.Address(4), special + 4);
                    ctx.f1.f64 = Real(search);
                    const uint32_t edge = Load32(place + 20), ground = Load32(from + 8);
                    Call(ctx, base, path_cross_edge, handle, special + 4, edge, from + 24, ground, place + 24, from + 8, special + 12);
                }
            }
        }
        after = place;
        id = Load16(place + 2);
    }

    // Keep away from the corners of the edges, and end the path where it gets too far away
    const bool isCreature = handle != kNone && True(Call(ctx, base, record_object_is_creature, Actor(ctx, handle)));
    const double width = Single(Real(search) * Real(kALittleMore)), far = Real(isCreature ? kFarForCreature : kFar);
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t crossed = Load32(Edge(i)), level = Load16(Level(i));
        if (crossed == kNone || crossed == kNoneShort || level == kNoneShort)
            continue;
        const uint32_t from = i <= 0 ? search + 12 : Step(i - 1) + 12, at = Step(i) + 12;
        const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, level), edge = Load32(paths + 16) + crossed * 16;
        if (Load16(edge) != kNoneShort && Load16(edge + 2) != kNoneShort)
        {
            const uint32_t begin = Load32(paths + 52) + Load16(edge) * 12, end = Load32(paths + 52) + Load16(edge + 2) * 12;
            const double x = Single(Real(from) - Real(begin)), y = Single(Real(from + 4) - Real(begin + 4));
            const double z = Single(Real(from + 8) - Real(begin + 8));
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(direction + axis, Single(Real(end + axis) - Real(begin + axis)));
            Call(ctx, base, vector3d_normalize, direction);
            const double length = ctx.f1.f64;
            if (length > Single(width * Real(kTwo)))
            {
                // The nearest point of the edge
                const double part = Single(x * Real(direction) + Single(z * Real(direction + 8)));
                const double along = Single(y * Real(direction + 4) + part), end2 = Single(length - width);
                const double least = along > width ? along : width, there = least < end2 ? least : end2;
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(at + axis, Single(Real(direction + axis) * there + Real(begin + axis)));
            }
        }
        Call(ctx, base, ai_point_distance_squared, search + 12, at);
        if (ctx.f1.f64 > Single(far * far) && i < count - 1)
        {
            isComplete = false;
            count = i + 1;
        }
    }
    if (completeTo != 0)
        Store8(completeTo, isComplete ? 1 : 0);
    if (linksTo != 0)
        Store16(linksTo, uint32_t(linkCount));
    return uint32_t(count);
})
