// Medium-sized functions from many places: how AI characters fly, search a way, become alert and hit, which weapons a player may
// take, how much memory a picture needs, and more.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82086FF0, format_get_element_sizes);
H3_GAME_FUNCTION(82087708, texture_align_dimensions);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A9D08, team_get_allegiance_kind);
H3_GAME_FUNCTION(820AE510, actor_get_current_weapon);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B4560, actor_has_weapon_that_shoots);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820B47C8, prop_is_attached);
H3_GAME_FUNCTION(820B4F70, actor_key_slot_set);
H3_GAME_FUNCTION(820C0430, character_get_weapon_properties);
H3_GAME_FUNCTION(820C4370, tick_part_of_second);
H3_GAME_FUNCTION(820D36E0, shake_offset_update);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(8221A048, game_difficulty_get_real_value);
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(8228FA80, range_fraction_wrapped);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(8234ADC8, weapon_counts_toward_maximum);
H3_GAME_FUNCTION(8234B158, weapon_can_be_dual_wielded);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82501738, actor_squad_has_low_rank_member);
H3_GAME_FUNCTION(82518F20, actor_get_swarm_properties);
H3_GAME_FUNCTION(82525328, object_axes_from_ground_normal);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;


    // Rounds up to a multiple of a power of two
    uint32_t RoundUp(uint32_t value, uint32_t step) { return (value + step - 1) & ~(step - 1); }

    // How many times must 1 be doubled to reach a number? For 5 that is 3, since 8 is the first that is large enough
    uint32_t DoublingsFor(uint32_t value) { return 32 - uint32_t(std::countl_zero(value - 1)); }

    // Bits of a weapon's tag (at +428) that say how it may be carried
    uint32_t WeaponBits(const PPCContext& ctx, uint32_t weapon) { return Load32(TagData(Load32(Data(ctx, weapon))) + 428); }
    // Is it one that a player carries in the hands like any other? Bits 4 and 13: it is not
    bool IsOrdinaryWeapon(uint32_t bits) { return (bits & 0x10) == 0 && (bits & 0x2000) == 0; }

    // How far apart are two points? The square of it, which is enough to compare
    double DistanceSquared(uint32_t a, uint32_t b)
    {
        const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(y * y + Single(x * x + Single(z * z)));
    }
}

// Works out how much memory a picture needs that the graphics chip reads: the picture itself, and its smaller copies, each half as
// large as the one before, which are used when it is seen from far away.
//   In:  r3 width; r4 height; r5 depth, or how many pictures lie on each other; r6 how many sizes (0 = down to the smallest); r7
//        format; r8 kind (0 a row, 1 flat, 2 with depth, 3 the six sides of a cube); r9 whether its blocks are in the order that
//        the chip likes best; r10 whether the smallest copies share one place. On the stack: how wide the border is, how many
//        bytes a row has (0 = work it out), and where to put: the length of a row, the size of the picture, that of the copies
//   Out: r3 how many sizes
// (name unconfirmed)
H3_REPLACE_INT(82087398, texture_compute_sizes, {
    const uint32_t width = ctx.r3.u32, height = ctx.r4.u32, depth = ctx.r5.u32, format = ctx.r7.u32, kind = ctx.r8.u32;
    const uint32_t ordered = ctx.r9.u32, shared = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t border = Load32(stack + 84);
    uint32_t levels = ctx.r6.u32, rowBytes = Load32(stack + 100);
    // Several pictures: flat ones that lie on each other, or a cube
    const bool layered = kind == 1 && depth > 1, many = layered || kind == 3;
    const uint32_t layers = many ? 1 : depth;
    const uint32_t bitsPerPixel = Load8(0x82001EE9 + format * 2);

    // The sizes without the border, and the next power of two for each
    const uint32_t innerWidth = width - border * 2, innerHeight = height - border * 2;
    uint32_t widthPower = DoublingsFor(innerWidth) + border, heightPower = DoublingsFor(innerHeight) + border;
    uint32_t innerDepth = 1, depthPower = 0;
    if (kind == 2)
    {
        innerDepth = layers - border * 2;
        depthPower = DoublingsFor(innerDepth) + border;
    }
    GuestFrame frame(ctx, base, 176);
    const uint32_t depthAt = frame.Address(0), heightAt = frame.Address(4), widthAt = frame.Address(8), step = frame.Address(12);
    Store32(step, layered);
    Store32(widthAt, ShiftBit(widthPower));
    Store32(heightAt, ShiftBit(heightPower));
    Store32(depthAt, ShiftBit(depthPower));
    // Only a small picture whose copies share one place needs powers of two
    if (!((Load32(widthAt) <= 16 || Load32(heightAt) <= 16) && shared != 0))
    {
        const uint32_t fromRow = bitsPerPixel != 0 ? rowBytes * 8 / bitsPerPixel : 0;
        Store32(widthAt, rowBytes == 0 ? width : fromRow);
        Store32(heightAt, height);
        Store32(depthAt, layers);
    }
    // Round them up to whole blocks
    Call(ctx, base, texture_align_dimensions, widthAt, heightAt, depthAt, bitsPerPixel, format, kind, ordered);
    const uint32_t row = Load32(widthAt);
    if (rowBytes == 0)
        rowBytes = row * bitsPerPixel >> 3;

    // The picture itself. The chip wants most kinds to begin at a multiple of 4096
    uint32_t size = 0, copies = 0;
    bool simple = false;
    if (kind == 2)
        size = RoundUp(rowBytes * Load32(depthAt) * Load32(heightAt), 4096);
    else if (ordered != 0 || many)
        size = RoundUp(rowBytes * Load32(heightAt), 4096) * Load32(depthAt);
    else if (kind == 1 && levels == 1 && shared == 0 && border == 0)
    {
        // A flat one without copies: only as many rows as it has, in whole blocks
        Call(ctx, base, format_get_element_sizes, format, widthAt, step);
        size = RoundUp(height, Load32(step)) * rowBytes;
        simple = true;
    }
    else
        size = rowBytes * Load32(depthAt) * Load32(heightAt);
    if (many)
        size *= depth;

    if (!simple && levels != 1)
    {
        // How many copies are there down to the smallest one?
        if (levels == 0)
        {
            uint32_t largest = innerHeight > innerDepth ? innerHeight : innerDepth;
            if (innerWidth > largest)
                largest = innerWidth;
            levels = 32 - uint32_t(std::countl_zero(largest));
        }
        uint32_t layersLeft = layers;
        for (uint32_t left = levels - 1; left != 0; --left)
        {
            // The rest is in the shared place
            if (shared != 0 && (widthPower <= 4 || heightPower <= 4))
                break;
            // Half as large in each direction, but at least one
            widthPower -= widthPower != 0;
            heightPower -= heightPower != 0;
            if (layersLeft > 1)
                layersLeft >>= 1;
            Store32(widthAt, layersLeft);
            Store32(heightAt, ShiftBit(widthPower));
            Store32(depthAt, ShiftBit(heightPower));
            copies += Call(ctx, base, texture_align_dimensions, heightAt, depthAt, widthAt, bitsPerPixel, format, kind, ordered);
        }
        // Flat ones that lie on each other come in groups of four
        if (many)
            copies *= RoundUp(depth, Load32(step) != 0 ? 4 : 1);
    }
    Store32(Load32(stack + 108), row);
    Store32(Load32(stack + 116), size);
    Store32(Load32(stack + 124), copies);
    return levels;
})

// A player stands at a weapon. Takes back the offers that don't fit to what the player carries already.
//   In:  r3 player; r4 weapon; r5 four bytes, for the right and the left hand each: +0, +1 swap it, +2, +3 take it as a second one
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821DC878, player_limit_weapon_offers, {
    const uint32_t weapon = ctx.r4.u32, offers = ctx.r5.u32;
    const uint32_t data = Data(ctx, Load32(TlsElement(ctx, kPlayers, ctx.r3.u32, 880) + 40));
    uint32_t result = data + 604;
    // The four places for weapons begin at +608; +602 says which of them each hand holds, +606 which one it will hold next
    uint32_t held[2], next[2];
    for (uint32_t hand = 0; hand < 2; ++hand)
    {
        const int32_t heldPlace = Byte(data + 602 + hand), nextPlace = Byte(data + 606 + hand);
        held[hand] = heldPlace == -1 ? kNone : Load32(data + uint32_t(heldPlace + 152) * 4);
        next[hand] = nextPlace == -1 ? kNone : Load32(data + uint32_t(nextPlace + 152) * 4);
        // Bit 13: a weapon that can't be swapped, such as a heavy one that was torn off
        if (held[hand] == kNone || (WeaponBits(ctx, held[hand]) & 0x2000) == 0)
            continue;
        const uint32_t bits = WeaponBits(ctx, weapon);
        if ((bits & 0x2000) == 0 && (bits & 8) == 0)
            Store8(offers + hand + 2, 0);
        Store8(offers + hand, 0);
    }
    // Somebody in a vehicle takes nothing, and nobody does while the game forbids it
    const uint32_t rules = Load32(data + 16) == kNone ? TlsSlot(ctx, tls::kPlayersGlobals) : 0;
    if (Load32(data + 16) != kNone || (rules != 0 && Load8(rules + 6) != 0))
    {
        for (uint32_t hand = 0; hand < 2; ++hand)
        {
            Store8(offers + hand, 0);
            Store8(offers + hand + 2, 0);
        }
    }
    // How many ordinary weapons does the player carry? One that is only the second of a pair counts too, unless this one would
    // take its place
    int32_t carried = 0;
    for (uint32_t place = 0; place < 4; ++place)
    {
        const uint32_t other = Load32(data + 608 + place * 4);
        if (other == kNone || !IsOrdinaryWeapon(WeaponBits(ctx, other)))
            continue;
        result = Call(ctx, base, weapon_can_be_dual_wielded, weapon);
        if (!(True(result) && other == held[1] && other == next[1]))
            ++carried;
    }
    if (carried < 2)
        return result;
    // Both places are taken. The right hand: a weapon of the special kind can't be swapped for an ordinary one
    result = Call(ctx, base, weapon_counts_toward_maximum, weapon);
    if (True(result))
    {
        Store8(offers, 0);
        if (held[0] != kNone)
        {
            const uint32_t bits = WeaponBits(ctx, held[0]);
            if ((bits & 8) == 0 && !IsOrdinaryWeapon(bits))
                Store8(offers + 2, 0);
        }
    }
    // The left hand
    if (held[1] != kNone && IsOrdinaryWeapon(WeaponBits(ctx, held[1])))
        Store8(offers + 1, 0);
    return result;
})

// Lets a flying AI character sway a little by chance, and notices when it doesn't get away from its place.
//   In:  r3 character; r4 its object
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82526458, actor_flight_sway_update, {
    const uint32_t handle = ctx.r3.u32, object = ctx.r4.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t flight = Load32(data + 368) == 0 ? data + uint32_t(Short(data + 374)) : 0;
    if (flight == 0)
        return handle;
    const uint32_t settings = Call(ctx, base, actor_get_swarm_properties, handle);
    if (settings == 0)
        return 0;
    const double zero = Real(kZero), one = Real(kOne);
    GuestFrame frame(ctx, base, 112);  // the push of this moment, three numbers
    const uint32_t push = frame.Address(0);
    Copy(push, kZeroVector, 12);
    // Go on with the shaking: between -1 and 1, with a new aim after +32 to +36 seconds
    ctx.f1.f64 = one;
    ctx.f2.f64 = Real(settings + 32);
    ctx.f3.f64 = Real(settings + 36);
    ctx.r7.u64 = 1;
    ctx.r8.u64 = push;
    uint32_t result = Call(ctx, base, shake_offset_update, flight + 100);
    // Too little counts as nothing; how much that is depends on how alert the character is
    const double least = Real(Short(Actor(ctx, handle) + 770) > 1 ? settings + 44 : settings + 40);
    double x = Real(push);
    if (std::fabs(x) < least)
        StoreFloat(push, x = zero);
    double y = Real(push + 4);
    if (std::fabs(y) < least)
        StoreFloat(push + 4, y = zero);
    if (Load16(flight + 36) == 0)
    {
        // It stands still: turn that way, and fly straight ahead
        result = Call(ctx, base, vector3d_normalize, push);
        if (ctx.f1.f64 > zero)
        {
            Copy(flight + 128, push, 12);
            result = Call(ctx, base, object_axes_from_ground_normal, object, flight);
            StoreFloat(flight + 152, Real(settings + 28));
            StoreFloat(flight + 156, zero);
            StoreFloat(flight + 160, zero);
        }
    }
    else
    {
        // It flies already: add the push to where it wants to go
        const double strength = Real(settings + 28), z = Real(push + 8);
        StoreFloat(flight + 152, Single(Real(flight + 152) + Single(strength * x)));
        StoreFloat(flight + 156, Single(Real(flight + 156) + Single(strength * y)));
        StoreFloat(flight + 160, Single(Real(flight + 160) + Single(z * strength)));
    }
    // Never more than full speed in any direction
    const double lowest = Real(0x82032938);  // -1
    for (uint32_t i = 152; i <= 160; i += 4)
    {
        double speed = Real(flight + i);
        if (!(speed > lowest))
            speed = lowest;
        else if (!(speed < one))
            speed = one;
        StoreFloat(flight + i, speed);
    }
    const double vx = Real(flight + 152), vy = Real(flight + 156), vz = Real(flight + 160);
    if (!(Single(std::sqrt(Single(vz * vz + Single(vx * vx + Single(vy * vy))))) > zero))
        return result;

    // It wants to move. Did it get away from the place that was noted (+180)? The tag says how far and in how many seconds
    double far = Real(settings + 52), seconds = Real(settings + 48);
    if (!(far > zero))
        far = Real(0x82022838);
    if (!(seconds > zero))
        seconds = Real(0x820242D8);
    const double dx = Single(Real(flight + 180) - Real(flight + 20)), dy = Single(Real(flight + 184) - Real(flight + 24));
    const double dz = Single(Real(flight + 188) - Real(flight + 28));
    if (Single(dx * dx + Single(dz * dz + Single(dy * dy))) < Single(far * far))
        Store16(flight + 176, Load16(flight + 176) + 1);
    else
    {
        // Yes: note the new place
        Store16(flight + 176, 0);
        Copy(flight + 180, flight + 20, 12);
    }
    // No, for too long: ask for help, and wake the object up
    const double ticksPerSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
    const int32_t longest = objects::TruncateToInt32(Single(ticksPerSecond * seconds + Real(kHalf)));
    if (Short(flight + 176) > longest && object != kNone)
    {
        const uint32_t again = Data(ctx, object);
        Store32(again + 276, Load32(again + 276) | 0x40);
        result = Call(ctx, base, object_wake, object);
    }
    return result;
})

// Makes the lines of a box, to draw it: two points for each of its 12 edges.
//   In:  r3 the box {x from, x to, y from, y to, z from, z to}; r5 where to put the 24 points
//   Out: r3 = 12, how many lines
// (name unconfirmed)
H3_REPLACE_INT(8217CA00, box_make_lines, {
    const uint32_t box = ctx.r3.u32, points = ctx.r5.u32;
    // Read everything first, as the points could overlap the box
    uint32_t sides[6];
    for (uint32_t i = 0; i < 6; ++i)
        sides[i] = Load32(box + i * 4);
    // A corner's number has one bit for each direction: 1 = x to, 2 = y to, 4 = z to
    constexpr uint8_t kEdges[24] = {0, 2, 2, 3, 3, 1, 1, 0, 0, 4, 1, 5, 2, 6, 3, 7, 4, 5, 5, 7, 7, 6, 6, 4};
    for (uint32_t i = 0; i < 24; ++i)
        for (uint32_t axis = 0; axis < 3; ++axis)
            Store32(points + i * 12 + axis * 4, sides[axis * 2 + (kEdges[i] >> axis & 1)]);
    return 12;
})

// Adds a step to a search for a way around obstacles, if that is worth it. The search keeps up to 64 steps, and a list of those
// that reached the goal's place, with the shortest way first.
//   In:  r3 search: +12 the goal {x, y}, +28 where the goal is, +32 the best step and +36 how far that is from the goal, +46 how
//        many steps, +48 the steps (56 bytes each), +3632 the list; f1 how long the way is so far; r4 the point; r5 passed on; r6
//        which obstacle the step is at, or -1; r7 on which side of it; r8, r9 passed on; on the stack: the step before, or -1
//   Out: r3 the new step's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(82575E38, path_search_add_step, {
    const uint32_t search = ctx.r3.u32, point = ctx.r4.u32, givenWord = ctx.r5.u32, obstacleBits = ctx.r6.u32, side = ctx.r7.u32 & 0xFF;
    const uint32_t givenByte = ctx.r8.u32, givenShort = ctx.r9.u32, beforeBits = Load16(ctx.r1.u32 + 86);
    const double lengthSoFar = ctx.f1.f64;
    const uint32_t newStep = Load16(search + 46);
    if (int16_t(newStep) >= 64)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    // In a step: +0 point, +12, +16 direction to the goal, +24 distance to the goal, +28 obstacle, +32 side, +34 and +36 the next
    // step on each side, +40 length of the way, +44 the step before
    auto step = [&](int32_t index) { return search + 48 + uint32_t(index) * 56; };
    const int32_t obstacle = int16_t(obstacleBits), goal = Short(search + 28), before = int16_t(beforeBits);
    const bool atGoal = obstacle == goal && goal != -1;
    // In which direction is the goal, and how far?
    GuestFrame frame(ctx, base, 144);
    const uint32_t direction = frame.Address(0);
    StoreFloat(direction, Single(Real(search + 12) - Real(point)));
    StoreFloat(direction + 4, Single(Real(search + 16) - Real(point + 4)));
    Call(ctx, base, vector2d_normalize, direction);
    const double distance = ctx.f1.f64;

    // Was the way here already? Then this one leads in a circle
    for (int32_t i = before; i != -1; i = Short(step(i) + 44))
    {
        const int32_t other = Short(step(i) + 28);
        bool compare;
        if (obstacle != -1)
        {
            if (other != obstacle)
                continue;
            // The same obstacle on its other side: no
            if (Load8(step(i) + 32) != side)
                return kNone;
            compare = atGoal;
        }
        else
            compare = other == goal && other != -1;
        // At the goal's obstacle, only a step that comes closer helps
        if (compare && Real(step(i) + 24) < distance)
            return kNone;
    }

    if (atGoal && before != -1)
    {
        // Find the last step that wasn't at this obstacle
        int32_t from = before;
        while (from != -1 && Short(step(from) + 28) == obstacle)
            from = Short(step(from) + 44);
        if (from != -1)
        {
            // Did another way leave from there on the same side? Then that one must not lie between this one and the goal
            const uint32_t nextOnSide = step(from) + (side == 0 ? 36 : 34);
            if (Short(nextOnSide) != -1)
            {
                const uint32_t other = step(Short(nextOnSide));
                const double x = Real(direction), y = Real(direction + 4), ox = Real(other + 16), oy = Real(other + 20);
                const double zero = Real(kZero);
                if (Single(oy * y + Single(ox * x)) > zero)
                {
                    const double px = Real(step(before) + 16), py = Real(step(before) + 20);
                    const double mine = Single(ox * y - Single(oy * x)), its = Single(py * ox - Single(oy * px));
                    if (Single(its * mine) < zero)
                        return kNone;
                }
            }
            // This one is the next step on its side now
            const uint32_t mySide = step(from) + 34 + side * 2;
            if (Short(mySide) == before || Short(mySide) == -1)
                Store16(mySide, newStep);
        }
    }

    // Write the new step
    const uint32_t number = Load16(search + 46), added = step(int16_t(number));
    Store16(search + 46, number + 1);
    Copy(added, point, 12);
    StoreFloat(added + 24, distance);
    StoreFloat(added + 40, Single(distance + lengthSoFar));
    Store32(added + 12, givenWord);
    Copy(added + 16, direction, 8);
    Store16(added + 28, obstacleBits);
    Store8(added + 32, side);
    Store16(added + 30, givenShort);
    Store16(added + 44, beforeBits);
    Store16(added + 46, 0);
    Store16(added + 48, 0);
    Store16(added + 50, 0xFFFF);
    Store8(added + 52, 0);
    Store8(added + 33, givenByte);
    Store16(added + 34, 0xFFFF);
    Store16(added + 36, 0xFFFF);
    // Is it the closest one at the goal's obstacle?
    if (atGoal && Real(added + 24) < Real(search + 36))
    {
        StoreFloat(search + 36, Real(added + 24));
        Store16(search + 32, number);
    }

    // Put it at the end of the list, and move it up while it is better than the one above it. The one above number n is number
    // (n - 1) / 2, so the best one is always at the top
    const uint32_t list = search + 3634;
    int32_t place = Short(search + 3632);
    if (place >= 64)
        return number;
    Store16(search + 3632, uint32_t(place) + 1);
    Store16(list + uint32_t(place) * 2, number);
    while (place > 0)
    {
        const int32_t above = (place - 1) >> 1;
        const uint32_t mine = Load16(list + uint32_t(place) * 2), upper = Load16(list + uint32_t(above) * 2);
        if (!(Real(step(int16_t(upper)) + 40) > Real(step(int16_t(mine)) + 40)))
            break;
        Store16(list + uint32_t(above) * 2, mine);
        Store16(list + uint32_t(place) * 2, upper);
        place = above;
    }
    return number;
})

// Something moves through the level's clusters (rooms), each with a list of points. Goes on to the point that is the nearest one
// now, and remembers the one before, so that the two can be mixed.
//   In:  r3 state: +0 part of the level, +1 cluster, +2 which point, +4 a number of that point, +6 .. +10 the same of the one
//        before, +12 how far the change is, 0 to 1; r4 part of the level (upper byte) and cluster (lower byte); r5 position
//   Out: r3 = 1 when there is a new point
// (name unconfirmed)
H3_REPLACE_INT(8215C670, cluster_point_update, {
    const uint32_t state = ctx.r3.u32, where = ctx.r4.u32, position = ctx.r5.u32;
    const int32_t part = int8_t(where >> 8);
    const uint32_t cluster = where & 0xFF;
    // Nowhere: the original gives a byte that it never set
    if (part == -1)
        return Load8(ctx.r1.u32 - 80);
    ppc::FlushModeOff flushModeOff(ctx);
    // The clusters of a part of the level, 220 bytes each: +208 how many points, +212 the points (16 bytes each)
    const uint32_t parts = Load32(Load32(kScenario) + 24);
    const uint32_t here = Load32(TagData(Load32(parts + uint32_t(part) * 108 + 12)) + 184) + cluster * 220;
    // The point it is at, if that still exists
    uint32_t current = 0;
    const int32_t currentPart = Byte(state), currentPoint = Short(state + 2);
    if (currentPart != -1 && currentPoint != -1)
        if (const uint32_t entry = parts + uint32_t(currentPart) * 108; entry != 0 && Load32(entry + 12) != kNone)
            if (const uint32_t tag = TagData(Load32(entry + 12)); tag != 0 && int32_t(Load8(state + 1)) < int32_t(Load32(tag + 180)))
            {
                const uint32_t old = Load32(tag + 184) + Load8(state + 1) * 220;
                if (currentPoint < int32_t(Load32(old + 208)))
                    current = Load32(old + 212) + uint32_t(currentPoint) * 16;
            }
    // Which point is the nearest?
    uint32_t nearest = 0, index = kNone;
    double least = Real(kLargest);
    const int32_t count = int32_t(Load32(here + 208));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t point = Load32(here + 212) + uint32_t(i) * 16;
        const double distance = DistanceSquared(position, point);
        if (distance < least)
        {
            least = distance;
            nearest = point;
            index = uint32_t(i);
        }
    }
    if (nearest == 0)
        return 0;
    // In the same cluster it has to be clearly nearer, or it would jump to and fro between two points
    if (current != 0 && currentPart == part && Load8(state + 1) == cluster &&
        !(least < Single(DistanceSquared(position, current) * Real(0x820586C8))))
        return 0;
    // Remember the old one and take the new one
    const uint32_t oldWhere = Load16(state), oldPoint = Load16(state + 2), oldNumber = Load16(state + 4);
    StoreFloat(state + 12, Real(kZero));
    Store16(state, where);
    Store16(state + 6, oldWhere);
    Store16(state + 2, index);
    Store16(state + 8, oldPoint);
    Store16(state + 10, oldNumber);
    Store16(state + 4, Load16(nearest + 14));
    if (current == 0)
    {
        // There was none: nothing to mix, so both are the new one
        StoreFloat(state + 12, Real(kOne));
        for (uint32_t i = 0; i < 6; i += 2)
            Store16(state + 6 + i, Load16(state + i));
    }
    return 1;
})

// How alert is an AI character now? It rises at once and falls only after a while.
//   In:  r3 character: +48 the area it belongs to, +108 its squad, +770 how alert (0 to 7), +772 for how many ticks
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(825638E8, actor_alertness_update, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle), alertness = actor + 770, ticks = actor + 772;
    uint32_t result = handle;
    ppc::FlushModeOff flushModeOff(ctx);
    // What its own state asks for
    uint32_t own = Load16(0x8202240C + uint32_t(Short(actor + 1178)) * 2);
    // What its squad's state asks for
    uint32_t bySquad = 1;
    if (Load32(actor + 108) != kNone)
        bySquad = Load16(0x8272D280 + uint32_t(Short(TlsElement(ctx, kActorSquads, Load32(actor + 108), 264) + 60)) * 2);
    // On foot, and asleep until now: 1 isn't enough to wake it up
    if (Load32(actor + 904) == kNone && int16_t(own) == 1 && Load16(alertness) == 0)
        own = 0;
    // What it noticed lately
    const uint32_t noticed = Short(actor + 1220) > 0 ? 2 : 0;
    // The most of the three
    uint32_t wanted = int16_t(bySquad) > int16_t(noticed) ? bySquad : noticed;
    if (int16_t(own) > int16_t(wanted))
        wanted = own;
    const int32_t asked = int16_t(wanted);
    if (asked >= 3)
        Store32(ticks, 0);
    else
    {
        // Out of a fight, 3 is the most
        bool byArea = false;
        if (Short(alertness) > 3)
        {
            Store32(ticks, 0);
            Store16(alertness, 3);
        }
        // Its area can say that it must not become calmer than that
        if (Load32(actor + 48) != kNone && Short(alertness) > 0)
        {
            const uint32_t area = TlsElement(ctx, tls::kSquads, Load32(actor + 48), 176);
            result = Call(ctx, base, objective_task_reference_valid, area);
            if (True(result))
            {
                const uint32_t zone = Load32(Load32(kScenario) + 1824) + uint32_t(Short(area + 96)) * 20;
                const uint32_t task = Load32(zone + 12) + uint32_t(Short(area + 98)) * 204;
                result = Call(ctx, base, team_get_allegiance_kind, uint32_t(Load16(actor + 32)), task);
                const int32_t row = Short(0x8272F78C + result * 2);
                const uint32_t least = Load16(0x8272C808 + uint32_t(row) * 2);
                if (asked < int16_t(least))
                {
                    wanted = least;
                    byArea = true;
                }
            }
        }
        if (!byArea)
        {
            // Otherwise its kind of character says it
            constexpr uint32_t kLeast = 0x8272D070;
            uint32_t least = Load16(kLeast);
            result = Call(ctx, base, actor_get_style, handle);
            if (result != 0)
                least = Load16(kLeast + uint32_t(Short(result + 32)) * 2);
            if (Short(alertness) >= int16_t(least) && int16_t(wanted) < int16_t(least))
                wanted = least;
        }
        const uint32_t now = Load16(alertness);
        if (int16_t(wanted) >= int16_t(now))
            Store32(ticks, 0);
        else
        {
            // It becomes calmer one after the other, and only when it was so for some seconds
            const double seconds = Single(double(int16_t(Load32(ticks))));
            const uint32_t clock = TlsSlot(ctx, kGameTime);  // +8 how long a tick is
            wanted = now;
            bool next = int16_t(now) == 2;
            if (int16_t(now) == 3 && !(Single(Real(clock + 8) * seconds) < Real(kZero)))
            {
                wanted = 2;
                next = true;
            }
            if (next && !(Single(Real(clock + 8) * seconds) < Real(0x82022BBC)))
                wanted = 1;
        }
    }
    // The group it belongs to can ask for more
    if (Load32(actor + 2688) != kNone)
    {
        const uint32_t byGroup = Load16(TlsElement(ctx, tls::kCommandScripts, Load32(actor + 2688), 392) + 338);
        if (int16_t(byGroup) > int16_t(wanted))
        {
            wanted = byGroup;
            Store32(ticks, 0);
        }
    }
    const int32_t before = Short(alertness), after = int16_t(wanted);
    if (before == after)
        Store32(ticks, Load32(ticks) + 1);
    else
    {
        // A fight begins
        if (after >= 3 && before < 2)
            result = Call(ctx, base, actor_key_slot_set, handle, 1u, 2u, 3u);
        Store32(ticks, 0);
        Store16(alertness, wanted);
    }
    // The highest: note that it was in a real fight
    if (Short(alertness) >= 7)
        Store8(actor + 827, 1);
    return result;
})

// Should an AI character hit its target with the weapon in its hands (or its fists) now?
//   In:  r3 character
//   Out: r3 = 0 no, 3 yes, 4 yes and at once
// (name from the game's own list of behaviors: "melee_charge")
H3_REPLACE_INT(820C49E0, behavior_melee_charge_wants, {
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    // What its kind can do: +0 bits, +4 how close, +8 how often, +12 closer is at once, +24 seconds between two
    const uint32_t settings = Call(ctx, base, actor_get_charge_properties, handle), target = Load32(actor + 1196);
    if (settings == 0 || target == kNone || True(Call(ctx, base, prop_is_attached, target)))
        return 0;
    const uint32_t unit = Load32(actor + 20);
    if (True(Call(ctx, base, unit_has_active_stimulus, unit)) || Load8(actor + 896) != 0)
        return 0;
    // Bits 0 and 1: in the air, and only some can do it there
    const uint32_t data = Data(ctx, unit), moving = Load8(data + 21);
    if ((moving & 1) != 0 && ((moving & 2) != 0 || (Load32(settings) & 1) == 0))
        return 0;
    // The target as it knows it: +20 what it is, +52 how far
    const uint32_t known = TlsElement(ctx, kProps, target, 60);
    const uint32_t place = Call(ctx, base, prop_reference_position, known);
    if (Load8(actor + 825) == 0 && Load8(place + 105) != 0)
        return 0;
    // This one counts in every case: they have to know the target well enough
    if (int8_t(Load8(known + 30)) < 16)
        return 0;
    const uint32_t tracking = Load32(known + 20);
    uint32_t aim = 0;
    if (tracking != kNone)
        if (const uint32_t entry = TlsElement(ctx, kTrackings, tracking, 256))
            aim = entry + 116;
    // How close must it be? Some weapons reach further
    double reach = Real(settings + 4);
    const bool armed = True(Call(ctx, base, actor_has_weapon_that_shoots, handle));
    if (armed)
    {
        const uint32_t weapon = Call(ctx, base, actor_get_current_weapon, handle);
        if (weapon != kNone)
        {
            const uint32_t use = Call(ctx, base, character_get_weapon_properties, Load32(actor + 92), Load32(Data(ctx, weapon)));
            if (use != 0 && !(reach > Real(use + 24)))
                reach = Real(use + 24);
        }
    }
    if (Load8(actor + 834) != 0)
        return 3;
    // Without such a weapon, some hit at once whenever they can
    if (!armed && !True(Call(ctx, base, actor_squad_has_low_rank_member, handle)) && (Load8(actor + 828) == 0 || Load8(actor + 837) != 0))
        return 4;
    // Very close, and it looks the other way, and there is an animation for it: at once
    double distance = Real(known + 52);
    if (aim != 0 && distance < Real(settings + 12))
    {
        double facing = Single(Real(aim + 44) * Real(actor + 944));
        facing = Single(Real(aim + 48) * Real(actor + 948) + facing);
        facing = Single(Real(actor + 940) * Real(aim + 40) + facing);
        if (facing < Real(0x82058A18) &&
            True(Call(ctx, base, object_has_animation, data + uint32_t(Short(data + 336)), names::kCurrent, names::kCurrent,
                names::kCurrent, names::kMeleeBack)))
            return 4;
    }
    // (the called functions could have found out more, so the distance is read again)
    distance = Real(known + 52);
    if (Load32(place + 68) != kNone || distance > reach)
        return 0;
    // In the campaign, a setting (bit 2) makes them do it all the time
    const uint32_t game = TlsSlot(ctx, kGame);
    const bool campaign = Load32(game + 16) == 1;
    const bool always = campaign && (Load32(game + 340) & 4) != 0;
    const uint32_t last = Load32(actor + 720);
    if (!always && last != kNone)
    {
        // Wait a while after the last one, longer or shorter by difficulty
        const uint32_t clock = TlsSlot(ctx, kGameTime);
        const double waited = Single(ToReal(Load32(clock + 12) - last) * Real(clock + 8));
        Call(ctx, base, game_difficulty_get_real_value, 21u, campaign ? uint32_t(Short(game + 332)) : 1u);
        if (!(waited > Single(ctx.f1.f64 * Real(settings + 24))))
            return 0;
    }
    if (distance < Real(0x82022510) || Load8(known + 6) == 2 || always)
        return 3;
    // Otherwise by chance
    ctx.f1.f64 = Real(settings + 8);
    Call(ctx, base, tick_part_of_second);
    const double likely = ctx.f1.f64;
    return NextRandomUnit(TlsSlot(ctx, kRandomSeed)) < likely ? 3 : 0;
})

// In which part of a step is an animation now? A step has four times: a foot goes up, passes, comes down and stands.
//   In:  r3 the animation that plays: +0 tag, +8 which animation, +24 where it is; r4 which foot; r5 where to put the part, 0 to
//        3; r6 how far it is in that part, 0 to 1; r7 where it is, as a whole number
//   Out: r3 = 1 when it is in one
// (name unconfirmed)
H3_REPLACE_INT(8228FB38, animation_find_step_part, {
    const uint32_t playing = ctx.r3.u32, foot = ctx.r4.u32, partOut = ctx.r5.u32, fractionOut = ctx.r6.u32, frameOut = ctx.r7.u32;
    if (!AnimationIsPlaying(playing))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t animation = Call(ctx, base, animation_graph_get_animation, TagData(Load32(playing)), Load32(playing + 8));
    const double now = Real(playing + 24), length = Single(double(Short(animation + 16)));
    uint32_t found = 0;
    // Each foot has its own lists of steps, 16 bytes each: +0 which foot, +4 how many, +8 the steps {four times .., 20 bytes}
    for (int32_t i = 0; i < int32_t(Load32(animation + 104)); ++i)
    {
        const uint32_t list = Load32(animation + 108) + uint32_t(i) * 16;
        if (Short(list) != int32_t(foot))
            continue;
        for (int32_t j = 0; j < int32_t(Load32(list + 4)); ++j)
        {
            const uint32_t step = Load32(list + 8) + uint32_t(j) * 20;
            // From each time to the next one, and from the last one to the first again
            for (uint32_t k = 0; k < 4; ++k)
            {
                const uint32_t from = step + k * 2, to = step + (k + 1) % 4 * 2;
                ctx.f1.f64 = now;
                ctx.f2.f64 = Single(double(Short(from)));
                ctx.f3.f64 = Single(double(Short(to)));
                ctx.f4.f64 = length;
                ctx.r7.u64 = fractionOut;
                ctx.r3.u64 = Call(ctx, base, range_fraction_wrapped);
                if (!True(ctx.r3.u32))
                    continue;
                found = 1;
                Store8(partOut, (k + 1) % 4);
                Store16(frameOut, Load16(step + 2));
                // Before and after the moment when the foot stands, the part counts in another way
                if (k == 1)
                    StoreFloat(fractionOut, Real(kOne));
                else if (k == 2)
                    StoreFloat(fractionOut, Single(Real(kOne) - Real(fractionOut)));
                else if (k == 3)
                    StoreFloat(fractionOut, Real(kZero));
                // The part goes over the animation's end, and it is behind that already
                if (Short(to) < Short(from) && !(now > Single(double(Short(to)))))
                    Store16(frameOut, uint32_t(objects::TruncateToInt32(Real(playing + 24))));
                break;
            }
        }
    }
    return found;
})
