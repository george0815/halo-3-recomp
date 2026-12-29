// Small changes to objects and to what the AI does with them: animations, a weapon that charges up, swarms, orders.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(820A1AD0, object_is_upended);
H3_GAME_FUNCTION(820CB738, actor_get_squad_leader_relation);
H3_GAME_FUNCTION(820D3CE0, object_set_flag_364);
H3_GAME_FUNCTION(820ED108, linked_flag_set);
H3_GAME_FUNCTION(820EDED8, game_floor);  // floor
H3_GAME_FUNCTION(8234E840, weapon_barrel_reset);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;

    // A vehicle has opened or closed: its animation (+336) may end, and it is in this step from now on (+358 where that is noted): 0 and 1 closed,
    // 2 opening, 3 open. Returns 1
    uint32_t VehicleStepSet(PPCContext& ctx, uint8_t* base, uint32_t vehicle, uint32_t step)
    {
        GuestFrame frame(ctx, base, 16);
        const uint32_t data = Data(ctx, vehicle), task = data + SignedShort(data + 358);
        Call(ctx, base, linked_flag_set, data + SignedShort(data + 336), 1u);
        Store16(task + 8, step);
        return 1;
    }
}

// A vehicle has opened.
//   In:  r3 vehicle
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238F1F0, motor_task_vehicle_open_ended, {
    return VehicleStepSet(ctx, base, ctx.r3.u32, 3);
})

// A vehicle has closed.
//   In:  r3 vehicle
//   Out: r3 = 1
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238F3F0, motor_task_vehicle_close_ended, {
    return VehicleStepSet(ctx, base, ctx.r3.u32, 1);
})

// The last part of a barrel's rest after a burst: works out how many ticks it takes until the barrel can fire again. If it takes none, the
// barrel is ready at once.
//   In:  r3 weapon {+436 52 bytes for each barrel {+1 its state, +2 how many ticks that lasts}}; r4 which barrel
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8234E8B8, weapon_barrel_end_recovery, {
    const uint32_t weapon = ctx.r3.u32;
    constexpr uint32_t kBarrelBytes = 52, kDefinitionBytes = 308, kRests = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t which = Signed16(ctx.r4.u32), data = Data(ctx, weapon), barrel = data + 436 + which * kBarrelBytes;
    // How long does it rest, and which part of that is over already?
    const uint32_t definition = Load32(TagData(Load32(data)) + 1120) + which * kDefinitionBytes;
    const double seconds = Real(definition + 32), isOver = Real(definition + 36);
    // Seconds times ticks per second. The original leaves its numbers on the stack; so do we
    const uint32_t perSecond = SignedShort(TlsSlot(ctx, tls::kGameTimeGlobals) + 4);
    Store64(frame.Address(8), uint64_t(int64_t(int32_t(perSecond))));
    ctx.f1.f64 = Single(ToReal(perSecond) * seconds);
    Call(ctx, base, game_floor);
    const uint32_t whole = ToWhole(Single(ctx.f1.f64));
    Store64(frame.Address(0), uint64_t(int64_t(int32_t(perSecond))));
    Store32(frame.Address(8), whole);
    ctx.f1.f64 = Single(Single(Single(Real(kOne) - isOver) * seconds) * ToReal(perSecond));
    Call(ctx, base, game_floor);
    const uint32_t before = ToWhole(Single(ctx.f1.f64));
    Store32(frame.Address(0), before);
    Store8(barrel + 1, kRests);
    Store16(barrel + 2, whole - before);
    if (whole == before)
        Call(ctx, base, weapon_barrel_reset, weapon, uint32_t(ctx.r4.u32));
    return ctx.r3.u32;
})

// Lets a small creature belong to a swarm. The creatures of a swarm form a list, in which each knows the next one.
//   In:  r3 swarm (52 bytes) {+4 its actor, +20 how many, +24 first creature}; r4 creature {+364 flags: 0x200 it is counted, +368 has to be 0,
//          +374 where this is noted {+4 the actor, +8 its swarm, +12 the next creature}}
//   Out: r3 = 1, or 0 when it can't or belongs to one already
// (name unconfirmed)
H3_REPLACE_INT(82524F48, swarm_link_object, {
    const uint32_t swarmId = ctx.r3.u32, creature = ctx.r4.u32;
    constexpr uint32_t kIsCounted = 0x200;
    GuestFrame frame(ctx, base, 16);
    const uint32_t swarm = TlsElement(ctx, tls::kSwarms, swarmId, 52), data = Data(ctx, creature), membership = data + SignedShort(data + 374);
    if (Load32(data + 368) != 0 || membership == 0 || Load32(membership + 8) != kNone)
        return 0;
    // Put it at the beginning of the list
    Store32(membership + 12, Load32(swarm + 24));
    Store32(swarm + 24, creature);
    Store32(membership + 8, swarmId);
    Store32(membership + 4, Load32(swarm + 4));
    Call(ctx, base, object_set_flag_364, creature, 1u);
    // Count it, in the whole level and in its swarm
    if ((Load16(data + 364) & kIsCounted) != 0)
    {
        const uint32_t count = TlsSlot(ctx, tls::kSpawnerGlobals);
        Store16(count, Load16(count) + 1);
    }
    Store16(swarm + 20, Load16(swarm + 20) + 1);
    return 1;
})

// Whether an actor goes on turning over a vehicle with others: until that isn't needed or can't be done any more.
//   In:  r4 the behavior's state {+36 number of what they do together: {+126 how many are there, +128 state, +144 vehicle, +150 how many are
//          needed}}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "vehicle_flip")
H3_REPLACE_INT(825419C0, behavior_vehicle_flip_check, {
    const uint32_t state = ctx.r4.u32;
    constexpr uint32_t kJointBytes = 204, kNeedsAll = 1, kIsOver = 2, kGoOn = uint32_t(-2);
    GuestFrame frame(ctx, base, 32);
    const uint32_t joint = TlsElement(ctx, tls::kJointStates, Load32(state + 36), kJointBytes), vehicle = Load32(joint + 144);
    if (vehicle != kNone && True(Call(ctx, base, object_is_upended, vehicle))
        && (Load8(joint + 128) != kNeedsAll || Short(joint + 126) >= Short(joint + 150)))
        return kGoOn;
    // There is no vehicle, it isn't upside down any more, or there are too few actors: it is over for all of them
    Store8(joint + 128, kIsOver);
    return kNone;
})

// Notes for a squad's order that one of the squad has come across the enemy.
//   In:  r3 actor {+48 squad}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8253B018, squad_order_note_enemy_met, {
    const uint32_t actorId = ctx.r3.u32;
    constexpr uint32_t kSquadBytes = 176, kObjectiveBytes = 10, kTaskBytes = 56, kEnemyWasMet = 0x400, kIsNoted = 0x600;
    GuestFrame frame(ctx, base, 16);
    // Only when it is 1 or 2 (what the numbers say isn't known)
    const uint32_t relation = Signed16(Call(ctx, base, actor_get_squad_leader_relation, actorId));
    if (relation != 1 && relation != 2)
        return ctx.r3.u32;
    // From the squad {+96 objective, +98 which of its tasks} to the objective {+2 its first task}, and to the task {+10 flags}
    const uint32_t squad = TlsElement(ctx, tls::kSquads, Load32(Actor(ctx, actorId) + 48), kSquadBytes);
    const uint32_t objective = TlsElement(ctx, tls::kObjectives, Load16(squad + 96), kObjectiveBytes);
    const uint32_t task = TlsSlot(ctx, tls::kTaskRecords) + Signed16(Load16(objective + 2) + Load16(squad + 98)) * kTaskBytes;
    // Unless this or the flag before it is set already
    if ((Load16(task + 10) & kIsNoted) == 0)
        Store16(task + 10, Load16(task + 10) | kEnemyWasMet);
    return ctx.r3.u32;
})
