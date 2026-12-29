// Larger functions from many places: flocks of birds and other small creatures, what a thing stands on, how a new
// projectile starts its flight, the turns in which AI characters think, and small things that fall and bounce.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820B5DA8, actor_update_orders);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820C0AA8, projectile_get_ai_velocity_scale);
H3_GAME_FUNCTION(820D35E0, swarm_creature_iterator_next);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DBAD8, animation_state_record_clear_stopped);
H3_GAME_FUNCTION(820DF668, physics_any_body_is_active);
H3_GAME_FUNCTION(820E7880, object_contact_iterator_next);
H3_GAME_FUNCTION(820E7990, object_contact_iterator_is_valid);
H3_GAME_FUNCTION(820E84A8, object_animation_find);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82122200, animation_manager_start_named);
H3_GAME_FUNCTION(82127D60, vector3d_project);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(822FC010, animation_sum_movement);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82342640, projectile_set_spin);
H3_GAME_FUNCTION(82342748, object_reset_real_448);
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);  // ai_erase_inactive
H3_GAME_FUNCTION(82503288, actor_update);
H3_GAME_FUNCTION(825035B8, actor_update_activity);
H3_GAME_FUNCTION(825044D8, actor_notice_own_body);
H3_GAME_FUNCTION(82516228, actor_test_way);
H3_GAME_FUNCTION(8255B5E0, flock_new_member);
H3_GAME_FUNCTION(8255BB98, flock_update);
H3_GAME_FUNCTION(8255BD38, flock_find_bounds);
H3_GAME_FUNCTION(8255BE80, flock_players_near_update);
H3_GAME_FUNCTION(8255C398, swarm_update_next);
H3_GAME_FUNCTION(8255C4C8, flock_set_growing);
H3_GAME_FUNCTION(8255CD08, flock_member_choose_way);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Single;
    namespace ppc = cseries::ppc;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC;   // the direction (1, 0, 0)
    constexpr uint32_t kUp = 0x8203AAE4;        // the direction (0, 0, 1)

    // How many ticks the game has in a second, as a number to calculate with
    double Ticks(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
}

// Looks after a flock (birds, fish) for one tick: lets new animals appear, moves the ones that are there, and removes those that nobody
// has seen for a while.
//   In:  r3 flock {+2 which one in the level's file, .., +8 first animal, +12 how many live, +14 ticks until the next one appears,
//        +16 seen, +17 switched on, +18 growing, +20 grow again below this many, +22 where they come from, +24 the places in use}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8255C5B8, flock_tick, {
    constexpr uint32_t kFlockSize = 76, kRecordSize = 72, kThree = 0x820242D4;
    const uint32_t flock = ctx.r3.u32, data = TlsElement(ctx, tls::kFlocks, flock, kFlockSize), level = Load32(kScenario);
    const int32_t which = Short(data + 2);
    if (which < 0 || which >= int32_t(Load32(level + 1548)))
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // What the level's file says about it {.., +6 its part of the level, .., +40 and +44 how many appear per second, .., +68 how many
    // there should be}
    const uint32_t record = Load32(level + 1552) + uint32_t(which) * kRecordSize;
    // Its part of the level isn't loaded: nobody can see it
    if ((uint32_t(int32_t(int16_t(Load32(kActiveParts)))) & objects::ShiftBit(uint32_t(Short(record + 6)))) == 0)
    {
        Store8(data + 16, 0);
        return ctx.r3.u32;
    }
    uint32_t result = Call(ctx, base, flock_update, flock);
    // New animals only appear while somebody could see the flock
    const auto LetOneAppear = [&] {
        if (Short(data + 14) > 0)
            Store16(data + 14, uint32_t(Short(data + 14) - 1));
        // Not yet, there is no place for it, or the flock is switched off
        if (Short(data + 24) <= 0 || Short(data + 14) > 0 || Load8(data + 17) == 0)
            return;
        // It grows until it is complete. Then it waits until enough of them are gone, so that they don't come back one by one
        const int32_t alive = Short(data + 12), again = Short(data + 20);
        const bool isGrowing = Load8(data + 18) != 0, isComplete = alive >= Short(record + 68);
        if (isComplete && isGrowing)
            result = Call(ctx, base, flock_set_growing, data, record, 0u);
        else if (!isComplete && !isGrowing && (again == -1 || alive < again))
            result = Call(ctx, base, flock_set_growing, data, record, 1u);
        if (Load8(data + 18) == 0)
            return;
        result = Call(ctx, base, flock_new_member, flock, uint32_t(Load16(data + 22)));
        if (result == kNone)
            return;
        // When does the next one come? By chance, between the two rates. A rate that isn't given is 1 per second
        double slow = Real(kOne), fast = slow;
        if (Real(record + 40) > Real(kZero))
            slow = Real(record + 40);
        if (Real(record + 44) > Real(kZero))
            fast = Real(record + 44);
        if (slow > fast)
            std::swap(slow, fast);
        const double ticks = Ticks(ctx), half = Real(kHalf);
        const uint32_t random = NextRandom(TlsSlot(ctx, kRandomSeed)) >> 16;
        // From a rate to a time in ticks. + 0.5 before the fraction is cut off: that rounds
        const auto Wait = [&](double rate) { return int32_t(int16_t(ppc::Fctiwz(Single(Single(ticks / rate) + half)))); };
        const int32_t longest = Wait(slow), shortest = Wait(fast);
        Store16(data + 14, (uint32_t(longest - shortest) * random >> 16) + uint32_t(shortest));
    };
    if (True(result))
        LetOneAppear();
    if (Short(data + 12) <= 0)
        return result;
    // How large it is now, who is near, and where its animals want to go
    Call(ctx, base, flock_find_bounds, flock);
    Call(ctx, base, flock_players_near_update, flock);
    Call(ctx, base, swarm_update_next, flock);
    // Then go through its animals
    const uint32_t cursor = frame.Address(8);
    Store32(cursor + 4, kNone);
    Store32(cursor, Load32(TlsElement(ctx, tls::kFlocks, flock, kFlockSize) + 8));
    while (const uint32_t animal = Call(ctx, base, swarm_creature_iterator_next, cursor))
    {
        // The part of its data that only such animals have {.., +8 to be removed, .., +10 can be seen, .., +12 how long it wasn't}
        const uint32_t own = Load32(animal + 368) == 1 ? animal + uint32_t(Short(animal + 374)) : 0;
        if (own == 0)
            continue;
        if (Load8(own + 8) != 0)
            Call(ctx, base, object_delete, Load32(cursor + 4));
        else if (Load8(own + 10) != 0)
        {
            Call(ctx, base, flock_member_choose_way, flock, Load32(cursor + 4));
            Store16(own + 12, 0);
        }
        else
        {
            // Not seen for more than 3 seconds: it goes with the next tick
            const int32_t unseen = int16_t(Short(own + 12) + 1);
            Store16(own + 12, uint32_t(unseen));
            if (unseen > ppc::Fctiwz(Single(Ticks(ctx) * Real(kThree) + Real(kHalf))))
                Store8(own + 8, 1);
        }
    }
    return 0;
})

// Finds out what a thing stands on, and since how many ticks: of all places where it touches something, the one that points up the
// most counts.
//   In:  r3 what is known about it {+0 the ground's direction, +12 for how many ticks it stands, +13 for how many it touches anything,
//        .., +16 how long it has been in the air, +17 it touches what it should}; r4 the result {+0 what it touches, +4 bits: 1 it has only
//        just left the ground}; r5 {.., +4 a material to look for, +8 the one that it should touch, .., +20 bits, .., +88 its Havok part}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822DF388, ground_contact_update, {
    constexpr uint32_t kPartSize = 144, kGroupSize = 72, kContactSize = 68;
    constexpr uint32_t kNoContact = 0x82033794, kLowest = 0x82022024, kShortTime = 0x8203385C;  // -1 twice, the smallest number, 0.2
    constexpr uint32_t kAnyWay = 1, kReplace = 2, kIsHeld = 512;                                // bits of +20
    constexpr uint32_t kLongest = 254;                                                         // the counters stop here
    const uint32_t state = ctx.r3.u32, out = ctx.r4.u32, what = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    Store8(state + 17, 0);
    const uint32_t bits = Load32(what + 20);
    bool touches = false;
    uint32_t result = state;
    if ((bits & kIsHeld) == 0)
    {
        const uint32_t parts = Load32(Load32(kPhysicsBodies) + 68);
        const auto Part = [&](uint32_t handle) { return parts + (handle & 0xFFFF) * kPartSize; };
        // A part has groups of contacts. `place` has two short numbers: which group, and which contact in it
        const auto Contact = [&](uint32_t part, uint32_t place) {
            return Load32(Load32(part + 32) + uint32_t(Short(place)) * kGroupSize) + uint32_t(Short(place + 2)) * kContactSize;
        };
        const uint32_t part = Part(Load32(what + 88));
        const uint32_t best = frame.Address(0), cursor = frame.Address(8);
        Store32(best, Load32(kNoContact));
        // Go through all of its contacts
        Store16(cursor + 8, 0);
        Store8(cursor, 0);
        Store16(cursor + 10, kNone);
        Store32(cursor + 4, Load32(part + 8));
        double highest = Real(kLowest);
        Call(ctx, base, object_contact_iterator_next, cursor);
        while (True(Call(ctx, base, object_contact_iterator_is_valid, cursor)))
        {
            // +36 is the contact's direction, so +44 says how far that points up
            const uint32_t its = Part(Load32(Data(ctx, Load32(cursor + 4)) + 160));
            if (const double up = Real(Contact(its, cursor + 8) + 44); up > highest)
            {
                highest = up;
                Store32(best, Load32(cursor + 8));
            }
            Call(ctx, base, object_contact_iterator_next, cursor);
        }
        if (Short(best) == -1)
            Copy(state, kUp, 12);
        else
        {
            const uint32_t contact = Contact(part, best), wanted = Load32(what + 4);
            if (wanted != kNone && Load32(contact + 20) == wanted)
                Store32(out, wanted);
            // Either take the new direction as it is, or mix it with the old one, so that it changes smoothly
            if ((bits & kReplace) != 0)
                Copy(state, contact + 36, 12);
            else
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(state + i, Single(Real(contact + 36 + i) + Real(state + i)));
            Call(ctx, base, vector3d_normalize_with_fallback, state, kUp);
            touches = true;
            const uint32_t material = Load32(contact + 20);
            Store8(state + 17, material == kNone || material == Load32(what + 8) ? 1 : 0);
        }
        // The contacts may be old when none of its bodies moves any more. Then it lies on something
        result = Call(ctx, base, physics_any_body_is_active, part);
        if (!True(result))
            touches = true;
    }
    // Count the ticks
    const auto CountUp = [&](uint32_t at) { Store8(at, std::min(uint32_t(Load8(at)) + 1, kLongest)); };
    if (touches)
    {
        // It only stands if the ground isn't too steep. (The sum with 0 is the original's product with "up", (0, 0, 1))
        const double sideways = Single(Real(state + 4) + Real(state));
        if ((bits & kAnyWay) != 0 || Single(sideways * Real(kZero) + Real(state + 8)) > Real(kHalf))
            CountUp(state + 12);
        else
            Store8(state + 12, 0);
        CountUp(state + 13);
    }
    else
    {
        Store8(state + 12, 0);
        Store8(state + 13, 0);
    }
    // In the air, but for less than 0.2 seconds
    const bool justLeft = Load8(state + 12) == 0 &&
        int32_t(Load8(state + 16)) <= ppc::Fctiwz(Single(Ticks(ctx) * Real(kShortTime) + Real(kHalf)));
    const uint32_t old = Load32(out + 4);
    Store32(out + 4, justLeft ? old | 1 : old & ~1u);
    return result;
})

// Gets a new projectile (a bullet, a rocket, a grenade) ready to fly: how fast, for how long, and from whom.
//   In:  r3 the projectile; r4 how it is made {.., +28 where it aims, .., +92 the player who shot it, +96 the object that did}
//   Out: r3 = 1: it worked
// (name unconfirmed)
H3_REPLACE_INT(8233E888, projectile_initialize, {
    constexpr uint32_t kNewValue = 0x827832DC;
    const uint32_t object = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, object);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t definition = TagData(Load32(data));
    Store32(data + 352, Load32(data + 352) | 2);
    Store32(data + 380, kNone);
    Store16(data + 384, kNone);
    Store8(data + 356, 0);
    Store16(data + 358, Load16(kNewValue));
    Copy(data + 360, kUp, 12);
    // Who shot it? If that is held or carried itself (a weapon, a turret on a vehicle), the outermost one counts
    uint32_t shooter = kNone;
    for (uint32_t i = Load32(how + 96); i != kNone; i = Load32(Data(ctx, i) + 16))
        shooter = i;
    Store32(data + 372, shooter);
    Store32(data + 376, kNone);
    Store16(data + 500, kNone);
    Store16(data + 502, 0);
    const double one = Real(kOne);
    StoreFloat(data + 472, one);
    // Shots by the AI can be slower, so that a player is able to get out of the way
    double speed = one;
    if (Load32(how + 92) == kNone)
    {
        Call(ctx, base, projectile_get_ai_velocity_scale, Load32(data));
        speed = ctx.f1.f64;
    }
    StoreFloat(data + 444, speed);
    // A number between two limits. The seed is only used if they differ: each use changes the game's next random numbers
    const auto Between = [&](uint32_t from, uint32_t to) {
        const double low = Real(from), high = Real(to);
        return low == high ? low : Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * Single(high - low) + low);
    };
    StoreFloat(data + 476, Single(Real(data + 444) * Between(definition + 588, definition + 592)));
    // The definition has times in seconds. Here they become the part that passes in each tick. One that is shorter than
    // a tick stays as it is
    const auto StorePartPerTick = [&](uint32_t at, double seconds) {
        if (const double ticks = Single(seconds * Ticks(ctx)); !(ticks < one))
            StoreFloat(at, Single(one / ticks));
    };
    const bool isExact = (Load32(definition + 248) >> 2 & 1) != 0;
    StorePartPerTick(data + 416, isExact ? Real(definition + 268) : Between(definition + 268, definition + 272));
    StorePartPerTick(data + 432, Real(definition + 260));
    // It flies where it points, on top of the speed that it has from its shooter
    const double start = Single(Real(definition + 572) * Real(data + 444));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(data + 120 + i, Single(start * Real(data + 96 + i) + Real(data + 120 + i)));
    StoreFloat(data + 480, Single(Real(definition + 572) * Real(data + 444)));
    Store32(data + 352, Load32(data + 352) & ~0x100u);
    // Does it begin inside of something, such as water? Bit 3 says so
    const uint32_t found = frame.Address(16);
    Store16(found + 60, kNone);
    ctx.f1.f64 = Real(kZero);
    const bool isInside = True(Call(ctx, base, water_find_at, 1u, data + 32, definition, found));
    Store32(data + 4, isInside ? Load32(data + 4) | 8 : Load32(data + 4) & ~8u);
    Call(ctx, base, projectile_set_spin, object);
    Call(ctx, base, object_reset_real_448, object);
    Store32(data + 4, Load32(data + 4) | 0x20000);
    Copy(data + 488, how + 28, 12);
    Store32(data + 388, kNone);
    return 1;
})

// Works out how far a unit's animation would move it, for example to see if there is room for a jump or an attack.
//   In:  r3 the unit; r4 the animation's name; r5 which variation; r6, r10 and r8 where to put the movement (as animation_sum_movement);
//        r7 1: also try the usual animation (138) if there isn't one with that name; r9 where to put how many ticks it takes, or 0;
//        on the stack (+84) where to put after how many ticks its first event comes (-1: it has none), or 0
//   Out: r3 = 1, or 0 when there is no such animation
// (name unconfirmed)
H3_REPLACE_INT(823550D8, unit_get_animation_movement, {
    constexpr uint32_t kAny = 226, kUsual = 138, kPartOfSecond = 0x8202AED4;  // 1/30: animations have 30 pictures per second
    const uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, variation = ctx.r5.u32, tryUsual = ctx.r7.u32;
    const uint32_t firstTo = ctx.r6.u32, secondTo = ctx.r10.u32, thirdTo = ctx.r8.u32, ticksTo = ctx.r9.u32;
    const uint32_t eventTo = Load32(ctx.r1.u32 + 84);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t chosen = frame.Address(16), placeA = frame.Address(32), placeB = frame.Address(48), record = frame.Address(64);
    const uint32_t data = Data(ctx, unit), state = data + uint32_t(Short(data + 336));

    // Looks a name up. `chosen` then has the animation {+0 which set, +2 which one in it, or less than 0: not found}
    const auto Find = [&](uint32_t wanted, uint32_t a, uint32_t b) {
        Store32(frame.Address(4), chosen);  // the ninth value, which has no register
        Store32(chosen, kNone);
        Call(ctx, base, object_animation_find, state, wanted, kAny, kAny, variation, 1u, a, b);
        return Short(chosen + 2) >= 0;
    };
    const auto Get = [&](uint32_t graph, uint32_t which) { return Call(ctx, base, animation_graph_get_animation, TagData(graph), which); };

    uint32_t animation = 0, which;
    if (Find(name, placeB, placeA))
    {
        which = Load32(chosen);
        animation = Get(Load32(state + 124), which);
    }
    else
    {
        // Perhaps it is one that goes from one pose to another. To find those, the game starts it for a moment, in a record of its own
        which = Load32(chosen);
        Call(ctx, base, animation_state_record_initialize, record);
        if (True(Call(ctx, base, animation_manager_start_named, state, record, kAny, kAny, variation, 29u)))
        {
            if (AnimationIsPlaying(record))
            {
                which = Load32(record + 8);
                animation = Get(Load32(record), which);
            }
        }
        Call(ctx, base, animation_state_record_clear_stopped, record);
    }
    if (animation == 0)
    {
        // Not there. The usual one will do, if that is wanted, and if it isn't the one that was just looked for
        if (!True(tryUsual) || name == kUsual)
            return 0;
        if (True(Call(ctx, base, object_get_attachment_pair, unit, chosen, placeA)) && Load32(chosen) == kUsual)
            return 0;
        if (!Find(kUsual, placeA, placeB))
            return 0;
        which = Load32(chosen);
        animation = Get(Load32(state + 124), which);
        if (animation == 0)
            return 0;
    }
    Call(ctx, base, animation_sum_movement, TagData(Load32(state + 124)), which, firstTo, secondTo, thirdTo);

    // From the animation's pictures to the game's ticks, rounded
    const auto TicksFor = [&](int32_t pictures) {
        const double product = Single(Ticks(ctx) * Single(double(pictures)));
        return ToWhole(Single(product * Real(kPartOfSecond) + Real(kHalf)));
    };
    if (ticksTo != 0)
        Store16(ticksTo, TicksFor(Short(animation + 16)));
    if (eventTo == 0)
        return 1;
    // Its list of events {+0 what kind, +2 at which picture}. Kind 0 is the one that counts, such as the moment of the hit
    int32_t eventAt = -1;
    const int32_t events = int32_t(Load32(animation + 44));
    for (int32_t i = 0; i < events; ++i)
        if (const uint32_t event = Load32(animation + 48) + uint32_t(i) * 4; Load16(event) == 0)
        {
            eventAt = Short(event + 2);
            break;
        }
    Store16(eventTo, eventAt == -1 ? kNone : TicksFor(eventAt));
    return 1;
})

// Prepares a new view on a set of things that several parts of the game follow, each for itself. Everything that is there already is
// written into it as new.
//   In:  r3 the set {.., +4 how many places, +8 the things (20 bytes each), .., +16 their marks (8 bytes), +20 one bit for each content,
//        .., +36 one bit for each place, .., +52 how many views, +56 the views}; r4 the new view: four pairs {how many, where}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820880C0, tracked_set_add_view, {
    constexpr uint32_t kViewSize = 32, kThingSize = 20;
    const uint32_t set = ctx.r3.u32, view = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Empty the four lists {+0 marks, +8 contents, +16 names, +24 bits}
    const auto Fill = [&](uint32_t pair, uint32_t words, uint32_t value) {
        const uint32_t count = Load32(pair) * words, list = Load32(pair + 4);
        for (uint32_t i = 0; i < count; ++i)
            Store32(list + i * 4, value);
    };
    Fill(view + 8, 1, 0);
    Fill(view + 16, 1, kNone);
    Fill(view, 2, kNone);
    Fill(view + 24, 1, 0);

    // Its entry in the list of views: the one that it has already, or else the first that is free
    const auto EntryWith = [&](uint32_t wanted) -> uint32_t {
        const int32_t count = int32_t(Load32(set + 52));
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t entry = Load32(set + 56) + uint32_t(i) * kViewSize; Load32(entry) == wanted)
                return entry;
        return 0;
    };
    uint32_t entry = EntryWith(view);
    if (entry == 0)
    {
        entry = EntryWith(0);
        Store32(entry, view);
    }
    Store8(entry + 28, 1);
    // Three rows of bits {+0 where, +4 how many}. All off; whole words of 32 bits each
    uint32_t result = 0;
    for (uint32_t row = entry + 4; row <= entry + 20; row += 8)
        result = Call(ctx, base, memory_fill, Load32(row), 0u, (Load32(row + 4) + 31) >> 3 & 0x1FFFFFFC);

    const auto TestBit = [](uint32_t bits, uint32_t which) { return (Load32(bits + which / 32 * 4) >> (which % 32) & 1) != 0; };
    const auto SetBit = [](uint32_t bits, uint32_t which) {
        const uint32_t at = bits + which / 32 * 4;
        Store32(at, Load32(at) | 1u << (which % 32));
    };
    // Now the things. Each has room for two contents, so that one can be prepared while the other is in use: numbers 2 * i and 2 * i + 1
    const uint32_t end = Load32(set + 8) + Load32(set + 4) * kThingSize;
    for (uint32_t thing = Load32(set + 8); thing < end; thing += kThingSize)
    {
        const uint32_t name = Load32(thing);
        if (name == kNone)
            continue;
        const uint32_t index = name & 0xFFFF, first = index * 2 & 0xFFFF, second = first | 1;
        const bool usesFirst = TestBit(Load32(set + 20), first);
        if (usesFirst || TestBit(Load32(set + 20), second))
        {
            // This view holds on to what is in use now, and must be told about the other one
            SetBit(Load32(entry + 12), second);
            SetBit(Load32(entry + 4), second);
            if (usesFirst)
                SetBit(Load32(entry + 4), first);
            const uint32_t mark = Load32(set + 16) + (usesFirst ? first : second) * 8;
            const uint32_t markHigh = Load32(mark), markLow = Load32(mark + 4);
            Store32(Load32(view + 12) + index * 4, Load32(thing + (usesFirst ? 8 : 4)));
            result = Load32(view + 20);
            Store32(result + index * 4, name);
            Store32(Load32(view + 4) + index * 8, markHigh);
            Store32(Load32(view + 4) + index * 8 + 4, markLow);
        }
        // Bit 0: it has a first content. Bit 1: its place is marked
        const auto AddBits = [&](uint32_t bits) {
            const uint32_t at = Load32(view + 28) + index * 4;
            Store32(at, Load32(at) | bits);
        };
        if (usesFirst)
            AddBits(1);
        if (TestBit(Load32(set + 36), index))
            AddBits(2);
    }
    return result;
})

// One tick of thinking for all AI characters. Not all of them can think in the same tick, as that would take too long: they take turns.
//   Out: r3 = 0, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AD7F0, ai_update_actors, {
    constexpr int32_t kTurns = 10, kFewerTurns = 5;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t ai = TlsSlot(ctx, tls::kAiGlobals), search = frame.Address(0);
    // Start this tick's counters again. Two of them keep the last tick's result
    for (const uint32_t at : {3u, 4u, 10u, 16u})
        Store8(ai + at, 0);
    Store16(ai + 6, Load16(ai + 8));
    Store16(ai + 8, 0);
    Store16(ai + 12, Load16(ai + 14));
    Store16(ai + 14, 0);
    int32_t turns = Load8(ai + 5) != 0 ? kFewerTurns : kTurns;

    // A walk through all characters: {.., +4 the table, +8 and +12 the last one, +16 only those that are active, +20 this one}
    const auto Next = [&] { return Call(ctx, base, ai_iterator_next_marked, search); };
    const auto First = [&](uint32_t onlyActive) {
        if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        {
            Store32(search + 12, kNone);
            Store32(search + 8, kNone);
            Store8(search + 16, onlyActive);
            Store32(search + 4, TlsSlot(ctx, kActors));
        }
        return Next();
    };
    const auto Handle = [&] { return Load32(search + 20); };
    const auto Index = [&] { return int32_t(int16_t(Handle())); };

    // Whose turn is it (+14)? Those after the last one of the tick before ...
    for (uint32_t actor = First(1); actor != 0; actor = Next())
        Store8(actor + 14, 0);
    int32_t last = 0;
    for (uint32_t actor = First(1); actor != 0 && turns > 0; actor = Next())
    {
        last = Index();
        if (last > Short(ai + 1008))
        {
            --turns;
            Store8(actor + 14, 1);
        }
    }
    // ... and if that wasn't enough, again from the beginning
    if (turns > 0)
    {
        for (uint32_t actor = First(1); actor != 0 && turns > 0 && Index() <= Short(ai + 1008); actor = Next())
        {
            --turns;
            Store8(actor + 14, 1);
            last = Index();
        }
        if (turns > 0)
            last = -1;  // everybody had a turn
    }
    Store16(ai + 1008, uint32_t(last));

    // Look around and decide. (+13: to be removed. +768: for how long it goes on after it became active)
    for (uint32_t actor = First(1); actor != 0; actor = Next())
    {
        if (Load8(actor + 13) != 0)
            Call(ctx, base, actor_delete_with_unit, Handle(), 0u);
        else if (Short(actor + 768) > 0)
        {
            const uint32_t handle = Handle();
            Store32(kActorNow, handle);
            if (True(Call(ctx, base, actor_update_activity, handle)))
                Call(ctx, base, actor_notice_own_body, handle);
            Store32(kActorNow, kNone);
        }
    }
    // Then act
    for (uint32_t actor = First(1); actor != 0; actor = Next())
        if (Short(actor + 768) > 0)
            Call(ctx, base, actor_update, Handle());
    // Last, those that sleep (+9), too: they follow their orders without thinking, and are removed when their time is over (+84)
    for (uint32_t actor = First(0); actor != 0; actor = Next())
    {
        const uint32_t handle = Handle();
        if (Short(actor + 768) <= 0 || Load8(actor + 9) == 0)
            Call(ctx, base, actor_update_orders, handle);
        const uint32_t until = Load32(actor + 84);
        if (Load8(actor + 9) == 0 && until != kNone && int32_t(until) > int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)))
            Call(ctx, base, actor_delete_with_unit, handle, 0u);
    }
    return 0;
})

// Finds a way for an AI character around somebody who stands between it and its goal.
//   In:  r3 the character's handle; f1 how close is close enough; r5 where to put the way
//   Out: r3 = 1 if there is one; its length says how far
// (name unconfirmed)
H3_REPLACE_INT(820C1E48, actor_find_way_around, {
    constexpr uint32_t kMinusOne = 0x82032938, kShortest = 0x8203385C, kUsualRoom = 0x82022518, kMost = 0x820265BC;  // -1, 0.2, 0.3, 0.9
    const uint32_t handle = ctx.r3.u32, out = ctx.r5.u32, actor = Actor(ctx, handle);
    const double closeEnough = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t farFirst = frame.Address(0), farSecond = frame.Address(4), way = frame.Address(8);
    const double zero = Real(kZero);
    // From the other one (+1244) to this character (+856), and in which direction it wants to go (+1256)
    double away[3];
    for (uint32_t i = 0; i < 3; ++i)
        away[i] = Single(Real(actor + 856 + i * 4) - Real(actor + 1244 + i * 4));
    Copy(way, actor + 1256, 12);
    const auto Normalize = [&] {
        Call(ctx, base, vector3d_normalize, way);
        return ctx.f1.f64;
    };
    uint32_t found = 1;
    if (Normalize() > closeEnough && Load16(actor + 908) != 3)
    {
        const uint32_t movement = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
        const double room = movement != 0 ? Real(movement + 4) : Real(kUsualRoom);
        // The direction to the side. There are two: take the one on which it already is
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8), left = -y;
        const auto AlongSide = [&] { return Single(away[0] * left + Single(away[2] * z + Single(away[1] * x))); };
        const double side = AlongSide(), minus = Real(kMinusOne);
        if (side > zero)
        {
            StoreFloat(way, left);
            StoreFloat(way + 4, x);
        }
        else
        {
            StoreFloat(way, Single(left * minus));
            StoreFloat(way + 4, Single(x * minus));
        }
        double beside = AlongSide();  // how far to the side it already is
        if (Single(beside * side) < zero)
            beside = Single(beside * minus);
        StoreFloat(way + 8, zero);  // only on the ground
        if (Normalize() == zero)
            Copy(way, kForward, 12);  // no direction at all: any will do
        // How much further it has to go: at least 0.2
        double missing = Single(Real(actor + 1240) - beside);
        if (!(missing > Real(kShortest)))
            missing = Real(kShortest);
        const double length = Single(missing + room);

        // Is the way free? If not, farTo gets the part of it that is
        const auto IsFree = [&](uint32_t farTo) {
            ctx.f1.f64 = length;
            ctx.f2.f64 = zero;
            return True(Call(ctx, base, actor_test_way, handle, way, 0u, 0u, 0u, farTo));  // two places stay empty for f1 and f2
        };
        const auto Scale = [&](double by) {
            for (uint32_t i = 0; i < 12; i += 4)
                StoreFloat(way + i, Single(Real(way + i) * by));
        };
        // Up to 0.9 of the free part, to not touch what is there
        const auto MostOf = [&](uint32_t farAt) { return Single(Single(Real(farAt) * length) * Real(kMost)); };
        if (IsFree(farFirst))
            Scale(length);
        else if (Load16(actor + 1222) != 0)
            Scale(MostOf(farFirst));
        else
        {
            // Try the other side, and take the one with more room. (The original asks for the same side again, as it forgets to
            // hand over the turned direction. So does this, or films would play differently)
            const double turned[3] = {Single(Real(way) * minus), Single(Real(way + 4) * minus), Single(Real(way + 8) * minus)};
            if (IsFree(farSecond))
                Scale(length);
            else if (Real(farFirst) > Real(farSecond))
                Scale(MostOf(farFirst));
            else
            {
                const double by = MostOf(farSecond);
                for (uint32_t i = 0; i < 3; ++i)
                    StoreFloat(way + i * 4, Single(turned[i] * by));
            }
        }
        // It isn't worth it if that is less than the character's own room
        double square = Single(Real(way) * Real(way));
        square = Single(Real(way + 4) * Real(way + 4) + square);
        square = Single(Real(way + 8) * Real(way + 8) + square);
        found = Single(std::sqrt(square)) > room ? 1 : 0;
    }
    else
    {
        // Close enough: straight away from the other one
        StoreFloat(way, away[0]);
        StoreFloat(way + 4, away[1]);
        StoreFloat(way + 8, zero);
        if (Normalize() == zero)
            Copy(way, kForward, 12);  // no direction at all: any will do
    }
    Copy(out, way, 12);
    return found;
})

// Moves a small thing that only falls and bounces, such as an empty cartridge or a splinter, for one tick.
//   In:  r4 what it is like {+0 bits: 2 and 4 what it can hit, 32 it floats; +4 its weight, +32 its size, +36 how the air slows it,
//        .., +44 and +48 how much speed a bounce takes}; r5 where to put what it lies on; r7 its place; r8 its speed;
//        f2 kept for the caller
//   Out: r3 bits: 1 always, 4 it hit the level, 8 it hit an object
// (name unconfirmed)
H3_REPLACE_INT(8223CDD8, small_thing_move, {
        constexpr uint32_t kTickLength = 0x827C6058;  // a value that the game can change
    constexpr uint32_t kAirScale = 0x82058B44, kWeightScale = 0x82058B40, kTwo = 0x820242D8;
    constexpr uint32_t kOffTheWall = 0x820226B4;                      // 0.005: how far from the wall it is put
    constexpr uint32_t kHitsLevel = 2057, kHitsObjects = 2050, kNoMaterial = 255;
    const uint32_t kind = ctx.r4.u32, materialTo = ctx.r5.u32, place = ctx.r7.u32, speed = ctx.r8.u32;
    StoreFloat(ctx.r1.u32 + 100, ctx.f2.f64);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t what = frame.Address(0), reach = frame.Address(16), along = frame.Address(32), hit = frame.Address(48);
    const uint32_t gravity = TlsSlot(ctx, tls::kPhysicsConstants), bits = Load32(kind);
    const double zero = Real(kZero), one = Real(kOne), tick = Real(kTickLength);
    Copy(what, kLineTestLevel, 8);

    // How much it falls: less when what is around it carries a part of its weight, not at all when it floats
    const double air = Single(Real(kind + 36) * Real(kAirScale));
    const double carried = Single(Single(Real(kind + 32) * Real(kTwo)) / Single(Real(gravity + 8) + Real(kind + 32)));
    const double falls = (bits & 32) != 0 ? zero : Single(one - carried);
    // Which part of its speed the air takes in this tick: from 0 to 1
    const double weight = Single(Single(Real(kParticleGravity) + Real(kind + 4)) * Real(kWeightScale));
    double slowed;
    if (weight == zero)
        slowed = air == zero ? zero : one;  // it weighs nothing: any air stops it
    else
    {
        slowed = Single(Single(tick / weight) * air);
        slowed = !(slowed > zero) ? zero : !(slowed < one) ? one : slowed;
    }
    StoreFloat(speed + 8, Single(Single(Real(gravity) * falls) * tick + Real(speed + 8)));
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(speed + i, Single(-Real(speed + i) * slowed + Real(speed + i)));

    if ((bits & 2) != 0)
        Store32(what, Load32(what) | kHitsLevel);
    if ((bits & 4) != 0)
        Store32(what, Load32(what) | kHitsObjects);
    if (Load32(what) == 0 && Load32(what + 4) == 0)
    {
        // It can't hit anything: just move it
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(speed + i) * tick + Real(place + i)));
        Call(ctx, base, cluster_reference_from_point, what, place);
        if (Load8(what) != kNoMaterial)
            Store32(materialTo, Load32(what));
        return 1;
    }
    // Else see what is in its way. It can bounce up to three times in one tick; `left` is the time that is left of it.
    // hit {+0 1: the level, 2: an object; +4 after which part of the way, +8 where, .., +24 on what, .., +36 the wall's direction}
    const Whole whatToHit{Load64(what)};
    uint32_t result = 1;
    double left = tick;
    for (int32_t bounce = 0; bounce < 3; ++bounce)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(reach + i, Single(Real(speed + i) * left));
        Store16(hit + 32, kNone);
        const bool hits = True(Call(ctx, base, collision_test_vector, whatToHit, 0u, place, reach, kNone, kNone, kNone, hit));
        if (!hits)
        {
            if (Load8(hit + 24) != kNoMaterial)
                Store32(materialTo, Load32(hit + 24));
            Copy(place, hit + 8, 12);
            return result;
        }
        if (Load32(hit) == 2)
            result |= 8;
        else if (Load32(hit) == 1)
            result |= 4;
        // Split the speed into the part along the wall and the one towards it. The first gets less, the second turns round
        const uint32_t wall = hit + 36, towards = what;
        Call(ctx, base, vector3d_project, speed, wall, along, towards);
        for (uint32_t i = 0; i < 12; i += 4)
        {
            const double back = Single(Real(kind + 48) * Real(along + i));
            StoreFloat(speed + i, Single(Single(one - Real(kind + 44)) * Real(towards + i) - back));
        }
        if (Load8(hit + 24) != kNoMaterial)
            Store32(materialTo, Load32(hit + 24));
        left = Single(-(Real(hit + 4) * left - left));
        // A little off the wall, so that the next search doesn't begin inside of it
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(wall + i) * Real(kOffTheWall) + Real(hit + 8 + i)));
        if (left == zero)
            break;
    }
    return result;
})

// Works out where the sound of two things that touch comes from: the place, its direction and how strong it is.
//   In:  r3 the contact {.., +12 how many contacts it has, +18 the object has a place of its own for this, +37 its state, +44 the object,
//        +48 what it touches, .., +92 and +96 how strong, +100 the direction, .., +124 the place}; r4 where to put place and
//        direction (44 bytes: +0 the place, .., +28 the speed, +40 in which part of the level); r5 where to put how strong (0 to 1)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82249FE0, contact_sound_get_place, {
    constexpr uint32_t kPartSize = 144, kPlaceName = 606;
    const uint32_t contact = ctx.r3.u32, out = ctx.r4.u32, strengthTo = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const uint32_t secondPlace = frame.Address(0), firstPlace = frame.Address(16), marker = frame.Address(32);
    const uint32_t object = Load32(contact + 44), data = Data(ctx, object);
    // The state decides which of two strengths counts
    const double strength = Real(contact + (Load8(contact + 37) == 3 ? 92 : 96));

    if (Load8(contact + 18) != 0)
    {
        // The object's model says where, with a marker; if it has none, the middle of the object
        if (int16_t(Call(ctx, base, object_markers_get, object, kPlaceName, marker, 1u, 0u)) == 1)
            Copy(out, marker + 96, 12);
        else
            Call(ctx, base, object_get_origin, object, out);
    }
    else
    {
        Copy(out, contact + 124, 12);
        const uint32_t part = Load32(data + 160);
        if (Short(contact + 12) > 0 && part != kNone)
        {
            // Better is where its physics body is now. Does it have one, and is that a simple one?
            const auto MiddleOf = [&](uint32_t partHandle, uint32_t to) {
                const uint32_t its = Load32(Load32(kPhysicsBodies) + 68) + (partHandle & 0xFFFF) * kPartSize;
                const int32_t body = Byte(its + 12);
                if (Byte(its + 14) > 3 || body < 0 || body >= int32_t(Load32(its + 36)))
                    return false;
                Call(ctx, base, body_get_center, its, uint32_t(body), to);
                return true;
            };
            if (const uint32_t other = Load32(contact + 48); other == kNone)
                MiddleOf(part, out);
            else
            {
                // Two objects: the middle between them, or the one of them that has a body
                const uint32_t otherPart = Load32(Data(ctx, other) + 160);
                const bool hasFirst = MiddleOf(part, firstPlace);
                if (hasFirst)
                    Copy(out, firstPlace, 12);
                const bool hasSecond = MiddleOf(otherPart, secondPlace);
                if (hasSecond)
                    Copy(out, secondPlace, 12);
                if (hasFirst && hasSecond)
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(out + i, Single(Single(Real(secondPlace + i) + Real(firstPlace + i)) * Real(kHalf)));
            }
        }
    }
    const uint32_t result = Call(ctx, base, node_rotation_from_direction, out, contact + 100);
    // It doesn't move, and is heard in the same part of the level as the object
    Copy(out + 28, kZeroVector, 12);
    Store16(out + 40, Load16(data + 28));
    Store16(out + 42, Load16(data + 30));
    StoreFloat(strengthTo, !(strength > Real(kZero)) ? Real(kZero) : strength < Real(kOne) ? strength : Real(kOne));
    return result;
})
