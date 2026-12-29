// How AI characters find their way: the search itself. It looks at the sectors of the ground around the begin, always goes on from the one
// that seems best, and stops when it has reached the goal ("A*").
//
// It calls other functions of the game and changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/way_links.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820C1300, reference_frame_point_to_local);
H3_GAME_FUNCTION(820C4E80, marker_points_vector);
H3_GAME_FUNCTION(820CD828, ai_point_distance_squared);
H3_GAME_FUNCTION(8250B318, ground_is_broken);
H3_GAME_FUNCTION(82551F78, ai_heap_sift_up);
H3_GAME_FUNCTION(82552058, ai_heap_sift_down);
H3_GAME_FUNCTION(82552180, path_get_next_steps);
H3_GAME_FUNCTION(82552C50, segment_closest_point);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    // The search. All of it is one big piece of memory
    //   {+0 how wide the character is, +32 a place to avoid, +48 how far around that, +56 how much worse it is there, +60 the longest way,
    //    +64 cost of a jump, +69 (byte) floors that can break are no problem, +70 has a longest way, +72 avoids a place, +73 may use narrow links,
    //    +80 the goal, +108 its sector, +112 how near is near enough, +116 has a goal, +120 links that it mustn't use,
    //    +148 the best place until now, +152 how far from the goal, +156 its cost, +160 where, +178 how many places, +180 the places}
    constexpr uint32_t kHeap = 0x220B4;       // {how many + 1, ..}, then from the second on: {place, cost}, the cheapest first
    constexpr uint32_t kHash = 0x240BA;       // finds the place of a sector: 8192 numbers of places
    constexpr uint32_t kSearchBits = 0x280BC, kEdgeCosts = 0x280D8, kEdgeCostCount = 0x280E8;
    constexpr int32_t kMostPlaces = 2048, kMostWaiting = 2048;
    // A place: {+2 the one before, +4 the sector before, +8 its sector, +12 .., +16 kind of the link, +20 edge, +24 where, +40
    // length of the last piece, +44 nearest to the place to avoid, +48 length of the way, +52 cost of the way, +56 cost with the
    // rest to the goal, +60 the same as a whole number, +62 number of steps, +64 where in the heap, or -1}
    constexpr uint32_t kPlaceSize = 68;
    // A link to another sector: {+0 that sector, +4 bits, +8 kind, +10 .., +12 edge, +16 begin of the edge, +28 .., +32 to its end,
    // +44 is narrow, +45 but may be used}
    constexpr uint32_t kLinkSize = 48;
    constexpr uint32_t kNoneShort = 0xFFFF;
    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kFive = 0x82024264, kTen = 0x82022850, kSixteen = 0x82022BA0;
    constexpr uint32_t kLeastWidth = 0x8203385C;  // 0.2

    uint32_t PlaceOf(uint32_t search, int32_t which) { return search + 180 + uint32_t(which) * kPlaceSize; }
    uint32_t HeapEntry(uint32_t search, int32_t which) { return search + kHeap + 2 + uint32_t(which) * 4; }

    // The square of a vector's length. The game adds the parts in this order
    double SquareSum(double x, double y, double z) { return Single(x * x + Single(z * z + Single(y * y))); }

    // The distance of two places that may be in moving parts of the level
    double Distance(PPCContext& ctx, uint8_t* base, uint32_t from, uint32_t to)
    {
        Call(ctx, base, ai_point_distance_squared, from, to);
        return Single(std::sqrt(ctx.f1.f64));
    }

    // Keeps a value between two others. If they are the wrong way round, the upper one wins
    double Clamp(double value, double least, double most)
    {
        const double raised = value > least ? value : least;
        return raised < most ? raised : most;
    }
}

// Searches a way, from the places that are waiting in the search until the goal is reached or nothing better can come.
//   In:  r3 the search
//   Out: r3 = 1 if it has found the goal or a place that is near enough, or if there is no goal
// (name unconfirmed)
H3_REPLACE_INT(82551310, path_search_run, {
    constexpr uint32_t kIsAtPoint = 1 << 1;                // a bit of a jump: it begins at one corner, not along a line
    constexpr uint32_t kClimbs = 1 << way_links::kClimb;  // a bit of the search
    constexpr int32_t kLargestCost = 0x7FFF;
    const uint32_t search = ctx.r3.u32, goal = search + 80;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5280);
    // On the stack: the place in the next sector, and others
    const uint32_t middle = frame.Address(0), direction = frame.Address(24), upper = frame.Address(48), atEdge = frame.Address(112);
    const uint32_t avoided = frame.Address(96), toGoal = frame.Address(128), nearest = frame.Address(144), ownMiddle = frame.Address(168);
    const uint32_t links = frame.Address(208);
    const double width = Real(search) < Real(kLeastWidth) ? Real(kLeastWidth) : Real(search);
    const double jumpCost = Real(search + 64), zero = Real(kZero);
    const auto HasGoal = [&] { return Load8(search + 116) != 0; };

    // Takes the cheapest place out of the heap
    const auto TakeBest = [&] {
        const int32_t waiting = Short(search + kHeap);
        if (waiting <= 1)
            return -1;
        const int32_t id = Short(HeapEntry(search, 1));
        Store16(PlaceOf(search, id) + 64, kNoneShort);
        Store16(search + kHeap, uint32_t(waiting - 1));
        if (waiting - 1 > 1)
        {
            Copy(HeapEntry(search, 1), HeapEntry(search, waiting - 1), 4);
            Call(ctx, base, ai_heap_sift_down, search, 1u);  // let it sink to its place
        }
        return id;
    };
    const auto SetBest = [&](int32_t id, double distance, uint32_t position) {
        StoreFloat(search + 152, distance);
        Store16(search + 148, uint32_t(id));
        Copy(search + 160, position, 16);
    };

    // May the character use this link? "from" is the place where it is
    const auto IsUsable = [&](uint32_t link, uint32_t from, double lengthSquare) {
        const uint32_t sector = Load16(link + 2), bits = Load16(link + 4);
        if ((bits & ground_flags::kBreakable) != 0 && Load8(search + 69) == 0)
        {
            const uint32_t level = Load16(link), paths = Call(ctx, base, structure_bsp_get_pathfinding_data, level);
            const uint32_t entry = Load32(paths + 4) + uint32_t(int32_t(int16_t(sector))) * 8;
            if (True(Call(ctx, base, ground_is_broken, level, paths, entry)))
                return false;
        }
        const bool isTooNarrow = Load8(link + 44) != 0 && Load8(link + 45) == 0 && Load8(search + 73) == 0;
        const double needed = Single(width * Real(kTwo));
        return !(isTooNarrow && lengthSquare < Single(needed * needed));
    };
    const auto IsForbidden = [&](uint32_t link, uint32_t from) {
        // Not back to where it came from, not to where nobody can walk, and not from one step of stairs to the next
        const uint32_t bits = Load16(link + 4);
        if (Load16(link) == Load16(from + 4) && Load16(link + 2) == Load16(from + 6))
            return true;
        if ((bits & ground_flags::kWalkable) == 0 || (Load8(from + 12) != 0 && (bits & ground_flags::kStep) != 0))
            return true;
        const uint32_t list = search + 120;
        const int32_t used = Short(list), count = Short(list + 2);
        if (used <= 0)
            return false;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t entry = list + uint32_t(i) * 8;
            if ((ShiftBit(uint32_t(i)) & uint32_t(used)) != 0 && Load16(link + 8) == Load16(entry + 4) &&
                Load16(link + 10) == Load16(entry + 6) && Load32(link + 12) == Load32(entry + 8))
                return true;
        }
        return false;
    };

    // Where does it cross the edge to the next sector? In the middle, or for long edges where the goal is nearest
    const auto SetMiddle = [&](uint32_t link, double lengthSquare) {
        const double x = Real(link + 32), y = Real(link + 36), z = Real(link + 40), needed = Single(width * Real(kTwo));
        double part = Real(kHalf);
        Store16(middle + 14, kNoneShort);
        Store16(middle + 12, Load16(link + 28));
        if (HasGoal() && lengthSquare > Real(kSixteen) && lengthSquare > Single(needed * needed))
        {
            Call(ctx, base, marker_points_vector, link + 16, goal, toGoal);
            const double margin = Single(width / Single(std::sqrt(lengthSquare)));
            const double along = Single(x * Real(toGoal) + Single(y * Real(toGoal + 4) + Single(z * Real(toGoal + 8))));
            const double square = Single(z * z + Single(x * x + Single(y * y)));
            part = Clamp(Single(along / square), margin, Single(Real(kOne) - margin));
        }
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(middle + i, Single(Real(link + 32 + i) * part + Real(link + 16 + i)));
    };

    // The length of the way to there. For a jump it goes to the edge first
    const auto WayLength = [&](uint32_t link, uint32_t from) {
        const uint32_t own = from + 24;
        const uint32_t kind = Load16(link + 8);
        if (kind != way_links::kJump && kind != way_links::kWallJump)
            return Distance(ctx, base, own, middle);
        const uint32_t paths = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(from + 8)));
        const uint32_t edge = Load32(paths + 76) + Load32(link + 12) * 20;
        const auto Point = [&](uint32_t which) { return Load32(paths + 52) + which * 12; };
        const uint32_t end = Point(Load16(edge + 6));
        uint32_t position = upper;
        if (kind == way_links::kJump && (Load32(edge + 12) & kIsAtPoint) == 0)
        {
            // The nearest point of the edge
            position = atEdge;
            const double endX = Real(end), endY = Real(end + 4), endZ = Real(end + 8);
            const uint32_t begin = Point(Load16(edge + 4));
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(direction + i, Single(Real(begin + i) - Real(end + i)));
            Call(ctx, base, vector3d_normalize, direction);
            const double length = ctx.f1.f64, x = Single(Real(own) - endX), y = Single(Real(own + 4) - endY);
            const double z = Single(Real(own + 8) - endZ);
            const double part = Single(z * Real(direction + 8) + Single(y * Real(direction + 4)));
            const double there = Clamp(Single(x * Real(direction) + part), zero, length);
            StoreFloat(position, Single(Real(direction) * there + endX));
            StoreFloat(position + 4, Single(Real(direction + 4) * there + endY));
            StoreFloat(position + 8, Single(Real(direction + 8) * there + endZ));
        }
        else
        {
            if (kind == way_links::kJump)
                Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(from + 8)));
            Copy(position, end, 12);
        }
        Store16(position + 12, Load32(edge + 16));
        Store16(position + 14, kNoneShort);
        const double x = Single(Real(position) - Real(own)), y = Single(Real(position + 4) - Real(own + 4));
        const double z = Single(Real(position + 8) - Real(own + 8)), rest = Distance(ctx, base, position, middle);
        return Single(rest + Single(std::sqrt(SquareSum(x, y, z))));
    };

    struct Costs
    {
        double length, nearestToAvoided, wayLength, way, total;
    };
    // What this piece costs {in "way"}
    const auto CostOf = [&](uint32_t link, uint32_t from) {
        const uint32_t kind = Load16(link + 8);
        Costs costs{};
        costs.length = WayLength(link, from);
        costs.wayLength = Single(Real(from + 48) + costs.length);
        costs.nearestToAvoided = zero;
        double cost = costs.length;
        if (Load8(search + 72) != 0)
        {
            // How near does it come to the place to avoid?
            const uint32_t part = Load16(from + 36);
            Call(ctx, base, reference_frame_point_to_local, part, middle, ownMiddle);
            Call(ctx, base, reference_frame_point_to_local, part, search + 32, avoided);
            Call(ctx, base, segment_closest_point, from + 24, ownMiddle, avoided, nearest);
            const auto Far = [&](uint32_t axis) { return Single(Real(nearest + axis) - Real(avoided + axis)); };
            const double square = SquareSum(Far(0), Far(4), Far(8)), around = Real(search + 48);
            double far = Real(kLargest), worse = zero;
            if (square < Single(around * around))
            {
                far = Single(std::sqrt(square));
                worse = Single(Single(Real(kOne) - Single(far / around)) * Real(search + 56));
            }
            cost = Single(Single(worse + Real(kOne)) * costs.length);
            costs.nearestToAvoided = Real(from + 44) > far ? far : Real(from + 44);
        }
        // Who climbs along walls better stays on those that the makers of the level drew for that
        if ((Load32(search + kSearchBits) & kClimbs) != 0 && (Load16(link + 4) & ground_flags::kUser) == 0)
            cost = Single(cost * Real(kTwo));
        if (jumpCost > zero && (kind == way_links::kJump || kind == way_links::kHoist || kind == way_links::kWallJump))
            cost = Single(cost + jumpCost);
        if (kind == way_links::kHoist && Short(search + kEdgeCostCount) > 0)
            for (uint32_t i = 0; i < 4; ++i)
            {
                // Others are on their way up this wall already, or it is their only one
                const uint32_t entry = search + kEdgeCosts + i * 4;
                if (Byte(entry + 2) != Short(link + 10) || Short(entry) != int32_t(Load32(link + 12)))
                    continue;
                const int32_t extra = Byte(entry + 3);
                if (extra > 0)
                    cost = Single(double(extra) * Real(kThree) + cost);
                else if (extra < 0)
                    cost = Single(cost - jumpCost);
                break;
            }
        costs.way = Single(Real(from + 52) + cost);
        costs.total = costs.way;
        return costs;
    };

    // Finds the place of this sector, or makes a new one. -1 if it has been reached in a cheaper way already
    const auto FindPlace = [&](uint32_t link, int32_t cost) {
        uint32_t slot = (Load16(link + 2) & 0x3FF) * 8;
        const auto SlotAt = [&] { return search + kHash + slot * 2; };
        for (; Load16(SlotAt()) != kNoneShort; slot = (slot + 1) & 0x1FFF)
        {
            const int32_t id = Short(SlotAt());
            const uint32_t place = PlaceOf(search, id);
            if (Load16(place + 8) == Load16(link) && Load16(place + 10) == Load16(link + 2))
                return cost < Short(place + 60) && Load16(place + 64) != kNoneShort ? id : -1;
        }
        const int32_t id = Short(search + 178);
        if (id >= kMostPlaces)
            return -1;
        Store16(search + 178, uint32_t(id + 1));
        Store16(SlotAt(), uint32_t(id));
        Store16(PlaceOf(search, id) + 64, kNoneShort);
        return id;
    };

    double goalDistance = zero;
    // Goes over a link into the next sector
    const auto Follow = [&](uint32_t link, int32_t fromId) {
        const uint32_t from = PlaceOf(search, fromId);
        if (IsForbidden(link, from))
            return;
        const double x = Real(link + 32), y = Real(link + 36), z = Real(link + 40);
        const double lengthSquare = Single(z * z + Single(x * x + Single(y * y)));
        if (!IsUsable(link, from, lengthSquare))
            return;
        SetMiddle(link, lengthSquare);
        Costs costs = CostOf(link, from);
        if (HasGoal())
        {
            goalDistance = Distance(ctx, base, middle, goal);
            costs.total = Single(goalDistance + costs.way);
        }
        const int32_t cost = int32_t(ppc::Fctiwz(Single(costs.total * Real(kTen))));
        if (cost >= kLargestCost || (Load8(search + 70) != 0 && costs.wayLength > Real(search + 60)))
            return;
        const int32_t id = FindPlace(link, cost);
        if (id == -1)
            return;
        const uint32_t place = PlaceOf(search, id);
        Store16(place + 2, uint32_t(fromId));
        Copy(place + 4, from + 8, 4);
        Copy(place + 8, link, 4);
        Store8(place + 12, (Load16(link + 4) & ground_flags::kStep) != 0 ? 1 : 0);
        Store8(place + 13, 0);
        Copy(place + 16, link + 8, 8);
        Copy(place + 24, middle, 16);
        StoreFloat(place + 40, costs.length);
        StoreFloat(place + 44, costs.nearestToAvoided);
        StoreFloat(place + 48, costs.wayLength);
        StoreFloat(place + 52, costs.way);
        StoreFloat(place + 56, costs.total);
        Store16(place + 60, uint32_t(cost));
        // A jump and the like is a step of its own
        const uint32_t kind = Load16(place + 16);
        const bool isSpecial = kind == way_links::kJump || kind == way_links::kHoist || kind == way_links::kWallJump;
        Store16(place + 62, uint32_t(Load16(from + 62)) + (isSpecial ? 2 : 1));

        // Into the heap, or up in it
        if (Load16(place + 64) != kNoneShort)
        {
            const uint32_t slot = Load16(place + 64);
            Store16(HeapEntry(search, int16_t(slot)) + 2, uint32_t(cost));
            Call(ctx, base, ai_heap_sift_up, search, slot);
        }
        else if (const int32_t slot = Short(search + kHeap); slot < kMostWaiting)
        {
            Store16(search + kHeap, uint32_t(slot + 1));
            Store16(HeapEntry(search, slot), uint32_t(id));
            Store16(HeapEntry(search, slot) + 2, uint32_t(cost));
            Call(ctx, base, ai_heap_sift_up, search, uint32_t(slot));
        }
        if (HasGoal() && Real(search + 112) > zero && goalDistance < Real(search + 152))
        {
            StoreFloat(search + 156, costs.total);
            SetBest(id, goalDistance, place + 24);
        }
    };

    for (int32_t id = TakeBest(); id != -1; id = TakeBest())
    {
        const uint32_t place = PlaceOf(search, id);
        if (HasGoal())
        {
            if (Load16(place + 8) == Load16(search + 108) && Load16(place + 10) == Load16(search + 110))
            {
                SetBest(id, zero, goal);
                break;
            }
            // All others are much worse than the best that it has: this won't get better
            const double best = Real(search + 152) < Real(kFive) ? Real(kFive) : Real(search + 152);
            if (Real(place + 56) > Single(best * Real(kTen) + Real(search + 156)))
                break;
        }
        const int32_t count = int16_t(Call(ctx, base, path_get_next_steps, place, links, search));
        for (int32_t i = 0; i < count; ++i)
            Follow(links + uint32_t(i) * kLinkSize, id);
    }
    if (!HasGoal())
        return 1;
    return Real(search + 152) > Real(search + 112) ? 0 : 1;
})
