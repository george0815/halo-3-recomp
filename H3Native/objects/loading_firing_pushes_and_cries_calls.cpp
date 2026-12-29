// Weapons: loading, firing and what stops them from firing. Also pushes that wait for their turn, the small tasks of a character's motor
// system, and the sounds a character makes when it is hurt or dies.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_objects.h"
#include "types/weapon_names.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209FDE0, body_get_center);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820DC038, motor_state_find_task);
H3_GAME_FUNCTION(820DC088, motor_tasks_update);
H3_GAME_FUNCTION(820ECF88, motor_slot_end);
H3_GAME_FUNCTION(820EFBE8, body_part_get_place);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(82100858, weapon_barrel_start_recovery);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(82119DE8, bit_set_lowest);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(82247E50, property_lists_get_pair);
H3_GAME_FUNCTION(82250320, body_joint_get_pivots);
H3_GAME_FUNCTION(82251388, group_place_body);
H3_GAME_FUNCTION(8225BE68, line_hits_world);
H3_GAME_FUNCTION(82325780, object_get_range_class);
H3_GAME_FUNCTION(8233D7F8, object_push_now);
H3_GAME_FUNCTION(8233E6A0, unit_motor_tasks_update);
H3_GAME_FUNCTION(8233E7B8, object_motion_time_stamp);
H3_GAME_FUNCTION(82349BD8, weapon_play_reload_animation);
H3_GAME_FUNCTION(8234AC10, weapon_wait_for_host_numbers);
H3_GAME_FUNCTION(8234C410, weapon_barrel_may_fire_now);
H3_GAME_FUNCTION(8234CBD0, weapon_fill_magazine);
H3_GAME_FUNCTION(8234CD38, weapon_stop_reloading);
H3_GAME_FUNCTION(8234CDF0, weapon_begin_chambering);
H3_GAME_FUNCTION(8234E2F8, weapon_trigger_reset);
H3_GAME_FUNCTION(82350678, weapon_set_magazine_state);
H3_GAME_FUNCTION(82350F90, weapon_has_infinite_ammo);
H3_GAME_FUNCTION(823512D0, weapon_battery_is_empty);
H3_GAME_FUNCTION(823523F8, unit_speech_can_start);
H3_GAME_FUNCTION(82352658, unit_play_described_animation);
H3_GAME_FUNCTION(823AA930, unit_mark_parent_weapon_slot);
H3_GAME_FUNCTION(8251E658, ai_dialogue_get_involuntary_vocalization);

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using h3::native::cseries::whole_numbers::Divide;
    using h3::native::cseries::whole_numbers::Remainder;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    constexpr uint32_t kUnits = 0x1003;  // the types of objects that are characters, vehicles or giants: one bit each
    constexpr uint32_t kMagazineSize = 24, kBarrelSize = 52;                      // in the weapon itself
    constexpr uint32_t kMagazineDefinitionSize = 128, kBarrelDefinitionSize = 308;  // in its description

    bool Bit(uint32_t bits, uint32_t which) { return (bits >> which & 1) != 0; }
    uint32_t Definition(uint32_t object) { return TagData(Load32(object)); }
    uint32_t TypeBit(const PPCContext& ctx, uint32_t object) { return ShiftBit(Load8(ObjectEntry(ctx, object) + 3)); }

    // The motor state that a character is in, or 0
    uint32_t MotorState(uint32_t unit)
    {
        const uint32_t state = Load32(unit + uint32_t(Short(unit + 358)));
        return state == kNone ? 0 : Load32(kMotorStates + state * 4);
    }

    // One round every now and then: adds `perSecond` to a counter in each tick; each full second's worth is one round
    uint32_t RoundsThisTick(const PPCContext& ctx, uint32_t counterAt, int32_t perSecond)
    {
        const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals);
        const uint32_t rate = uint32_t(Short(clock + 4));
        int32_t rounds = int32_t(Divide(uint32_t(perSecond), rate));
        Store16(counterAt, Remainder(uint32_t(perSecond), rate) + Load16(counterAt));
        if (Short(counterAt) >= Short(clock + 4))
        {
            Store16(counterAt, uint32_t(Load16(counterAt)) - Load16(clock + 4));
            ++rounds;
        }
        return uint32_t(rounds);
    }

    // Is this barrel in a state where it can't begin to fire?
    bool BarrelIsBusy(uint32_t weapon, uint32_t barrel)
    {
        const int32_t state = Byte(weapon + barrel * kBarrelSize + 437);
        return state == 2 || state == 3;
    }

    // How many ticks some seconds are, rounded
    uint32_t Ticks(uint32_t clock, double seconds)
    {
        return uint32_t(ppc::Fctiwz(Single(double(Short(clock + 4)) * seconds + 0.5)));
    }
}

// Pushes an object, now or later. While the physics are running, pushes are kept in a list of 64, and are done afterwards. If the list is
// full, a push of a character or vehicle takes the place of one for something less important, which is then done at once.
//   In:  r3 the object
//        r4, r6 and r7: three yes/no notes for the push
//        r5: which part of it
//        r8: which way, three numbers
//        r9: where, three numbers
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8233D9D8, object_push, {
    // The list: how many there are, the pushes, a bit for each that may be thrown out, and whether pushes have to wait at all
    constexpr uint32_t kPushSize = 32, kMostPushes = 64, kUnimportant = 2052, kMustWait = 2060;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    // The push: {way, +12 where, +24 object, +28 which part, +30 notes}
    const uint32_t push = frame.Address(0);
    const uint32_t notes = (True(ctx.r4.u32) ? 1u : 0u) | (True(ctx.r6.u32) ? 2u : 0u) | (True(ctx.r7.u32) ? 4u : 0u);
    const bool isUnit = (TypeBit(ctx, object) & kUnits) != 0;
    Copy(push, ctx.r8.u32, 12);
    Copy(push + 12, ctx.r9.u32, 12);
    Store32(push + 24, object);
    Store16(push + 28, ctx.r5.u32);
    Store16(push + 30, notes);

    uint32_t result = object;
    const uint32_t list = TlsSlot(ctx, tls::kDamageGlobals);
    if (Load8(list + kMustWait) != 0)
    {
        const uint32_t count = Load32(list);
        if (int32_t(count) < int32_t(kMostPushes))
        {
            // There is room: note it at the end
            const uint32_t word = list + kUnimportant + uint32_t(int32_t(count) >> 5) * 4, bit = 1u << (count & 31);
            Store32(word, isUnit ? Load32(word) & ~bit : Load32(word) | bit);
            Copy(list + 4 + count * kPushSize, push, kPushSize);
            Store32(list, Load32(list) + 1);
            return result;
        }
        // The list is full: look for a less important push
        if (isUnit)
        {
            const uint32_t place = Call(ctx, base, bit_set_lowest, list + kUnimportant, kMostPushes);
            result = place;
            if (place != kNone)
            {
                result = Call(ctx, base, object_push_now, list + 4 + place * kPushSize);
                const uint32_t listNow = TlsSlot(ctx, tls::kDamageGlobals);
                Copy(listNow + 4 + place * kPushSize, push, kPushSize);
                const uint32_t word = listNow + kUnimportant + uint32_t(int32_t(place) >> 5) * 4;
                Store32(word, Load32(word) & ~(1u << (place & 31)));
                return result;
            }
        }
    }
    return Call(ctx, base, object_push_now, push);
})

// Lets the state that a character's body is in (walking, driving, jumping ..) go on by one tick, with all the small tasks that run
// beside it.
//   In:  r3 character
//   Out: r3 = 1 if anything goes on, so the character must not be put to rest
// (name unconfirmed)
H3_REPLACE_INT(8233E548, unit_motor_update, {
    constexpr uint32_t kUpdate = 16;  // where a state's function for this is
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit);
    GuestFrame frame(ctx, base, 48);
    if (MotorState(data) == 0)
        return 0;
    const uint32_t stateAt = data + uint32_t(Short(data + 358));
    // The tasks of the four slots, then the actions of the same slots, then the state itself
    const uint32_t tasks = Call(ctx, base, unit_motor_tasks_update, unit);
    const uint32_t actions = Call(ctx, base, motor_tasks_update, unit);
    const uint32_t functions = Load32(stateAt) == kNone ? 0 : Load32(kMotorStates + Load32(stateAt) * 4);
    const uint32_t state = CallIndirect(ctx, base, Load32(functions + kUpdate), unit, 0u);
    const uint32_t moves = Call(ctx, base, object_motion_time_stamp, unit);
    return (tasks | actions | state | moves) & 0xFF;
})

// Lets the tasks in a character's four motor slots go on by one tick. A task that says it is done is ended.
//   In:  r3 character
//   Out: r3 = 1 if there was any task
// (name unconfirmed)
H3_REPLACE_INT(8233E6A0, unit_motor_tasks_update, {
    constexpr uint32_t kSlots = 4, kSlotSize = 28, kUpdate = 16;
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    uint32_t any = 0;
    for (uint32_t i = 0; i < kSlots; ++i)
    {
        // A slot: {task, +4 action, +8 the state it belongs to, .., +26 is it valid}
        const uint32_t data = Data(ctx, unit), slot = data + uint32_t(Short(data + 354)) + i * kSlotSize;
        if (slot == 0 || Load32(slot) == kNone || Load32(slot + 8) == kNone || Load8(slot + 26) == 0)
            continue;
        const uint32_t kind = Load32(slot);
        // Which functions belong to this task?
        const uint32_t task = Call(ctx, base, motor_state_find_task, Load32(kMotorStates + Load32(slot + 8) * 4), kind);
        any |= kind != 0 ? 1u : 0u;
        if (task == 0)
            continue;
        const uint32_t update = Load32(task + kUpdate);
        // Let it do its work. 0 means that it is done
        if (update != 0 && !True(CallIndirect(ctx, base, update, unit, slot)))
        {
            const uint32_t definition = Call(ctx, base, object_get_definition_of_record, unit, slot);
            Call(ctx, base, motor_slot_end, unit, slot, definition);
        }
    }
    return any;
})

// Looks up which effects and sounds belong to a hit by a melee attack or an object's landing on some material.
//   In:  r3 object, r4 passed on, r5 the description where the table of effects is noted (+140), r6 the kind of hit, r7 and r8 the
//        material, r9 where to put the answer: seven numbers, all -1 if there is nothing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82344840, object_get_material_effects, {
    constexpr uint32_t kAnyMaterial = 0x827832DC;  // the number of the material that is used if none fits
    const uint32_t object = ctx.r3.u32, answer = ctx.r9.u32, effects = Load32(ctx.r5.u32 + 140);
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 7; ++i)
        Store32(answer + i * 4, kNone);
    if (effects == kNone)
        return object;
    // Where players fight each other, a thing that somebody owns is heard and seen by all, however far away
    const uint32_t game = TlsSlot(ctx, kGame), data = Data(ctx, object);
    const bool always = Load32(game + 16) == 2 && Load8(game + 20) != simulation::kClient && Load32(data + 208) != kNone;
    Store32(frame.Address(4), answer);
    return Call(ctx, base, material_hit_find_effects, always ? 1u : 0u, ctx.r4.u32, effects, uint32_t(Load16(kAnyMaterial)), ctx.r7.u32,
        ctx.r8.u32, ctx.r6.u32, 0u);
})

// Works on one magazine of a weapon for one tick: rounds that come back by themselves, and the steps of loading.
//   In:  r3 weapon, r4 which magazine
//   Out: r3 = 1 if anything goes on, so the weapon must not be put to rest
// (name unconfirmed)
H3_REPLACE_INT(82349E00, weapon_magazine_update, {
    // What a magazine is doing. "Loading" has three states: the first time, going on, and the last part
    constexpr uint32_t kLoadFirst = 1, kLoadLast = 3, kWaitForLoad = 5, kWait = 6;
    const uint32_t weapon = ctx.r3.u32, which = ctx.r4.u32, data = Data(ctx, weapon);
    // {state, +2 ticks left, .., +10 rounds in it, .., +14 counter for rounds that come back, +16 ticks until the rounds are in, ..,
    // +22 ..}
    const uint32_t magazine = data + which * kMagazineSize + 564;
    const uint32_t definition = Load32(Definition(data) + 1096) + which * kMagazineDefinitionSize;
    GuestFrame frame(ctx, base, 96);
    uint32_t busy = 0;

    // Weapons that fill up by themselves
    const int32_t perSecond = Short(definition + 4), before = Short(magazine + 10);
    if (perSecond > 0 && before < Short(definition + 10))
    {
        const uint32_t rounds = RoundsThisTick(ctx, magazine + 14, perSecond);
        if (int16_t(rounds) > 0)
        {
            const int32_t now = int16_t(rounds + uint32_t(before));
            Store16(magazine + 10, uint32_t(now));
            if (now > Short(definition + 10))
                Store16(magazine + 10, Load16(definition + 10));
            Call(ctx, base, weapon_wait_for_host_numbers, weapon);
            Call(ctx, base, unit_mark_parent_weapon_slot, weapon);
        }
        busy = 1;
    }
    for (const uint32_t timer : { 2u, 22u, 16u })
        if (Short(magazine + timer) > 0)
        {
            Store16(magazine + timer, uint32_t(Load16(magazine + timer)) - 1);
            busy = 1;
        }
    const uint32_t state = uint32_t(Short(magazine));
    if (state != 0)
        busy = 1;

    const uint32_t place = uint32_t(int32_t(int16_t(which)));
    if (state == kWaitForLoad)
    {
        Call(ctx, base, weapon_begin_chambering, weapon, place);
        return busy;
    }
    if (state == kWait)
    {
        if (Load16(magazine + 2) == 0)
            Call(ctx, base, weapon_set_magazine_state, weapon, place, 0u);
        return busy;
    }
    if (state < kLoadFirst || state > kLoadLast)
        return busy;

    // Loading: at some moment of the animation the rounds are put in
    if (Short(magazine + 16) > Short(magazine + 2))
        Store16(magazine + 16, Load16(magazine + 2));
    if (Load16(magazine + 16) == 0)
        Call(ctx, base, weapon_fill_magazine, weapon, place);
    if (Load16(magazine + 2) != 0)
        return busy;
    // This step is over. Go on with the next one? Only if there are rounds left, there is room, and nobody wants to fire
    const uint32_t endless = Call(ctx, base, weapon_has_infinite_ammo, weapon);
    const uint32_t left = Call(ctx, base, weapon_ammo_total, weapon, which, 0u);
    const bool first = Load16(magazine) == kLoadFirst;
    Call(ctx, base, weapon_set_magazine_state, weapon, place, first ? 0u : 4u);
    const bool firesFirst = Bit(Load16(data + 374), 1) && True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, 0u, 1u));
    const bool firesSecond = Bit(Load16(data + 374), 2) && True(Call(ctx, base, weapon_barrel_may_fire_now, weapon, 1u, 1u));
    uint32_t goesOn = 0;
    if (!first && (int32_t(left) > 0 || True(endless)) && Short(magazine + 10) < Short(definition + 10) && !Bit(Load32(definition), 0) &&
        !firesFirst && !firesSecond)
        goesOn = Call(ctx, base, weapon_play_reload_animation, weapon, place, Short(magazine) == 4 ? 1u : 0u);
    if (!True(goesOn))
        Call(ctx, base, weapon_stop_reloading, weapon, place, firesFirst || firesSecond ? 1u : 0u);
    return busy;
})

// Looks if a barrel of a weapon has no rounds left. If there are more rounds in the bag, the weapon is loaded; if not, the triggers are let
// go and the barrels that fire are stopped.
//   In:  r3 weapon, r4 which barrel
//   Out: r3 = 1 if the weapon has to be loaded first
// (name unconfirmed)
H3_REPLACE_INT(8234C250, weapon_load_if_empty, {
    const uint32_t weapon = ctx.r3.u32, data = Data(ctx, weapon), definition = Definition(data);
    const uint32_t barrel = Load32(definition + 1120) + ctx.r4.u32 * kBarrelDefinitionSize;
    const int32_t which = Short(barrel + 40);
    GuestFrame frame(ctx, base, 64);
    if (which == -1)
        return 0;  // it needs no magazine
    const uint32_t magazine = Load32(definition + 1096) + uint32_t(which) * kMagazineDefinitionSize;
    const int32_t rounds = Short(data + uint32_t(which) * kMagazineSize + 574);
    // Some barrels need all the rounds of one shot, others fire what there is
    const bool enoughForShot = rounds >= Short(barrel + 42) || Bit(Load32(barrel), 2);
    if (enoughForShot && rounds >= Short(barrel + 44) && rounds != 0)
        return 0;

    if (int32_t(Call(ctx, base, weapon_ammo_total, weapon, uint32_t(which), 0u)) > 0
        || True(Call(ctx, base, weapon_has_infinite_ammo, weapon))) if (rounds < Short(magazine + 10)) {
            if (!Bit(Load16(data + 374), 5) && Load32(data + 16) != kNone)
                Call(ctx, base, weapon_play_reload_animation, weapon, uint32_t(Load16(barrel + 40)), 0u);
            return 1;
        }
    // Nothing to load: let go of all triggers, and stop the barrels
    for (int32_t i = 0; i < int32_t(Load32(definition + 1104)); ++i)
        Call(ctx, base, weapon_trigger_reset, weapon, uint32_t(int32_t(int16_t(i))), 0u);
    for (int32_t i = 0; i < int32_t(Load32(definition + 1116)); ++i)
        if (Load8(data + uint32_t(i) * kBarrelSize + 437) == 1)
            Call(ctx, base, weapon_barrel_start_recovery, weapon, uint32_t(int32_t(int16_t(i))), 1u);
    return 0;
})

// Can a barrel of a weapon fire now?
//   In:  r3 weapon, r4 which barrel (16 bits), r5 1: only ask, don't stop the weapon's loading for it
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8234C410, weapon_barrel_may_fire_now, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kVehicle = 2;
    const uint32_t weapon = ctx.r3.u32, onlyAsk = ctx.r5.u32, data = Data(ctx, weapon), definition = Definition(data);
    const int32_t which = int16_t(ctx.r4.u32), barrels = int32_t(Load32(definition + 1116));
    GuestFrame frame(ctx, base, 112);
    if (which < 0 || which >= barrels)
        return 0;
    const uint32_t barrelDefinition = Load32(definition + 1120) + uint32_t(which) * kBarrelDefinitionSize;
    const uint32_t barrel = data + uint32_t(which) * kBarrelSize, flags = Load32(definition + 428);
    const uint32_t owner = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;

    // Weapons that must be ready first, that don't fire while their holder is hidden, and barrels that are held or busy
    if (Bit(flags, 11) && True(Call(ctx, base, weapon_battery_is_empty, weapon)) && Bit(Load16(barrel + 440), 6))
        return 0;
    const uint32_t holder = Load32(data + 16);
    if (Bit(flags, 25) && holder != kNone && Bit(Load32(Data(ctx, holder) + 276), 2))
        return 0;
    const uint32_t barrelNotes = Load16(barrel + 440);
    if (Bit(barrelNotes, 2) || BarrelIsBusy(data, uint32_t(which)))
        return 0;
    if (Bit(flags, 19) && owner != kNone && (TypeBit(ctx, owner) & kVehicle) != 0)
    {
        Call(ctx, base, unit_get_boost, owner);
        if (ctx.f1.f64 > Real(kZero))  // the vehicle speeds up
            return 0;
    }
    if (Bit(Load16(data + 372), 1))
        return 0;

    // Weapons with one trigger for two barrels wait for the other barrel. Some triggers have to be let go first
    if (Load32(definition + 1104) == 1)
    {
        constexpr uint32_t kBothInTurn = 5, kLetGoFirst = 1;
        if (barrels == 2 && Load16(Load32(definition + 1108) + 6) == kBothInTurn && BarrelIsBusy(data, which == 0 ? 1u : 0u))
            return 0;
        if (Load16(Load32(definition + 1108) + 6) == kLetGoFirst && !Bit(Load16(data + 546), 0))
            return 0;
    }

    const uint32_t magazineIndex = Load16(barrelDefinition + 40);
    if (int16_t(magazineIndex) == -1)
        return 1;  // it needs no rounds
    const uint32_t magazine = data + uint32_t(int32_t(int16_t(magazineIndex))) * kMagazineSize;
    const int32_t rounds = Short(magazine + 574);
    const bool enough =
        rounds >= Short(barrelDefinition + 44) && (rounds >= Short(barrelDefinition + 42) || Bit(Load32(barrelDefinition), 2));
    if (!enough && (True(onlyAsk) || Bit(barrelNotes, 6)))
        return 0;
    // Nobody is loading or changing the weapon
    if (Short(data + 388) <= 0 && Short(magazine + 580) <= 0)
        return 1;
    if (True(onlyAsk))
        return 1;
    // Some weapons stop loading when the trigger is pulled
    if (Load16(definition + 1030) != weapon_kinds::kShotgun || !enough)
        return 0;
    if (Load16(magazine + 564) != 0)
        Call(ctx, base, weapon_stop_reloading, weapon, magazineIndex, 1u);
    return 1;
})

// Lets a character cry out because it is hurt or dies: chooses the kind of cry by what hurt it and how badly, and plays it.
//   In:  r3 character, r4 the description of the damage or -1, r5 1: it dies, r6 used for the usual cry of death (1: a loud one), f1 how
//        much damage to the body, f2 how much to the shield
//   Out: r3 = 1 if it says something
// (name unconfirmed)
H3_REPLACE_INT(82352890, unit_say_damage, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The cries, as numbers of the list of "involuntary" sounds
    constexpr uint32_t kDieQuietly = 0, kDieByFall = 1, kDieFlying = 2, kDieLoudly = 4, kDieInFear = 5, kDieBlownAway = 8;
    constexpr uint32_t kHurtAgain = 9, kHurtBadly = 10, kHurtBadlyToo = 11, kHurt = 12, kHurtByFall = 13;
    constexpr uint32_t kFall = 1;  // the kind of damage
    constexpr uint32_t kSeldom = 0x82029A8C, kSometimes = 0x82022DB8, kMuchMore = 0x8203385C;  // 0.6667, 0.4, 0.2
    constexpr int32_t kLeader = 5;  // the rank from which on characters are too proud to scream in fear
    const uint32_t unit = ctx.r3.u32, damage = ctx.r4.u32, loud = ctx.r6.u32, data = Data(ctx, unit);
    const bool dies = True(ctx.r5.u32);
    const double toBody = ctx.f1.f64, toShield = ctx.f2.f64;
    const uint32_t speech = data + uint32_t(Short(data + 1022));
    GuestFrame frame(ctx, base, 192);

    int32_t kind = 0;
    bool throwsAway = false;
    if (damage != kNone)
    {
        const uint32_t description = TagData(damage);
        throwsAway = Bit(Load32(description + 20), 7);
        kind = Short(description + 18);
    }
    uint32_t cry = kNone;
    bool byHead = false;
    if (dies)
    {
        const bool blast = damage != kNone && !(Real(TagData(damage) + 64) < 2.0);
        const uint32_t actor = Load32(data + 364);
        const bool proud = actor != kNone ? Short(Actor(ctx, actor) + 770) >= kLeader
                                          : Real(data + 268) > Single(toBody + Real(kMuchMore));
        if (throwsAway)
            cry = kDieFlying;
        else if (kind == int32_t(kFall))
            cry = Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient ? kDieQuietly : kDieByFall;
        else if (blast)
            cry = kDieBlownAway;
        else if (kind == 3 || kind == 4 || kind == 9)
            cry = kDieFlying;
        else if (!proud && kind == 6)
            cry = kDieInFear;
        else
            cry = True(loud) ? kDieLoudly : kDieQuietly;
    }
    else if (Load16(speech + 70) == 0)  // it didn't cry out loudly a moment ago
    {
        const bool shielded = Real(data + 268) > Real(kZero);
        const uint32_t distance = frame.Address(0);
        ctx.f1.f64 = toShield;
        ctx.f2.f64 = toBody;
        Call(ctx, base, object_get_range_class, unit, 0u, 0u, distance);
        byHead = Load32(distance) == 2;
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        if (kind == int32_t(kFall))
            cry = kHurtByFall;
        else if (byHead)
            cry = !shielded ? kHurt : NextRandomUnit(seed) < Real(kSeldom) ? kHurtBadly : kHurtBadlyToo;
        // Smaller cries: at most three in a row, and only sometimes if it has just cried
        else if (Load16(speech + 68) == 0 && Short(speech + 66) < 3 && (Load8(speech + 14) == 0 || NextRandomUnit(seed) < Real(kSometimes)))
            cry = shielded ? kHurtAgain : kHurt;
    }
    if (cry == kNone)
        return 0;

    // May it speak now?
    const uint32_t sound = frame.Address(0), importance = dies ? 15u : 12u;
    Store32(sound, kNone);
    const uint32_t words = Call(ctx, base, ai_dialogue_get_involuntary_vocalization, cry);
    if (int16_t(words) == -1 || !True(Call(ctx, base, unit_speech_can_start, unit, importance, words, 0u, sound)))
        return 0;
    // {what to say, +2 how important, .., +8 .., +12 the sound, .., +18 ticks to wait, +20 to whom ..}
    const uint32_t request = frame.Address(16), clock = TlsSlot(ctx, tls::kGameTimeGlobals);
    for (uint32_t i = 0; i < 52; i += 4)
        Store32(request + i, 0);
    Store16(request, words);
    Store8(request + 2, importance);
    Store32(request + 8, kNone);
    Store32(request + 12, Load32(sound));
    Store16(request + 18, Ticks(clock, 0.25));
    Store16(request + 20, 0xFFFF);
    Store32(request + 24, kNone);
    Store32(request + 32, kNone);
    Call(ctx, base, unit_play_described_animation, unit, request);

    // Note when it may cry out again
    if (byHead)
    {
        Store16(speech + 70, Ticks(clock, 2.0));
        return 1;
    }
    const int32_t cries = int16_t(Load16(speech + 66) + 1);
    Store16(speech + 68, Ticks(clock, 0.5));
    Store16(speech + 66, uint32_t(cries));
    Store16(speech + 64, Ticks(clock, 1.5));
    if (cries == 3)
        Store16(speech + 68, Ticks(clock, 2.0));
    return 1;
})

// Checks a part of an object's body that touches a surface or is joined to another part: is something in between, or are the two
// ends of the joint pulled apart? Then the part is put back to where it came from.
//   In:  r3 object, r4 1: look at the joint too, r5 where the part was (vector), r7 which part, r8 the joint or -1, r9 the part at the
//        other end or -1
//   Out: r3 = 1 if the part was put back
// (name unconfirmed)
H3_REPLACE_INT(82346660, object_put_back_stuck_part, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBodySize = 144, kJointSize = 12;
    constexpr uint32_t kFarApart = 0x82058BFC;  // 0.001089: 0.001, the square of the distance
    constexpr uint32_t kMostStrikes = 3;
    constexpr uint32_t kIsSmall = 32;  // where the function is that a motor state has for this
    const uint32_t object = ctx.r3.u32, from = ctx.r5.u32, part = ctx.r7.u32, joint = ctx.r8.u32, other = ctx.r9.u32;
    const bool lookAtJoint = True(ctx.r4.u32);
    const uint32_t data = Data(ctx, object);
    const uint32_t body = Load32(Load32(kPhysicsBodies) + 68) + uint32_t(Load16(data + 162)) * kBodySize;
    GuestFrame frame(ctx, base, 512);
    const auto Sub = [](uint32_t a, uint32_t b, uint32_t i) { return Single(Real(a + i * 4) - Real(b + i * 4)); };

    const uint32_t middle = frame.Address(80), matrix = frame.Address(208);
    Call(ctx, base, body_get_center, body, part, middle);
    Call(ctx, base, body_part_get_place, body, part, matrix);

    bool stuck = false;
    const uint32_t firstPart = frame.Address(96), secondPart = frame.Address(16);
    if (lookAtJoint && joint != kNone)
    {
        Call(ctx, base, property_lists_get_pair, body, joint, firstPart, secondPart);
        const uint32_t first = Load32(firstPart), second = first == kNone ? kNone : Load32(secondPart);
        if (first != kNone && second != kNone)
        {
            // Where both parts think the joint is
            const uint32_t entry = Load32(body + 116) + joint * kJointSize;
            const uint32_t end = frame.Address(32), otherEnd = frame.Address(0);
            const uint32_t firstMatrix = frame.Address(144), secondMatrix = frame.Address(272);
            Call(ctx, base, body_joint_get_pivots, body, joint, end, otherEnd);
            Call(ctx, base, body_part_get_place, body, first, firstMatrix);
            Call(ctx, base, body_part_get_place, body, second, secondMatrix);
            Call(ctx, base, matrix4x3_transform_point, firstMatrix, end, end);
            Call(ctx, base, matrix4x3_transform_point, secondMatrix, otherEnd, otherEnd);
            const double x = Sub(otherEnd, end, 0), y = Sub(otherEnd, end, 1), z = Sub(otherEnd, end, 2);
            const double apart = Single(x * x + Single(z * z + Single(y * y)));
            // Too far apart several times is too much. It is forgotten again, one for every second tick
            if (apart > Real(kFarApart))
            {
                const uint32_t strikes = (Load8(entry + 3) + 1) & 0xFF;
                Store8(entry + 3, strikes);
                if (strikes >= kMostStrikes)
                {
                    stuck = true;
                    Store8(entry + 3, 0);
                }
            }
            if ((Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) & 1) == 0 && Load8(entry + 3) != 0)
                Store8(entry + 3, uint32_t(Load8(entry + 3)) - 1);
        }
    }

    // The way to look along: from where the part was to its middle now, or from the other part through the joint
    const uint32_t places = frame.Address(112), ways = frame.Address(32);  // up to two of each
    uint32_t count = 1;
    if (other == kNone)
    {
        Copy(places, from, 12);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(ways + i * 4, Sub(middle, places, i));
    }
    else
    {
        const uint32_t otherMiddle = frame.Address(32), end = frame.Address(112), otherEnd = frame.Address(64), place = frame.Address(0);
        Call(ctx, base, body_get_center, body, other, otherMiddle);
        Call(ctx, base, body_joint_get_pivots, body, joint, end, otherEnd);
        Call(ctx, base, property_lists_get_pair, body, joint, secondPart, firstPart);
        Call(ctx, base, matrix4x3_transform_point, matrix, Load32(secondPart) == other ? otherEnd : end, place);
        float way[6];
        for (uint32_t i = 0; i < 3; ++i)
        {
            way[i] = float(Sub(place, otherMiddle, i));
            way[3 + i] = float(Sub(middle, place, i));
        }
        Copy(places, otherMiddle, 12);
        Copy(places + 12, place, 12);
        for (uint32_t i = 0; i < 6; ++i)
            StoreFloat(ways + i * 4, way[i]);
        count = 2;
    }

    // Is there anything of the map on the way?
    for (uint32_t i = 0; i < count && !stuck; ++i)
    {
        const uint32_t line = frame.Address(144);
        Copy(line, places + i * 12, 12);
        Copy(line + 12, ways + i * 12, 12);
        const uint32_t function = Load32(MotorState(Data(ctx, object)) + kIsSmall);
        const uint32_t size = function != 0 ? CallIndirect(ctx, base, function, object) : 0;
        stuck = True(Call(ctx, base, line_hits_world, line, int16_t(size) == 0 ? 14u : 13u, Load32(data + 160), kNone));
    }
    if (!stuck)
        return 0;

    // Put the part back, turned as it is now: {forward, left, up, place}, four numbers each
    const uint32_t target = frame.Address(272);
    for (uint32_t row = 0; row < 3; ++row)
    {
        Copy(target + row * 16, matrix + 4 + row * 12, 12);
        StoreFloat(target + row * 16 + 12, 0.0);
    }
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(target + 48 + i * 4, Single(Real(places + i * 4) - Sub(middle, matrix + 40, i)));
    StoreFloat(target + 60, 0.0);
    Call(ctx, base, group_place_body, body, part, target);
    return 1;
})
