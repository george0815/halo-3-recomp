// How a character chooses where its next shots go, who of a group says something and when, and the small creatures of a swarm: how they come
// into the level and leave their swarm.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "comes_from.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cosine
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820AA188, ai_task_actor_iterator_new);
H3_GAME_FUNCTION(820AA338, ai_task_actor_iterator_next);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820D2FF0, ai_dialogue_purge_finished_vocalizations);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8219D360, angles_to_directions);
H3_GAME_FUNCTION(8219D3E0, vector_from_angle);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(8232E920, vehicle_list_seats);
H3_GAME_FUNCTION(82354898, object_get_outermost_vehicle);
H3_GAME_FUNCTION(824FE958, character_choose_variant);
H3_GAME_FUNCTION(8251C230, actor_may_leave_for_thing);
H3_GAME_FUNCTION(8251C6D0, point_move_randomly);
H3_GAME_FUNCTION(82520D98, speech_ended);
H3_GAME_FUNCTION(82521488, speech_choose_line);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(82523068, vocalization_timers_get_for_team);
H3_GAME_FUNCTION(825238D8, spoken_event_delay_overlap);
H3_GAME_FUNCTION(82524288, group_note_awake);
H3_GAME_FUNCTION(82524F48, swarm_link_object);
H3_GAME_FUNCTION(82525030, swarm_remove_creature);
H3_GAME_FUNCTION(82526B00, ai_object_record_from_object);
H3_GAME_FUNCTION(8255DE38, flock_forget_object);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSquadSize = 176, kLineSize = 92;
    constexpr uint32_t kTwo = 0x820242D8, kTenth = 0x82022DBC;
    constexpr uint32_t kNoneShort = 0xFFFF;

    uint32_t Line(const PPCContext& ctx, uint32_t line) { return TlsElement(ctx, tls::kSpokenLines, line, kLineSize); }

    // The game's cosine, sine and so on. Their results are rounded to a small number
    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }
    double Tangent(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, game_tan);
        return Single(ctx.f1.f64);
    }
    double AngleOf(PPCContext& ctx, uint8_t* base, double across, double along)
    {
        ctx.f1.f64 = across;
        ctx.f2.f64 = along;
        Call(ctx, base, game_atan2);
        return Single(ctx.f1.f64);
    }

    // Who of several characters says something: the one for whom importance times chance is highest
    struct BestSpeaker
    {
        PPCContext& ctx;
        uint8_t* const base;
        const uint32_t speech, about, event;  // what the function was given
        const uint32_t chanceAt, whomAt;      // where the next function puts its answers
        uint32_t unit = kNone, whom = kNone, line = kNoneShort;
        double chance = Real(kZero), importance = Real(kZero), score = Real(kZero);

        void Try(uint32_t candidate)
        {
            const uint32_t found = Call(ctx, base, speech_choose_line, speech, about, event, candidate, whomAt, chanceAt);
            const double itsChance = Real(chanceAt);
            if (int16_t(found) == -1 || !(itsChance > Real(kZero)))
                return;
            Call(ctx, base, unit_get_importance, candidate);
            const double itsImportance = ctx.f1.f64, itsScore = Single(itsImportance * itsChance);
            if (!(itsScore > score))
                return;
            unit = candidate;
            whom = Load32(whomAt);
            line = found;
            chance = itsChance;
            importance = itsImportance;
            score = itsScore;
        }
        void Write(uint32_t whomTo, uint32_t lineTo, uint32_t chanceTo, uint32_t importanceTo) const
        {
            StoreFloat(chanceTo, chance);
            StoreFloat(importanceTo, importance);
            Store32(whomTo, whom);
            Store16(lineTo, line);
        }
    };
}

// Plans where the next shots of a character go: they begin beside the target and move across it, as somebody does who is still aiming.
//   In:  r3 actor {+1720 bits, +2316 ticks that this takes, +2372 the target, +2436 where it begins, +2448 how far it moves in a tick};
//        r4 the weapon's object, or -1; r5 properties of the weapon for this character; r6 how exactly it shoots: {+12 how far beside,
//        +16 and +28 angles, +20 and +24 length of the way, +32 and +36 seconds, +48 and +52 .., +56 how fast it may turn,
//        +60 the largest angle}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8251C8A0, actor_plan_burst, {
    constexpr uint32_t kIsReady = 1 << 0, kUsesOther = 1 << 12, kIsSpecial = 1 << 13, kWantsSpecial = 1 << 14, kWasReady = 1 << 15;
    constexpr uint32_t k45Degrees = 0x82029244, kOneAndHalf = 0x82026484;
    const uint32_t handle = ctx.r3.u32, weapon = ctx.r4.u32, properties = ctx.r5.u32, exactness = ctx.r6.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t side = frame.Address(16), target = frame.Address(32), bits = actor + 1720, ticksAt = actor + 2316;
    const auto Allowed = [&](uint32_t offset) { return Real(exactness + offset); };
    const auto SetBit = [&](uint32_t bit, bool isSet) { Store32(bits, isSet ? Load32(bits) | bit : Load32(bits) & ~bit); };

    // A special burst needs a weapon with a second way to shoot
    const uint32_t weaponTag = weapon == kNone ? 0 : TagData(Load32(Data(ctx, weapon)));
    if ((Load32(bits) & kWantsSpecial) != 0)
    {
        const bool isAllowed = True(Call(ctx, base, actor_may_leave_for_thing, handle, uint32_t(Load16(properties + 130))));
        if (!isAllowed || (weaponTag != 0 && int32_t(Load32(weaponTag + 1116)) <= 1))
            SetBit(kWantsSpecial, false);
    }
    SetBit(kIsSpecial, (Load32(bits) & kWantsSpecial) != 0);
    SetBit(kWantsSpecial, false);

    // How long it takes
    const uint32_t time = TlsSlot(ctx, kGameTime), seed = TlsSlot(ctx, kRandomSeed);
    const auto Between = [&](double low, double high) { return Single(NextRandomUnit(seed) * Single(high - low) + low); };
    const auto WholeTicks = [](double ticks) { return ToWhole(ticks); };
    const auto TicksNow = [&] { return Single(double(Short(ticksAt))); };
    const double seconds = Between(Allowed(32), Allowed(36));
    Store16(ticksAt, WholeTicks(Single(seconds * Single(double(Short(time + 4))) + Real(kHalf))));
    Store32(actor + 2336, Load32(time + 12));
    SetBit(kWasReady, (Load32(bits) & kIsReady) != 0);

    // How much each of its shots goes astray
    const double first = Allowed(48), second = Allowed(52);
    StoreFloat(actor + 2492, first > Real(kZero) ? first : Real(kZero));
    StoreFloat(actor + 2488, second);
    if ((Load32(bits) & (kIsSpecial | kUsesOther)) != 0)
    {
        if (Real(properties + 140) > Real(kZero))
            StoreFloat(actor + 2492, Single(Real(properties + 140) * Real(actor + 2492)));
        StoreFloat(actor + 2488, Single(Real(properties + 144) + second));
    }

    // Does it shoot at something it doesn't see? Then the target is somewhere around there
    ctx.f1.f64 = Real(properties + 36);
    bool isUnseen = false;
    if (ctx.f1.f64 > Real(kZero) && Load16(actor + 2342) == 1)
    {
        const uint32_t known = TlsElement(ctx, kProps, Load32(actor + 2344), 60);
        isUnseen = Byte(known + 28) < 1 || (Load8(known + 30) & 0xF0) == 0;
    }
    {
        // At 60 ticks per second, H3Recomp/hooks/ai_combat.cpp makes a burst that is too short a little longer here
        const h3::native::ComesFrom place(ctx, 0x8251CB20);
        const KeptRegister actorForHook(ctx.r31, actor);
        Call(ctx, base, ai_point_get_world_position, actor + 2372, target);
    }
    if (isUnseen)
        Call(ctx, base, point_move_randomly, target);

    // To the side of the target, on the level; half of the time to the other side
    const double x = Single(Real(target) - Real(actor + 844)), y = Single(Real(target + 4) - Real(actor + 848));
    const double z = Single(Real(target + 8) - Real(actor + 852)), zero = Real(kZero);
    StoreFloat(side, Single(y - Single(z * zero)));
    StoreFloat(side + 4, Single(Single(z * zero) - x));
    StoreFloat(side + 8, Single(x * zero - Single(y * zero)));
    Call(ctx, base, vector3d_normalize, side);
    const double distance = Single(std::sqrt(Single(x * x + Single(z * z + Single(y * y)))));
    StoreFloat(actor + 2332, distance);
    const bool isOtherSide = (NextRandom(seed) & 0x80000000) != 0;
    const double sideX = isOtherSide ? -Real(side) : Real(side), sideY = isOtherSide ? -Real(side + 4) : Real(side + 4);
    const double sideZ = isOtherSide ? -Real(side + 8) : Real(side + 8);

    // The angle of its begin around the target, the one in which it moves, and how far both are
    const double beginAngle = Between(-Allowed(16), Allowed(16));
    const double moveAngle = Single(Between(-Allowed(28), Allowed(28)) + beginAngle);
    double beside = Allowed(12), length = Between(Allowed(20), Allowed(24));
    if (beside > zero && distance > zero && AngleOf(ctx, base, beside, distance) > Allowed(60))
        beside = Single(Tangent(ctx, base, Allowed(60)) * distance);
    if (length > zero && distance > zero)
    {
        const double twice = Single(Allowed(60) * Real(kTwo));
        if (AngleOf(ctx, base, length, distance) > twice)
            length = Single(Tangent(ctx, base, twice) * distance);
    }
    // So far it can turn in the time
    const double turns = Allowed(56);
    if (Short(ticksAt) > 0 && turns > zero)
    {
        double angle = Single(Single(Real(time + 8) * TicksNow()) * turns);
        if (angle > Real(k45Degrees))
            angle = Real(k45Degrees);
        const double reach = Single(Real(actor + 2388) * Tangent(ctx, base, angle));
        if (beside > reach)
        {
            // Too far: it takes longer, but not more than one and a half times as long
            const double most = Single(reach * Real(kOneAndHalf));
            if (beside < most)
                Store16(ticksAt, WholeTicks(Single(Single(beside / reach) * TicksNow() + Real(kHalf))));
            else
            {
                length = Single(Single(most / beside) * length);
                beside = most;
                Store16(ticksAt, WholeTicks(Single(TicksNow() * Real(kOneAndHalf) + Real(kHalf))));
            }
        }
    }

    const double beginAcross = Cosine(ctx, base, beginAngle), beginUp = Sine(ctx, base, beginAngle);
    const double moveAcross = Cosine(ctx, base, moveAngle), moveUp = Sine(ctx, base, moveAngle);
    const uint32_t begin = actor + 2436, move = actor + 2448;
    StoreFloat(begin, Single(Single(sideX * beginAcross + Single(beginUp * zero)) * beside));
    StoreFloat(begin + 4, Single(Single(sideY * beginAcross + Single(beginUp * zero)) * beside));
    StoreFloat(begin + 8, Single(Single(sideZ * beginAcross + beginUp) * beside));
    double moves[3] = { -Single(Single(sideX * moveAcross + Single(moveUp * zero)) * length),
                        -Single(Single(sideY * moveAcross + Single(moveUp * zero)) * length),
                        -Single(Single(sideZ * moveAcross + moveUp) * length) };
    if (Short(ticksAt) > 0)
    {
        const double perTick = Single(Real(kOne) / TicksNow());
        for (double& part : moves)
            part = Single(perTick * part);
    }
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(move + i * 4, moves[i]);
    Copy(actor + 2408, actor + 2372, 16);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(actor + 2460 + i, Single(Real(begin + i) + Real(target + i)));
    return ctx.r3.u32;
})

// Chooses who of the people in the same vehicle says something.
//   In:  r3 speech: the list of lines
//        r4 about: what it is about: {.., +40 who has done it, +44 that one's data, .., +68 whom it concerns}
//        r5 event: what happens: one of h3::native::speech
//        r7 whomTo: where to put about whom
//        r8 lineTo: where to put which line
//        r9 chanceTo: where to put the chance
//        r10 importanceTo: where to put how important it is
//   Out: r3 = the unit, or -1
// (name unconfirmed)
H3_REPLACE_INT(82522940, speech_choose_rider, {
    constexpr uint32_t kIsVehicle = 1, kMostSeats = 64;
    const uint32_t speech = ctx.r3.u32, about = ctx.r4.u32, event = ctx.r5.u32;
    const uint32_t whomTo = ctx.r7.u32, lineTo = ctx.r8.u32, chanceTo = ctx.r9.u32, importanceTo = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 960);
    const uint32_t countAt = frame.Address(0), seats = frame.Address(16);
    BestSpeaker best{ ctx, base, speech, about, event, frame.Address(0), frame.Address(4) };
    const auto TryRiders = [&] {
        const uint32_t who = Load32(about + 44);
        // Only if that one sits in a vehicle
        if (who == 0 || Load32(who + 16) == kNone || Load16(who + 582) == kNoneShort)
            return;
        const uint32_t vehicle = Load32(who + 16);
        if (Load8(ObjectEntry(ctx, vehicle) + 3) != kIsVehicle)
            return;
        Store16(countAt, 0);
        // All seats, those of its guns too
        const uint32_t whole = Call(ctx, base, object_get_outermost_vehicle, vehicle);
        Call(ctx, base, vehicle_list_seats, whole, seats, countAt, kMostSeats, 0u);
        const int32_t count = Short(countAt);
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t entry = seats + uint32_t(i) * 12;
            const uint32_t rider = Call(ctx, base, unit_rider_in_seat, Load32(entry), uint32_t(Load16(entry + 4)));
            // Not those two themselves
            if (rider == Load32(about + 40) || rider == Load32(about + 68) || rider == kNone)
                continue;
            // Only friends that are AI characters
            const uint32_t data = Data(ctx, rider);
            if (!True(Call(ctx, base, teams_are_enemies, Load32(data + 376), Load32(Load32(about + 44) + 376)))
                && Load32(data + 364) != kNone) best.Try(rider);
        }
    };
    TryRiders();
    best.Write(whomTo, lineTo, chanceTo, importanceTo);
    return best.unit;
})

// Chooses who of the characters that have the same task says something.
//   In:  r3 speech: the list of lines
//        r4 about: what it is about: {.., +48 the actor that has done it}
//        r5 event: what happens: one of h3::native::speech
//        r6 whomTo: where to put about whom
//        r7 lineTo: where to put which line
//        r8 chanceTo: where to put the chance
//        r9 importanceTo: where to put how important it is
//   Out: r3 = the unit, or -1
// (name unconfirmed)
H3_REPLACE_INT(82522F08, speech_choose_from_task, {
    const uint32_t speech = ctx.r3.u32, about = ctx.r4.u32, event = ctx.r5.u32;
    const uint32_t whomTo = ctx.r6.u32, lineTo = ctx.r7.u32, chanceTo = ctx.r8.u32, importanceTo = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t cursor = frame.Address(16);
    BestSpeaker best{ ctx, base, speech, about, event, frame.Address(0), frame.Address(4) };
    // Only an actor in a squad can have a task
    if (const uint32_t actor = Load32(about + 48); actor != 0 && Load32(actor + 48) != kNone)
    {
        const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(actor + 48), kSquadSize);
        if (True(Call(ctx, base, objective_task_reference_valid, squad)))
        {
            Call(ctx, base, ai_task_actor_iterator_new, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)), cursor);
            // Try all who have it, and keep the best one
            while (const uint32_t other = Call(ctx, base, ai_task_actor_iterator_next, cursor))
                if (Load32(other + 20) != kNone)
                    best.Try(Load32(other + 20));
        }
    }
    best.Write(whomTo, lineTo, chanceTo, importanceTo);
    return best.unit;
})

// Puts a line into the list of those that a team is going to say. The lines are sorted by time; what comes later is moved so that nobody
// talks at the same time, or is dropped if it would come too late.
//   In:  r3 the list {+2000 the first line, +2004 how many, +2008 the only one who may talk, or -1}; r4 the new line {+4 who says it,
//        +14 answers another line, +16 when it was meant, +20 when it comes, +30 how many ticks late it may be, +44 to whom,
//        +76 which line it answers, +80 is dropped, +88 the next}
//   Out: r3 = 1 if it was put in
// (name unconfirmed)
H3_REPLACE_INT(82523A68, speech_add_line, {
    constexpr uint32_t kFifth = 0x8203385C;  // 0.2: seconds between two lines
    const uint32_t list = ctx.r3.u32, handle = ctx.r4.u32, line = Line(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // It must not be too late, and an answer has to come directly behind its question
    const auto IsUseful = [](uint32_t entry, uint32_t before) {
        if (int32_t(Load32(entry + 20) - Load32(entry + 16)) > Short(entry + 30))
            return false;
        return Load8(entry + 14) == 0 || Load32(entry + 76) == kNone || Load32(entry + 76) == before;
    };
    const auto Insert = [&] {
        const uint32_t only = Load32(list + 2008);
        if (only != kNone && Load32(line + 4) != only && Load32(line + 44) != only)
            return false;
        // Find its place
        uint32_t before = kNone, after = Load32(list + 2000);
        while (after != kNone)
        {
            const uint32_t other = Line(ctx, after);
            Call(ctx, base, spoken_event_delay_overlap, other, line);  // it waits until that one has ended
            if (int32_t(Load32(line + 20)) <= int32_t(Load32(other + 20)))
                break;
            before = after;
            after = Load32(other + 88);
        }
        if (!IsUseful(line, before))
            return false;
        Store32(before != kNone ? Line(ctx, before) + 88 : list + 2000, handle);
        Store32(line + 88, after);
        Store16(list + 2004, Load16(list + 2004) + 1u);

        // Those behind it wait
        const uint32_t time = TlsSlot(ctx, kGameTime);
        uint32_t last = line;
        for (uint32_t id = after; id != kNone;)
        {
            const uint32_t entry = Line(ctx, id);
            const double pause = Single(Single(double(Short(time + 4))) * Real(kFifth) + Real(kHalf));
            const int32_t earliest = int32_t(ToWhole(pause) + Load32(last + 20));
            Store32(entry + 20, uint32_t(std::max(int32_t(Load32(entry + 20)), earliest)));
            Call(ctx, base, spoken_event_delay_overlap, last, entry);
            if (Load8(entry + 80) == 0)
            {
                if (IsUseful(entry, before))
                {
                    last = entry;
                    before = id;
                }
                else
                    Call(ctx, base, group_note_awake, list, id);
            }
            id = Load32(entry + 88);
        }
        return true;
    };
    const bool isAdded = Insert();
    Call(ctx, base, ai_dialogue_purge_finished_vocalizations, list);  // removes what was dropped
    return isAdded ? 1 : 0;
})

// Drops a line that a character was going to say. If it has already begun, it only counts as ended.
//   In:  r3 unit; r4 line, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82524338, unit_drop_line, {
    const uint32_t unit = ctx.r3.u32, handle = ctx.r4.u32;
    if (handle == kNone)
        return unit;
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Call(ctx, base, vocalization_timers_get_for_team, uint32_t(int32_t(int16_t(Load32(Data(ctx, unit) + 376)))));
    const uint32_t line = Line(ctx, handle);
    // It hasn't begun yet
    if (Load8(line + 73) == 0)
    {
        // Somebody waits for an answer: another one may give it
        if (Load32(line + 48) != 0 && Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
            Call(ctx, base, speech_ended, Load32(line + 4), kNone, kNone, line + 40);
        Call(ctx, base, group_note_awake, list, handle);
    }
    else
        Store8(line + 80, 1);
    return Call(ctx, base, ai_dialogue_purge_finished_vocalizations, list);
})

// Makes a new small creature for a swarm, such as a flood infection form that comes out of a body.
//   In:  r3 the swarm; r4 the character's tag; r5 the object's tag; r6 the place {+8 position, +24 angles, +36 bits, +56 its variant};
//        r7 = 1 if it has to be exactly there; r8 = 1 if it is counted for all of the level
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(82524810, swarm_new_creature, {
    constexpr uint32_t kBurstsOut = 1 << 0, kHasAngles = 1 << 1;  // bits of the place
    constexpr uint32_t kFullCircle = 0x820249C8, kHalfCircle = 0x82024F00, k75Degrees = 0x82058C48, k15Degrees = 0x82058800;
    constexpr uint32_t kIsCounted = 1 << 9;  // a bit of the object
    const uint32_t swarm = ctx.r3.u32, character = ctx.r4.u32, tag = ctx.r5.u32, place = ctx.r6.u32;
    const bool isExact = True(ctx.r7.u32), isCounted = True(ctx.r8.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 560);
    // The description of the new object {+12 its variant, +28 position, +40 forward, +52 up, +64 speed}
    const uint32_t direction = frame.Address(8), side = frame.Address(24), description = frame.Address(48);
    const uint32_t position = description + 28, forward = description + 40;
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    Call(ctx, base, object_description_begin, description, tag, kNone, 0u);
    Call(ctx, base, ai_point_get_world_position, place + 8, position);
    if ((Load32(place + 36) & kHasAngles) == 0)
    {
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        // A random number from 0 to 1, moved by something, rounded only once
        const auto RandomAnd = [&](double more) { return Single(Single(double(NextRandom(seed) >> 16)) * Real(kRandomToUnit) + more); };
        ctx.f1.f64 = Single(NextRandomUnit(seed) * Real(kFullCircle) - Real(kHalfCircle));
        Call(ctx, base, vector_from_angle, direction);
        Copy(forward, direction, 12);
        if ((Load32(place + 36) & kBurstsOut) == 0)
        {
            if (!isExact)
            {
                // Somewhere around it, so that they don't stand in each other
                const double moveX = RandomAnd(-Real(kHalf)), moveY = RandomAnd(-Real(kHalf));
                StoreFloat(position, Single(Real(position) + moveX));
                StoreFloat(position + 4, Single(Real(position + 4) + moveY));
            }
        }
        else
        {
            // It jumps up from there, 15 to 90 degrees high
            const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8), zero = Real(kZero);
            StoreFloat(side, Single(y - Single(z * zero)));
            StoreFloat(side + 4, Single(Single(z * zero) - x));
            StoreFloat(side + 8, Single(x * zero - Single(y * zero)));
            const double speed = RandomAnd(Real(kTwo));
            const double angle = Single(NextRandomUnit(seed) * Real(k75Degrees) + Real(k15Degrees));
            const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
            ctx.f1.f64 = sine;
            ctx.f2.f64 = cosine;
            Call(ctx, base, vector3d_rotate_about_axis, direction, side);
            for (uint32_t i = 0; i < 12; i += 4)
            {
                StoreFloat(description + 64 + i, Single(Real(direction + i) * speed));
                StoreFloat(position + i, Single(Real(direction + i) * Real(kTenth) + Real(position + i)));
            }
            StoreFloat(position + 8, Single(Real(position + 8) + Real(kTenth)));
        }
    }
    else
        Call(ctx, base, angles_to_directions, forward, description + 52, place + 24);
    uint32_t variant = Load32(place + 56);
    if (variant == 0)
        variant = Call(ctx, base, character_choose_variant, character);
    Store32(description + 12, variant);
    Store16(description + 308, 0);
    Store16(description + 310, 192);
    Store16(description + 312, 2);
    const uint32_t object = Call(ctx, base, object_new, description);
    if (object == kNone)
        return object;

    // Its part for the AI {+4 and +12 to +32 links, +8 the swarm, +100 path}
    const uint32_t data = Data(ctx, object), part = data + uint32_t(Short(data + 374));
    if (Load32(data + 368) == 0 && part != 0)
    {
        Store16(part, 0);
        for (const uint32_t link : { 4u, 8u, 12u, 16u, 32u, 80u })
            Store32(part + link, kNone);
        Copy(part + 20, kZeroVector, 12);
        Store8(part + 86, 0);
        Store16(part + 176, 0);
        Copy(part + 180, kZeroVector, 12);
        Store16(part + 102, 0);
        Store16(part + 100, kNoneShort);
        Copy(part + 116, kZeroVector, 12);
        if (isCounted)
            Store16(data + 364, Load16(data + 364) | kIsCounted);
        if (True(Call(ctx, base, swarm_link_object, swarm, object)))
        {
            Call(ctx, base, ai_object_record_from_object, object, part);
            return object;
        }
    }
    // It can't join: remove it again
    Call(ctx, base, object_delete, object);
    return kNone;
})

// Takes an object that is about to vanish out of the group with which it moves: a swarm of small creatures, or a flock of birds.
//   In:  r3 the object
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82528518, object_leave_group, {
    constexpr uint32_t kIsCreature = 11, kInSwarm = 0, kInFlock = 1, kIsAttacked = 1 << 5;
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), kind = Load32(data + 368);
    // A bird: only its flock has to know
    if (kind == kInFlock)
        return Call(ctx, base, flock_forget_object, object);
    if (kind != kInSwarm || Load8(data + 154) != kIsCreature)
        return object;
    const uint32_t part = data + uint32_t(Short(data + 374));
    if (part == 0 || Load32(part + 8) == kNone)
        return object;
    // It lets go of the one that it hangs on
    if (Load32(part + 80) != kNone)
    {
        const uint32_t victim = TlsElement(ctx, kTargets, Load32(TlsElement(ctx, kProps, Load32(part + 80), 60) + 12), 196);
        Store16(victim + 48, Load16(victim + 48) & ~kIsAttacked);
        Store16(part + 84, kNoneShort);
    }
    return Call(ctx, base, swarm_remove_creature, Load32(part + 8), object, 0u, 1u);
})
