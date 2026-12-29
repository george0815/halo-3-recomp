// Actors that join others in what these do together, or that learn of a grenade which somebody throws. Also which seat of a vehicle a player could
// get into, how well a leap fits the ground, and grunts that blow themselves up.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"

#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820B4630, actor_get_charge_properties);
H3_GAME_FUNCTION(82116558, matrix4x3_from_angles);
H3_GAME_FUNCTION(821DD388, player_offer_action);
H3_GAME_FUNCTION(82324C20, unit_find_best_seat);
H3_GAME_FUNCTION(825191C0, actor_get_charge_limits);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::vars::kBehaviorTable;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
}

// Offers a player to get into a vehicle nearby, to ask a friend for the seat, or to throw somebody out of it.
//   In:  r3 the player
//        r4 object: the vehicle, or a character that others can climb on
//        r5 best: the best thing to do so far; is changed if this one is better
//   Out: r3 = 1 if this one is better
// (name unconfirmed)
H3_REPLACE_INT(821DD460, player_check_seats_nearby, {
    constexpr uint32_t kPlayerSize = 880, kMayNotBoard = 0x400;
    constexpr uint32_t kIsDead = 4, kVehicle = 1;
    // What unit_find_best_seat says that can be done with a seat, and what is offered for that
    enum Seat : int32_t { kNothing = 0, kAskFriend = 1, kForbidden = 2, kEnter = 3, kThrowOut = 4 };
    enum Offer : uint32_t { kOfferAsk = 4, kOfferEnter = 5, kSayForbidden = 6, kOfferThrowOut = 8 };
    const uint32_t player = ctx.r3.u32, object = ctx.r4.u32, best = ctx.r5.u32, playerData = TlsElement(ctx, kPlayers, player, kPlayerSize);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // Not itself, nobody who is dead, no vehicle that lies on its back
    if (Load32(playerData + 40) == object || (Load32(Data(ctx, object) + 276) & kIsDead) != 0)
        return 0;
    if (Load8(ObjectEntry(ctx, object) + 3) == kVehicle && True(Call(ctx, base, object_is_upended, object)))
        return 0;
    // Who was thrown out of a vehicle has to wait a moment
    if ((Load32(playerData + 4) & kMayNotBoard) != 0)
        return 0;

    // Which seat is the best one?
    const uint32_t isMainAt = frame.Address(0), kindAt = frame.Address(2), seatAt = frame.Address(4), vehicleAt = frame.Address(8);
    const uint32_t distanceAt = frame.Address(16);
    Store16(kindAt, kNothing);
    Store8(isMainAt, 0);
    StoreFloat(distanceAt, Real(kLargest));
    Store32(vehicleAt, kNone);
    Store16(seatAt, kNone);
    Call(ctx, base, unit_find_best_seat, Load32(playerData + 40), object, vehicleAt, seatAt, kindAt, distanceAt, isMainAt);
    const int32_t kind = Short(kindAt);
    if (kind == kNothing)
        return 0;

    const uint32_t offer = frame.Address(16);  // {(2 bytes) what, +2 (2 bytes) the seat, +4 the vehicle}; in the place of the distance
    SetToZero(offer, 8);
    switch (kind)
    {
    case kAskFriend:
        Store16(offer, kOfferAsk);
        break;
    case kForbidden:
        Store16(offer, kSayForbidden);
        break;
    case kEnter:
        Store16(offer, kOfferEnter);
        break;
    case kThrowOut:
        Store16(offer, kOfferThrowOut);
        break;
    default:
        break;
    }
    Store32(offer + 4, Load32(vehicleAt));
    Store16(offer + 2, Load16(seatAt));
    return Call(ctx, base, player_offer_action, player, offer, best);
})

// Somebody throws a grenade: all actors that see the thrower learn of the grenade at once.
//   In:  r3 thrower: who throws it
//        r4 the grenade
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251BFB0, actors_learn_of_thrown_grenade, {
    // Of each thing that actors know, there is one entry {.., +8 the object, .., +32 the first note of an actor about it, ..}. Such a note is
    // {(2 bytes) its salt, .., +8 which actor, .., +28 (byte) how it knows, .., +44 the next note about the same thing, ..}
    constexpr uint32_t kSeesItNow = 2;
    const uint32_t thrower = ctx.r3.u32, grenade = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return ctx.r3.u32;  // the AI is switched off
    // The note, if there is still one with this number
    const auto FindNote = [&](uint32_t handle) -> uint32_t {
        const uint32_t notes = TlsSlot(ctx, kProps);
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(notes + 56)))
            return 0;
        const uint32_t note = Load32(notes + 68) + Load32(notes + 36) * (handle & 0xFFFF);
        return Short(note) != 0 && Short(note) == int32_t(handle) >> 16 ? note : 0;
    };
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, kTargets));
    while (true)
    {
        const uint32_t known = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), known);
        Store32(frame.Address(16), Load32(search + 4));
        if (known == 0)
            return known;
        if (Load32(known + 8) != thrower)
            continue;
        // Go through all actors that know the thrower
        uint32_t next = Load32(known + 32);
        while (const uint32_t note = FindNote(next))
        {
            const int32_t how = Byte(note + 28);
            next = Load32(note + 44);
            if (how < 1 || how > 2)
                continue;  // it only heard of the thrower
            const uint32_t actor = Load32(note + 8);
            if (Load8(Actor(ctx, actor) + 9) == 0)
                continue;  // it sleeps
            const uint32_t noteOfGrenade = Call(ctx, base, actor_find_prop_of_object, actor, grenade, 1u, 3u);
            if (noteOfGrenade != kNone)
                Call(ctx, base, actor_learn_about_object, actor, grenade, kSeesItNow, kNone, 0u, noteOfGrenade, kNone, kNone);
        }
    }
})

// An actor wants to join others in what they do together, for example a formation. The behavior says how many may take part.
//   In:  r4 wish: where the actor may join {(2 bytes) the behavior, +2 (2 bytes) which place, +4 1 if that place is kept for it, +8 what they do
//        together, +12}; is empty afterwards if the actor takes the kept place
//        r5 state: the state of the actor's behavior {.., +36 what they do together, .., +42 (2 bytes) its place, +44 (byte) 1 if it began it}
//   Out: r3 = the number of what they do together, or -1 if the actor can't join
// (name unconfirmed)
H3_REPLACE_INT(82559018, joint_state_try_to_join, {
    // {12 bytes for each place {.., +4 who, +8 (2 bytes) its state}, .., +124 (2 bytes) which behavior, +126 (2 bytes) how many take part,
    // +128 (byte) 1 if all are there, .., +132 who may join}
    constexpr uint32_t kJointSize = 204, kPlaceSize = 12, kTakesPart = 3;
    enum WhoMayJoin : uint32_t { kUntilAllAreThere = 1, kUntilItIsFull = 2 };
    // {.., +2 (2 bytes) the kind of behavior, .., +64 (byte) 1 if others may join, .., +106 (2 bytes) how many at most, or -1}
    constexpr uint32_t kBehaviorEntrySize = 12;
    const uint32_t wish = ctx.r4.u32, state = ctx.r5.u32, together = Load32(wish + 8);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, together, kJointSize);
    const uint32_t behavior = Load32(kBehaviorTable + uint32_t(Short(joint + 124)) * kBehaviorEntrySize);
    const int32_t kind = Short(behavior + 2);
    if ((kind != 1 && kind != 2) || Load8(behavior + 64) == 0)
        return kNone;
    if (const int32_t most = Short(behavior + 106); most != -1)
    {
        const uint32_t who = Load32(joint + 132);
        const bool hasRoom = who == kUntilItIsFull && Short(joint + 126) < most;
        const bool isWaiting = who == kUntilAllAreThere && Load8(joint + 128) == 0;
        if (!hasRoom && !isWaiting)
            return kNone;
    }
    if (together == kNone)
        return kNone;

    // It takes part now, but it isn't the one who began
    Store8(state + 44, 0);
    Store32(state + 36, Load32(wish + 8));
    Store16(joint + 126, Load16(joint + 126) + 1);
    const uint32_t joined = Load32(wish + 8);
    if (Load32(wish + 4) != 1)
    {
        Store16(state + 42, kNone);  // no place yet
        return joined;
    }
    // A place was kept for it. The wish is fulfilled
    Store16(joint + uint32_t(Short(wish + 2)) * kPlaceSize + 8, kTakesPart);
    Store16(state + 42, Load16(wish + 2));
    Store16(wish, kNone);
    Store32(wish + 12, 0);
    Store32(wish + 8, kNone);
    Store16(wish + 2, kNone);
    Store32(wish + 4, 0);
    return joined;
})

// The enemy has broken an actor's nerve: does it run at the enemy now, to blow itself up with a grenade in each hand (a grunt does that)?
//   In:  r3 the actor
//   Out: r3 = 18, the number of that behavior, or -1
H3_REPLACE_INT(8252E380, impulse_broken_kamikaze, {
    constexpr uint32_t kNearest = 0x820242D4, kFarthest = 0x82022BBC;  // 3 and 15
    constexpr uint32_t kChance = 96;                                   // in the actor's properties for charges
    constexpr uint32_t kCampaign = 1, kToughLuck = 1 << 2;             // a kind of game; one of the skulls: enemies are always in luck
    constexpr uint32_t kKamikaze = 18, kClumpSize = 264, kPropSize = 60;
    constexpr int32_t kAnyNumber = 0x7FFF;
    const uint32_t actor = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t properties = Call(ctx, base, actor_get_charge_properties, actor);
    const uint32_t data = Actor(ctx, actor);
    if (properties == 0 || Load32(data + 1196) == kNone)
        return kNone;  // not the kind that does this, or no enemy

    const uint32_t skulls = Load32(TlsSlot(ctx, kGame) + 16) == kCampaign ? Load32(TlsSlot(ctx, kGame) + 340) : 0;
    if ((skulls & kToughLuck) == 0 && !(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) < Real(properties + kChance)))
        return kNone;  // not this time
    const double distance = Real(TlsElement(ctx, kProps, Load32(data + 1196), kPropSize) + 52);
    if (!(distance > Real(kNearest)) || !(distance < Real(kFarthest)))
        return kNone;

    // Not too many of its group at the same time
    const uint32_t clump = Load32(data + 108);
    if (clump == kNone)
        return kKamikaze;
    const uint32_t limits = Call(ctx, base, actor_get_charge_limits, actor);
    const int32_t most = limits != 0 ? Short(limits) : kAnyNumber;
    const uint32_t clumpData = TlsElement(ctx, kActorSquads, clump, kClumpSize);
    int32_t count = 0;
    if (Load8(clumpData + 36) != 0)
        for (uint32_t member = Load32(clumpData + 32); member != kNone;)
        {
            const uint32_t next = Load32(Actor(ctx, member) + 112);
            if (int16_t(Call(ctx, base, actor_find_behavior_depth, member, kKamikaze)) != -1)
                count = int16_t(count + 1);
            member = next;
        }
    return count < most ? kKamikaze : kNone;
})

// Turns the place where a leap ends, lifts it until no point of the ground sticks out of it, and says how well it lies on the ground then.
//   In:  r3 ground: points of the ground {(2 bytes) how many in a row, (2 bytes) how many rows, +4 the points, 12 bytes each, 32 to a row}
//        r6 end: the place where the leap ends, a matrix
//        r7 out: gets the turned and lifted place
//        f1 and f2: the two angles for the turn
//        r4 and r5 aren't used
//   Out: f1 = how high the ground is above the place, added up for all points: 0 fits best, others are below 0
// (name unconfirmed)
H3_REPLACE_FLOAT(823600D0, biped_leap_try_turn, {
    constexpr uint32_t kMatrixBytes = 52, kPointsInRow = 32, kPointSize = 12, kFitsNever = 0x82022024;
    const uint32_t ground = ctx.r3.u32, end = ctx.r6.u32, out = ctx.r7.u32;
    const double firstAngle = ctx.f1.f64, secondAngle = ctx.f2.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t position = frame.Address(0), turned = frame.Address(16), turn = frame.Address(80);
    const double zero = Real(kZero);
    ctx.f1.f64 = zero;
    ctx.f2.f64 = firstAngle;
    ctx.f3.f64 = secondAngle;
    Call(ctx, base, matrix4x3_from_angles, turn);
    Call(ctx, base, matrix4x3_multiply, end, turn, turned);
    Copy(position, end + 40, 12);

    double fits = Real(kFitsNever);
    const double upZ = Real(turned + 36);
    if (upZ > zero)
    {
        // The plane through the place: how far it is from the middle of the level, in the direction that is up there
        const double upX = Real(turned + 28), upY = Real(turned + 32), one = Real(kOne);
        const double alongX = Single(upX * Real(position)), alongY = Single(upY * Real(position + 4));
        double height = Real(position + 8), lifted = Real(turned + 48);
        const auto PlaneDistance = [&] { return -Single(upZ * height - Single(-alongX - alongY)); };
        double distance = PlaneDistance();
        fits = zero;
        uint32_t count = 0;  // of the points so far
        const auto Has = [&](uint32_t column, uint32_t row) {
            return ground != 0 && int32_t(column) < Short(ground) && int32_t(row) < Short(ground + 2);
        };
        for (uint32_t row = 0; Has(0, row); ++row)
            for (uint32_t column = 0; Has(column, row); ++column, ++count)
            {
                // How high is the ground above the plane at this point?
                const uint32_t point = ground + 4 + (row * kPointsInRow + column) * kPointSize;
                const double sum = Single(Single(Real(point + 4) * upY + Single(Real(point) * upX)) + distance);
                const double above = Single(Real(point + 8) - -Single(sum * Single(one / upZ)));
                if (above > zero)
                {
                    // It sticks out: lift the plane. Then all points before are that much farther below it
                    Store64(position, uint64_t(int64_t(int32_t(count))));
                    height = Single(above + height);
                    lifted = Single(lifted + above);
                    distance = PlaneDistance();
                    fits = -Single(Single(double(int32_t(count))) * above - fits);
                }
                else
                    fits = Single(above + fits);
            }
        StoreFloat(turned + 48, lifted);
    }
    Call(ctx, base, memory_copy, out, turned, kMatrixBytes);
    return float(fits);
})
