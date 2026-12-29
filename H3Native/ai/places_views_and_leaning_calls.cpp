// How good a place is for an AI character to stand: how far the enemy is, what can be seen from there, where it can lean out. And orders and
// lines of speech for characters.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820ADCF0, character_get_general_properties);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B01F0, line_of_sight_get);
H3_GAME_FUNCTION(820B8188, point_to_marker_point_vector);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C5078, firing_position_get);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820CB800, squad_get_task_state_word);
H3_GAME_FUNCTION(8211C130, actor_may_use_position);
H3_GAME_FUNCTION(8211DA18, actor_note_target_bounds);
H3_GAME_FUNCTION(8211DB30, actor_choose_fighting_distance);
H3_GAME_FUNCTION(8211E1F8, actor_look_point_get);
H3_GAME_FUNCTION(8211E268, biped_get_target_zone);
H3_GAME_FUNCTION(8211E510, object_get_point);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(8250CCC8, object_marker_point_get);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(82512BA8, actor_say_sound);
H3_GAME_FUNCTION(82534D70, actor_get_care_distance);
H3_GAME_FUNCTION(825621A0, actor_path_place_initialize);
H3_GAME_FUNCTION(825627D0, point_get_cluster_ahead);
H3_GAME_FUNCTION(825650C0, actor_go_to_script_point);
H3_GAME_FUNCTION(8256A6B8, firing_point_direction_get);
H3_GAME_FUNCTION(8256A748, actor_get_lean_place);
H3_GAME_FUNCTION(8256AA10, area_edge_find_place);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kPlaceSize = 136, kNoneShort = 0xFFFF;
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kFour = 0x8202A1A4, kSix = 0x820397E4, kTen = 0x82022850;
    constexpr uint32_t kTwelve = 0x8202B100, kFifteen = 0x82022BBC, kTwenty = 0x82032900, kOneAndHalf = 0x82026484;
    constexpr uint32_t kMinusOne = 0x82032938, kMinus5 = 0x820009A0, kMinus10 = 0x820225D0, kWorst = 0x820009A8;  // the last: -500
    constexpr uint32_t kTenth = 0x82022DBC, kQuarter = 0x82033BC0, k45Degrees = 0x8202974C;                       // the last: its cosine
    constexpr uint32_t kNoPlace = 0x8272D278;                                          // stands for "where it is now"

    void Add(uint32_t at, double more) { StoreFloat(at, Single(Real(at) + more)); }
    // Something bad about a place: from -500 to 0
    double ClampBad(double value)
    {
        if (!(value > Real(kWorst)))
            return Real(kWorst);
        return value < Real(kZero) ? value : Real(kZero);
    }
    // The places of a list that are still possible {+0 definition, +4 which, +12 where, +76 is possible, +88 what is good about it,
    // +92 bad}
    template <class What> void ForPlaces(uint32_t places, int32_t count, const What& what)
    {
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t place = places + uint32_t(i) * kPlaceSize; Load8(place + 76) != 0)
                what(place);
    }
    // The square of a vector's length. The game adds the parts in this order
    double SquareSum(double x, double y, double z) { return Single(x * x + Single(z * z + Single(y * y))); }
    // How much of one vector goes along another
    double Along(uint32_t vector, uint32_t direction)
    {
        const double y = Single(Real(vector + 4) * Real(direction + 4));
        const double z = Single(Real(vector + 8) * Real(direction + 8) + y);
        return Single(Real(vector) * Real(direction) + z);
    }
    // The object on which another one sits, and so on up to the one that isn't fixed to anything
    uint32_t RootOf(PPCContext& ctx, uint32_t object)
    {
        constexpr uint32_t kIsFixed = 1 << 26;
        while (object != kNone)
        {
            const uint32_t data = Data(ctx, object);
            if ((Load32(data + 4) & kIsFixed) == 0)
                break;
            object = Load32(data + 16);
        }
        return object;
    }
    bool IsSet(uint32_t value) { return value != 0 && value != kNone; }
}

// Rates places by how far away they are from the enemy, from the leader of the squad, and from the lines along which others shoot.
//   In:  r3 handle: the actor
//        r4 search: the search for a place: {.., +756 how many lines, .., +760 how many of friends, +764 the lines, 32 bytes each: {(2 bytes)
//          its kind, +4 from where, +16 the direction}, .., +1816 it has an enemy, +1824 where, .., +1884 in which area, +1896 how far away,
//          .., +2256 three distances that are wanted, +2268 any near place is good}
//        r5 count: how many places (2 bytes)
//        r6 places: these: {.., +48 the square of the distance to the enemy, .., +88 good points, +92 bad points}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255FE30, places_rate_distances, {
    constexpr uint32_t kMostOf = 0x82022510, kALittleMore = 0x820224F4, kNearLine = 0x820009DC;  // 0.8, 1.1, 3.5 squared
    constexpr uint32_t kLineOfFriend = 2, kIsIndependent = 1 << 8;
    const uint32_t handle = ctx.r3.u32, search = ctx.r4.u32, places = ctx.r6.u32, actor = Actor(ctx, handle);
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 272);
    const uint32_t vector = frame.Address(0), wanted = frame.Address(32), result = wanted + 80;
    const double zero = Real(kZero), one = Real(kOne);

    if (Load8(search + 1816) != 0)
    {
        // Which distances are good? That depends on the weapons of all who have the same task
        for (const uint32_t offset : { 64u, 72u, 40u, 52u })
            StoreFloat(wanted + offset, zero);
        for (const uint32_t offset : { 68u, 44u, 56u })
            StoreFloat(wanted + offset, Real(kLargest));
        for (const uint32_t offset : { 12u, 20u, 48u, 60u, 36u })
            Store8(wanted + offset, 0);
        Store32(wanted + 76, kNone);
        Store16(wanted + 62, 0);
        const uint32_t squad = Load32(actor + 48);
        if (squad != kNone && Call(ctx, base, squad_get_task_state_word, uint32_t(int32_t(int16_t(squad)))) != kNone)
            if (const uint32_t entry = TlsElement(ctx, tls::kSquads, squad, 176); True(Call(ctx, base, objective_task_reference_valid, entry)))
            {
                Call(ctx, base, ai_task_actor_iterator_new, uint32_t(Load16(entry + 96)), uint32_t(Load16(entry + 98)), vector);
                while (Call(ctx, base, ai_task_actor_iterator_next, vector) != 0)
                    Call(ctx, base, actor_note_target_bounds, wanted, Load32(vector));
            }
        // Three distances that the search itself wants
        if (Real(search + 2256) > zero && Real(search + 2260) > zero && Real(search + 2264) > zero)
        {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(wanted + i, Real(search + 2256 + i));
            Store8(wanted + 12, 1);
        }
        // And how far away the enemy is, and where
        Store8(wanted + 36, 1);
        Store8(wanted + 20, 1);
        StoreFloat(wanted + 16, Real(search + 1896));
        Copy(wanted + 24, search + 1824, 12);
        // Too far for the weapon altogether?
        if (True(Call(ctx, base, actor_choose_fighting_distance, wanted, handle)))
        {
            // From the farthest to the nearest distance. Between the two in the middle it is best
            const double farthest = Real(result), far = Real(result + 4), farGood = Real(result + 8), nearGood = Real(result + 12);
            const double nearest = Real(result + 16), end = Real(result + 20), ten = Real(kTen);
            const auto Part = [&](double a, double b) {
                const double part = Single(a / b);
                return part < one ? part : one;
            };
            ForPlaces(places, count, [&](uint32_t place) {
                const double distance = Single(std::sqrt(Real(place + 48)));
                if (end > zero)
                    if (const double limit = Single(end * Real(kMostOf)); distance > limit)
                        Add(place + 92, ClampBad(Single(Single(distance - limit) * Real(kMinusOne))));
                double good = zero, bad = zero;
                // Beyond the good distances: minus 10 points at most. In between: up to 10
                if (distance > far)
                    bad = ClampBad(Single(Part(Single(distance - far), Single(farthest - far)) * Real(kMinus10)));
                else if (distance > farGood)
                    good = Single(Single(Single(far - distance) * ten) / Single(far - farGood));
                else if (Load8(search + 2268) != 0)
                    good = ten;
                else if (distance > nearGood)
                    good = Single(Single(Single(distance - nearGood) * ten) / Single(farGood - nearGood));
                else
                    bad = ClampBad(Single(Part(Single(nearGood - distance), Single(nearGood - nearest)) * Real(kMinus10)));
                Add(place + 92, bad);
                Add(place + 88, good);
                // It should be in the same area as the enemy
                if (Load16(Load32(place) + 12) != Load16(search + 1884))
                    StoreFloat(place + 92, Single(Real(place + 92) - Real(kTwenty)));
            });
        }
    }

    // It should stay near the leader of its squad
    const auto StayNearLeader = [&] {
        const uint32_t squad = Load32(actor + 48);
        if (squad == kNone || Load32(actor + 904) != kNone || int16_t(Call(ctx, base, actor_get_squad_leader_relation, handle)) == 3)
            return;
        const uint32_t general = Call(ctx, base, character_get_general_properties, Load32(actor + 92));
        if (general != 0 && (Load32(general) & kIsIndependent) != 0)
            return;
        const uint32_t state = Call(ctx, base, squad_get_task_state_word, uint32_t(int32_t(int16_t(squad))));
        if (state == kNone)
            return;
        // Up to 4, or what the character's tag says, everything is all right. Then it costs 5 points for each unit
        Call(ctx, base, actor_look_point_get, state, vector);
        const double radius = general != 0 && Real(general + 12) > zero ? Real(general + 12) : Real(kFour);
        ForPlaces(places, count, [&](uint32_t place) {
            const double limit = Single(radius * Real(kALittleMore));
            const double x = Single(Real(place + 12) - Real(vector)), y = Single(Real(place + 16) - Real(vector + 4));
            if (const double square = Single(y * y + Single(x * x)); square > Single(limit * limit))
                Add(place + 92, ClampBad(Single(Single(Single(std::sqrt(square)) - limit) * Real(kMinus5))));
        });
    };
    StayNearLeader();

    // It shouldn't stand where its friends shoot
    ForPlaces(places, count, [&](uint32_t place) {
        if (Short(search + 760) <= 0)
            return;
        double nearest = Real(kLargest);
        const int32_t lines = Short(search + 756);
        for (int32_t i = 0; i < lines; ++i)
        {
            const uint32_t line = search + 764 + uint32_t(i) * 32, from = line + 4, direction = line + 16;
            if (Load16(line) != kLineOfFriend)
                continue;
            const double x = Single(Real(place + 12) - Real(from)), y = Single(Real(place + 16) - Real(from + 4));
            const double z = Single(Real(place + 20) - Real(from + 8));
            const double toX = Real(direction), toY = Real(direction + 4), toZ = Real(direction + 8);
            const double along = Single(toX * x + Single(toZ * z + Single(toY * y)));
            if (!(along > zero))
                continue;
            const double square = SquareSum(Single(toX * -along + x), Single(toY * -along + y), Single(toZ * -along + z));
            if (square < nearest)
                nearest = square;
        }
        Add(place + 88, nearest < Real(kNearLine) ? Single(Single(std::sqrt(nearest)) * Real(kQuarter)) : Real(kSix));
    });
    return ctx.r3.u32;
})

// Rates places by how long the way to them is, how near they are to the player whom the squad follows, and whether enemies can see them.
//   In:  r3 handle: the actor
//        r4 search: the search for a place: {.., +24 the longest way, .., +86 it thinks about the enemies' cover, too, .., +756 how many
//          lines, +758 how many of them are for enemies, .., +764 these, .., +1816 it has an enemy, +1820 how far away}
//        r5 count: how many places (2 bytes)
//        r6 places: these: {.., +12 where, .., +24 length of the way, .., +64 the place from where it would shoot, .., +88 good points}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(825603F0, places_rate_way_and_shelter, {
    constexpr uint32_t kSixAndHalf = 0x820009F0, kTwelfth = 0x820009E8, kAvoidsNearness = 1 << 2;
    const uint32_t handle = ctx.r3.u32, search = ctx.r4.u32, places = ctx.r6.u32, actor = Actor(ctx, handle);
    const int32_t count = int16_t(ctx.r5.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    // Some searches don't care about this at all
    if (Load8(search + 96) != 0)
        return handle;
    const double zero = Real(kZero), one = Real(kOne), twelve = Real(kTwelve), four = Real(kFour);

    // A short way matters less if the enemy is far away
    double importance = twelve;
    if (Load8(search + 1816) != 0)
        if (const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, handle); weapon != 0)
        {
            const double range = Real(weapon + 20), distance = Real(search + 1820);
            if (distance > Single(range * Real(kOneAndHalf)))
                importance = four;
            else if (distance > range)
            {
                const double beyond = Single(Single(distance - range) * range);
                const double part = Single(Single(ppc::Fnmsub(beyond, Real(kTwo), one)) * twelve);
                importance = part > four ? part : four;
            }
        }
    ForPlaces(places, count, [&](uint32_t place) {
        const double way = Real(place + 24), longest = Real(search + 24);
        if (!(way < longest))
            return;
        const double part = Single(one - Single(way / longest));
        StoreFloat(place + 88, Single((part < zero ? zero : part) * importance + Real(place + 88)));
    });

    // Does the squad follow a player who isn't an enemy?
    const auto FollowPlayer = [&] {
        // Only if the task of its squad says that they follow somebody, and that one is there
        if (Load32(actor + 48) == kNone)
            return false;
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), 176);
        if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
            return false;
        const uint32_t objective = Load32(Load32(kScenario) + 1824) + uint32_t(Short(squad + 96)) * 20;
        if (Load16(Load32(objective + 12) + uint32_t(Short(squad + 98)) * 204 + 8) == 0 || Load32(squad + 132) == kNone)
            return false;
        const uint32_t team = Load32(Data(ctx, Load32(squad + 132)) + 376);
        if (True(Call(ctx, base, teams_are_enemies, uint32_t(Short(actor + 32)), team)))
            return false;
        const uint32_t player = Load32(squad + 132), nearAt = frame.Address(0), farAt = frame.Address(4), origin = frame.Address(8);
        // Up to the near distance a place gets 12 points, beyond the far one none, and in between a part of them
        Call(ctx, base, actor_get_care_distance, handle, player, nearAt, farAt);
        const double near = Single(std::sqrt(Real(nearAt))), far = Single(std::sqrt(Real(farAt)));
        Call(ctx, base, object_get_origin, player, origin);
        ForPlaces(places, count, [&](uint32_t place) {
            const double x = Single(Real(place + 12) - Real(origin)), y = Single(Real(place + 16) - Real(origin + 4));
            const double z = Single(Real(place + 20) - Real(origin + 8));
            const double distance = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
            double good = zero;
            if (distance < far)
                good = distance > near ? Single(Single(one - Single(Single(distance - near) / Single(far - near))) * twelve) : twelve;
            Add(place + 88, good);
        });
        return true;
    };
    const bool isFollowing = FollowPlayer();
    // The rest is about enemies
    if (Short(search + 758) <= 0)
        return ctx.r3.u32;

    // How well can the enemies see the place? 0 not at all, 1 a part, 2 everything
    ForPlaces(places, count, [&](uint32_t place) {
        const uint32_t position = place + 12, distanceAt = frame.Address(0);
        double nearest = Real(kLargest);
        int32_t bySoldiers = 0, byOthers = 0, fromCover = 0;
        for (int32_t i = 0; i < Short(search + 756); ++i)
        {
            const uint32_t enemy = search + 764 + uint32_t(i) * 32;
            // Only those that it can aim at (0 and 1) count. The game keeps both kinds apart; what the difference is isn't known
            StoreFloat(distanceAt, zero);
            if (Load16(enemy) != 0 && Load16(enemy) != 1)
                continue;
            const uint32_t own = Load32(actor + 20);
            const int32_t view = int16_t(Call(ctx, base, biped_get_target_zone, enemy + 4, enemy + 16, position, own, 0u, distanceAt));
            if (Real(distanceAt) < nearest)
                nearest = Real(distanceAt);
            if (Load16(enemy) == 0)
                byOthers = std::max(byOthers, view);
            else if (Load16(enemy) == 1)
                bySoldiers = std::max(bySoldiers, view);
            if (view == 0 && Load8(search + 86) != 0)
                fromCover = std::max(fromCover, int32_t(int16_t(Call(ctx, base, biped_get_target_zone, enemy + 4, place + 64, position,
                                                                     Load32(enemy + 28), 0u, 0u))));
        }
        // The less they see, the better: 10 points if nobody sees it
        double good = Real(kTen);
        if (bySoldiers >= 2)
            good = zero;
        else if (bySoldiers >= 1)
            good = Real(kOneAndHalf);
        else if (byOthers >= 2)
            good = four;
        else if (byOthers >= 1)
            good = Real(kSixAndHalf);
        Add(place + 88, good);
        // And 6 more if the place next to it, from where it would shoot, is hidden as well
        Add(place + 88, fromCover >= 2 ? zero : fromCover >= 1 ? Real(kThree) : Real(kSix));
        if (isFollowing)
            return;
        // Characters who don't like enemies near them: the nearer the nearest one is, the fewer points
        const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
        if (movement == 0 || (Load32(movement) & kAvoidsNearness) == 0 || !(nearest < Real(kFifteen)))
            return;
        double more = Real(kTen);
        if (nearest > Real(kThree))
            more = Single(Single(ppc::Fnmsub(Single(nearest - Real(kThree)), Real(kTwelfth), one)) * Real(kTen));
        Add(place + 88, more);
    });
    return ctx.r3.u32;
})

// Finds out what an actor can see from a place: the enemy, or, if it only wants to hide, whether anything is in the way.
//   In:  r3 handle: the actor
//        r4 search: the search for a place: {what for, .., +90 it crouches, .., +1788 it has something to aim at, .., +1816 it has an enemy,
//          .., +1848 the enemy's eyes}
//        r5 the place: {+0 its definition, +4 which one, +8 the result (2 bytes), +12 where, +24 length of the way, .., +96 it has a
//          direction, .., +102 how to lean}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82560940, place_find_view, {
    constexpr int32_t kAttacks = 1, kHides = 2, kLooks = 3, kPanics = 5;
    constexpr uint32_t kIsMoving = 1 << 3, kShootsLow = 1 << 1, kNotFound = 4;
    constexpr uint32_t kStands = 1, kCrouches = 2, kAims = 3, kUsual = 4, kLow = 5;
    const uint32_t handle = ctx.r3.u32, search = ctx.r4.u32, place = ctx.r5.u32, actor = Actor(ctx, handle), position = place + 12;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t part = frame.Address(32), eyes = frame.Address(40), vector = frame.Address(56), forward = frame.Address(72);
    // Some firing positions say in which direction to look from there
    if (Load8(place + 96) != 0)
        Call(ctx, base, firing_point_direction_get, Call(ctx, base, firing_position_get, Load32(place + 4)), forward);
    const auto Direction = [&] { return Load8(place + 96) != 0 ? forward : 0; };
    const uint32_t unit = Load32(actor + 20);
    const auto Definition = [&] { return Load32(place); };
    const int32_t why = Short(search);
    // Looks along a line. The last arguments are on the stack
    const auto LookFrom = [&](uint32_t from, uint32_t fromPart, uint32_t toPart, uint32_t how, uint32_t target, uint32_t flag,
                              uint32_t noteTo) {
        const uint32_t root = RootOf(ctx, Load32(actor + 20));
        Store32(frame.Address(28), noteTo);
        Store32(frame.Address(20), 0);
        Store8(frame.Address(15), flag);
        Store8(frame.Address(7), Load32(actor + 904) != kNone ? 1 : 0);
        const uint32_t result = Call(ctx, base, line_of_sight_get, from, fromPart, vector, toPart, how, 1u, target, root);
        Store16(place + 8, result);
        return result;
    };
    const auto NotePart = [&] {
        Store8(part + 1, Load16(Definition() + 22));
        Store8(part, Load16(Definition() + 24));
    };

    if (why == kPanics && Load8(search + 17) == 0)
    {
        // It only wants to get away from here: can this place be seen from where it is?
        if (!(Real(place + 24) < Real(kSix)))
        {
            Store16(place + 8, kNotFound);
            return ctx.r3.u32;
        }
        // Where its middle would be if it stood there
        Call(ctx, base, object_get_point, unit, kStands, position, Direction(), 0u, 0u, vector);
        uint32_t toPart = kNone;
        if ((Load16(Definition() + 16) & kIsMoving) == 0)
        {
            if (Load16(Definition() + 22) != kNoneShort)
            {
                NotePart();
                toPart = Load16(part);
            }
        }
        else
            toPart = Call(ctx, base, point_get_cluster_ahead, position, kZeroVector);
        const uint32_t ownPart = Load8(actor + 880) == 0xFF ? kNone : uint32_t(Load16(actor + 880));
        return LookFrom(actor + 844, ownPart, toPart, 0, kNone, 1, 0);
    }

    // How would it stand there?
    const uint32_t weapon = Call(ctx, base, actor_get_current_weapon_properties, handle);
    uint32_t stance = kUsual, aim = 0, aimAt = 0;
    if (weapon != 0 && Load8(search + 90) != 0 && (Load32(weapon) & kShootsLow) != 0)
        stance = kLow;
    else if (why == kAttacks || why == kHides)
        stance = Load8(search + 90) != 0 ? kCrouches : kStands;
    else if (Load8(search + 1788) != 0)
    {
        // It aims at something: turn the body there, but keep it level
        stance = kAims;
        aimAt = search + 1792;
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Single(Real(search + 1836 + i) - Real(position + i)));
        Call(ctx, base, vector2d_normalize, vector);
        aim = actor + 940;
        if (ctx.f1.f64 > Real(kZero))
        {
            StoreFloat(vector + 8, Real(kZero));
            aim = vector;
        }
    }
    Call(ctx, base, object_get_point, unit, stance, position, Direction(), aim, aimAt, eyes);
    // (It looks over something, and has to duck a little more)
    if (Load16(place + 102) == 3 && (stance == kCrouches || stance == kLow))
        StoreFloat(eyes + 8, Single(Real(eyes + 8) - Real(kTenth)));
    // What counts as "in the way" depends on what it is for
    uint32_t how = 0;
    const int32_t whyNow = Short(search);
    if (whyNow == kAttacks)
        how = 2;
    else if (whyNow == kHides)
        how = uint32_t(~Short(Definition() + 16)) >> 3 & 2;
    else if (whyNow == kLooks)
        how = 1;

    // In which part of the level is it? Only if that is in memory
    const auto PartOfPlace = [&]() -> uint32_t {
        const uint32_t definition = Definition();
        if ((Load16(definition + 16) & kIsMoving) != 0)
            return Call(ctx, base, point_get_cluster_ahead, eyes, kZeroVector);
        const int32_t area = Short(definition + 22), level = Short(definition + 24);
        if (area == -1)
            return kNone;
        NotePart();
        const uint32_t scenario = Load32(kScenario);
        if (level < 0 || level >= int32_t(Load32(scenario + 20)) || level > 15 || (Load32(kActiveParts) & 1u << level) == 0 || area < 0)
            return kNone;
        const uint32_t tag = Load32(Load32(scenario + 24) + uint32_t(level) * 108 + 12);
        return area < int32_t(Load32(TagData(tag) + 180)) ? uint32_t(Load16(part)) : kNone;
    };
    const uint32_t fromPart = PartOfPlace();
    uint32_t toPart = 0, target = 0;
    if (Load8(search + 1816) == 0)
    {
        if (Load8(search + 1984) != 0 && Load8(search + 1986) != 0)
        {
            // Only a direction: a little ahead
            toPart = kNone;
            target = kNone;
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(vector + i, Single(Real(search + 1988 + i) * Real(kOneAndHalf) + Real(eyes + i)));
        }
        else
        {
            toPart = Load16(part);
            target = Load32(part);
        }
    }
    else
    {
        // It knows of an enemy: look at the eyes of that one
        toPart = Load16(search + 1888);
        target = Load32(search + 1864);
        Copy(vector, search + 1848, 12);
    }
    // The result comes into the place, too
    return LookFrom(eyes, fromPart, toPart, how, target, whyNow == kAttacks || whyNow == kHides ? 0 : 1, place + 101);
})

// Adds the places behind an object that can move to a list of places.
//   In:  r3 handle: the actor
//        r4 the list, 136 bytes for each place
//        r5 countAt: how many are in it (2 bytes); it grows
//        r7 how: handed on
//   Out: r3 = 1 if there is a new one
// (name unconfirmed)
H3_REPLACE_INT(82561BB8, places_add_moving_cover, {
    constexpr int32_t kMostPlaces = 512;
    constexpr uint32_t kIsMovingCover = 0x8000;
    const uint32_t handle = ctx.r3.u32, list = ctx.r4.u32, countAt = ctx.r5.u32, how = ctx.r7.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 112);
    // The object that the actor watches for this. It can have several places around it
    const uint32_t id = Load32(actor + 1452), cover = TlsElement(ctx, tls::kDynamicFiringPoints, id, 1412);
    uint32_t isAny = 0;
    for (int32_t i = 0; i < Short(cover + 8) && Short(countAt) < kMostPlaces; ++i)
    {
        // The name of such a place: its number, the object's number, and a bit that says which kind of name this is
        const uint32_t which = uint32_t(i) << 16 | (id & 0xFFFF) | kIsMovingCover;
        if (!True(Call(ctx, base, actor_may_use_position, handle, actor, which, how)))
            continue;
        const uint32_t place = list + uint32_t(Short(countAt)) * kPlaceSize;
        if (!True(Call(ctx, base, actor_path_place_initialize, handle, which, place, how)))
            continue;
        // Now it is in the list
        isAny = 1;
        Store16(countAt, Load16(countAt) + 1);
    }
    return isAny;
})

// Moves a place to the corner of the wall next to it, so that the actor can lean out from there to shoot.
//   In:  r3 handle: the actor
//        r4 the place: {+0 its definition, +4 which one, +12 where, .., +102 how to lean (2 bytes): 1 or 2 to a side, +104 standing,
//          +108 the corner, .., +124 the direction of the wall}
//        r5 search: the search for a place: {.., +2269 it may lean out, +2270 corners of an object were found, ..}
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82561CD0, place_lean_out, {
    constexpr uint32_t kIsAtWall = 1 << 4, kIsMovingCover = 0x8000, kIsCorner = 1 << 9;
    constexpr uint32_t kHowFar = 0x820271BC, kAway = 0x8202B10C;  // 0.35; 0.15
    const uint32_t handle = ctx.r3.u32, place = ctx.r4.u32, search = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t definition = Load32(place), space = Load16(definition + 12);
    // May it lean at all, and is this a place that belongs to the level itself, next to a wall?
    if (Load8(search + 2269) == 0 || space != kNoneShort || Load32(place + 4) == Load32(kNoPlace))
        return handle;
    if ((Load16(definition + 16) & kIsAtWall) == 0 && Load16(definition + 18) == 0)
        return handle;

    // Where is the enemy, as seen from there?
    const uint32_t side = frame.Address(0), vector = frame.Address(8), wall = frame.Address(24), other = frame.Address(40);
    const uint32_t corner = frame.Address(64), hit = frame.Address(80);
    const bool hasEnemy = Load8(search + 1816) != 0;
    if (hasEnemy)
    {
        Call(ctx, base, point_to_marker_point_vector, search + 1824, definition, vector);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(vector + i, Single(Real(vector + i) * Real(kMinusOne)));
    }
    else
    {
        if (Load8(search + 1984) == 0)
            return ctx.r3.u32;
        Copy(vector, search + 1988, 12);
    }
    Call(ctx, base, vector3d_normalize, vector);
    if (!(ctx.f1.f64 > Real(kZero)))
        return ctx.r3.u32;

    const auto FindByWall = [&] {
        if (Load16(definition + 18) != 0)
            return True(Call(ctx, base, actor_get_lean_place, handle, Load32(place + 4), corner, wall, side)) &&
                   Along(wall, vector) > Real(k45Degrees);
        // Go to the next edge of the ground, and see whether that is a corner
        ctx.f1.f64 = Real(kHowFar);
        const uint32_t kinds = Load32(kUsualPathSettings);
        if (!True(Call(ctx, base, ai_sector_path_test, definition, Load32(definition + 24), kinds, vector, ctx.r7.u32, 0u, hit)))
            return false;
        const uint32_t edge = Load32(hit + 20);
        if (Load8(hit) == 0 || edge == kNone || edge == kNoneShort)
            return false;
        const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(hit + 16)));
        if ((Load16(Load32(paths + 16) + edge * 16 + 4) & kIsCorner) == 0)
            return false;
        if (int32_t(edge) < 0)
        {
            ctx.r3.u64 = 0;
            return false;
        }
        if (!True(Call(ctx, base, area_edge_find_place, paths, edge, Load32(place), vector, other, wall, side)))
            return false;
        Copy(corner, other, 12);
        Store16(corner + 12, Load16(Load32(place) + 12));
        Store16(corner + 14, kNoneShort);
        return true;
    };
    const auto FindByObject = [&] {
        if (Load8(search + 2270) == 0)
            return false;
        const uint32_t which = uint32_t(Short(place + 4)), found = search + 2272 + which * 112;
        StoreFloat(other + 8, Real(kZero));
        StoreFloat(other, Single(Real(found + 84) * Real(kMinusOne)));
        StoreFloat(other + 4, Single(Real(found + 88) * Real(kMinusOne)));
        Call(ctx, base, vector3d_normalize, other);
        const auto IsTowardsEnemy = [&] {
            const double z = Single(Real(vector + 8) * Real(other + 8));
            const double y = Single(Real(other + 4) * Real(vector + 4) + z);
            return Single(Real(other) * Real(vector) + y) > Real(k45Degrees);
        };
        if (!(ctx.f1.f64 > Real(kZero)) || (hasEnemy && !IsTowardsEnemy()))
        {
            Store16(place + 102, 0);
            return false;
        }
        if (!True(Call(ctx, base, reference_frame_point_to_local, space, found + 96, vector))
            || !True(Call(ctx, base, reference_frame_vector_to_local, space, other, wall))) return false;
        Copy(corner, vector, 12);
        Store16(corner + 12, space);
        Store16(corner + 14, kNoneShort);
        Store8(side, Load16(search + 5856 + which * 2));
        return true;
    };
    // Find the corner. If there is none, the place stays as it is
    if (!((Load16(place + 6) & kIsMovingCover) != 0 ? FindByObject() : FindByWall()) || Load8(side) == 0)
        return ctx.r3.u32;

    const int32_t leans = int8_t(Load8(side));
    const bool stands = Load16(search) == 0 || Load16(search) == 3;
    // Note how to lean
    Copy(place + 124, wall, 12);
    Store8(place + 104, stands ? 1 : 0);
    Store16(place + 102, uint32_t(leans));
    Copy(place + 108, corner, 16);
    ctx.r3.u64 = Load32(wall + 8);  // a leftover of the original
    if (leans != 1 && leans != 2)
        return ctx.r3.u32;
    // A step back from the wall, and then to the side
    // (leans is 1 for one side and 2 for the other)
    const double x = Real(wall), y = Real(wall + 4), away = Real(kAway), aside = Real(kQuarter);
    const double sideX = stands ? -y : y, sideY = stands ? x : -x;
    const double backX = Single(ppc::Fnmsub(x, away, Real(corner))), backY = Single(ppc::Fnmsub(y, away, Real(corner + 4)));
    StoreFloat(vector + 8, Single(ppc::Fnmsub(Real(wall + 8), away, Real(corner + 8))));
    StoreFloat(vector, leans == 1 ? Single(ppc::Fnmsub(sideX, aside, backX)) : Single(sideX * aside + backX));
    StoreFloat(vector + 4, leans == 1 ? Single(ppc::Fnmsub(sideY, aside, backY)) : Single(sideY * aside + backY));
    return Call(ctx, base, object_marker_point_get, uint32_t(Load16(Load32(place) + 12)), vector, place + 12);
})

// Begins a step of a command script: "go to that point" and the like.
//   In:  r3 handle: the actor
//        r5 the step: {its kind (1 byte), .., +36 a point, +40 another one}
//        r6 state: what the actor remembers of it: {.., +6 bits (2 bytes), +8 where to}
//        r7 script: the running script
//   Out: r3 = 1 if it can do that
// (name unconfirmed)
H3_REPLACE_INT(82565518, script_begin_move, {
    constexpr int32_t kGoTo = 1, kGoToAndFace = 2, kGoToAndLook = 3, kGoByPoints = 19;
    constexpr uint32_t kIsMoving = 1 << 0, kIsSwarmMove = 1 << 9;
    const uint32_t handle = ctx.r3.u32, step = ctx.r5.u32, state = ctx.r6.u32, script = ctx.r7.u32, actor = Actor(ctx, handle);
    const uint32_t running = TlsElement(ctx, tls::kCommandScripts, script, 392);
    GuestFrame frame(ctx, base, 48);
    const auto IsPoint = [&](uint32_t offset) { return True(Call(ctx, base, cs_point_reference_valid, Load32(step + offset))); };
    // Do the points exist?
    if (!IsPoint(36))
        return 0;
    const int32_t kind = int8_t(Load8(step));
    if ((kind == kGoToAndFace || kind == kGoToAndLook || kind == kGoByPoints) && !IsPoint(40))
        return 0;
    if (Load32(actor + 24) != kNone)
    {
        // A swarm only gets the point
        if (kind != kGoTo)
            return 0;
        const uint32_t point = Load32(step + 36), sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
        Copy(state + 8, Load32(sets + (point >> 16) * 52 + 36) + (point & 0xFFFF) * 60 + 32, 16);
        Store16(state + 6, Load16(state + 6) | kIsSwarmMove);
        return 1;
    }
    const uint32_t isThere = frame.Address(0);
    Store8(isThere, 0);
    if (kind == kGoToAndLook)
        Store16(state + 2, 0);
    // It is on its way
    if (True(Call(ctx, base, actor_go_to_script_point, handle, step, script, isThere)))
    {
        Store16(state + 6, Load16(state + 6) | kIsMoving);
        return 1;
    }
    // It can't go there. That is only all right if it stands there already, or if the script says so
    if (Load8(running + 330) == 0 && Load8(isThere) == 0)
        return 0;
    Store16(state + 6, Load16(state + 6) & ~kIsMoving);
    return 1;
})

// Lets an actor say one of the lines that the level's makers have prepared, in its own voice.
//   In:  r3 handle: the actor
//        r4 how: handed on
//        r5 more: handed on
//        r6 name: the name of the line
//        r7 durationTo: where to put how long it takes, or 0
//   Out: r3 = 1 if it has such a line
// (name unconfirmed)
H3_REPLACE_INT(82567A88, actor_say_prepared_line, {
    const uint32_t handle = ctx.r3.u32, how = ctx.r4.u32, more = ctx.r5.u32, name = ctx.r6.u32, durationTo = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (durationTo != 0)
        StoreFloat(durationTo, Real(kZero));
    const uint32_t scenario = Load32(kScenario);
    if (int32_t(Load32(scenario + 1636)) <= 0)
        return 0;
    const uint32_t unit = Load32(Actor(ctx, handle) + 20);
    // The level has a tag for these lines {how many, 20 bytes each: its name, .., what is said for each voice}
    const uint32_t tag = unit != kNone ? Load32(Load32(scenario + 1640) + 12) : kNone;
    if (tag == kNone)
        return 0;
    // An entry whose first number is the one that is wanted, or 0
    const auto Find = [](uint32_t list, uint32_t size, uint32_t wanted) -> uint32_t {
        const int32_t count = int32_t(Load32(list));
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t entry = Load32(list + 4) + uint32_t(i) * size; Load32(entry) == wanted)
                return entry;
        return 0;
    };
    const uint32_t line = Find(TagData(tag), 20, name);
    if (line == 0)
        return 0;
    // How it sounds: the voice decides first, then the character, then the line, then the usual way
    uint32_t usual = 0;
    if (const uint32_t globals = Load32(kGameGlobalsTag); globals != 0 && int32_t(Load32(globals + 200)) > 0)
        usual = Load32(Load32(globals + 204) + 124);
    uint32_t effect = IsSet(Load32(line + 16)) ? Load32(line + 16) : usual;
    const uint32_t data = Data(ctx, unit), voice = data + uint32_t(Short(data + 1022));
    if (Load32(voice) == kNone)
        return 0;
    if (IsSet(Load32(voice + 8)) || !IsSet(effect))
        effect = Load32(voice + 8);
    // What this voice says
    const uint32_t spoken = Find(line + 4, 24, Load32(TagData(Load32(voice)) + 32));
    if (spoken == 0 || Load32(spoken + 16) == kNone)
        return 0;
    if (IsSet(Load32(spoken + 20)))
        effect = Load32(spoken + 20);
    ctx.f1.f64 = Real(kOne);
    ctx.f2.f64 = Real(kOne);
    Call(ctx, base, actor_say_sound, handle, how, more, Load32(spoken + 16), effect);
    if (durationTo != 0)
        StoreFloat(durationTo, ctx.f1.f64);
    return 1;
})
