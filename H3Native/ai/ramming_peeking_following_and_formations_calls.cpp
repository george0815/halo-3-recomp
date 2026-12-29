// Functions for actors that ram with a vehicle, look out of cover, wait hidden, cower, flee, follow, and walk in a formation.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_wishes.h"
#include "ai/what_actors_know.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/motor_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209E680, structure_bsp_get_pathfinding_data);
H3_GAME_FUNCTION(820AE678, vector2d_normalize);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B0178, objective_task_reference_valid);
H3_GAME_FUNCTION(820B19D8, object_get_ai_place);
H3_GAME_FUNCTION(820B33D8, actor_update_own_location);
H3_GAME_FUNCTION(820B36B8, pathfinding_sector_reference_valid);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820C82C0, actor_slot_iterator_next);
H3_GAME_FUNCTION(820C8F30, actor_get_retreat_properties);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(820CC3B8, shared_buffer_take);
H3_GAME_FUNCTION(820D4F60, ai_reference_search_begin);
H3_GAME_FUNCTION(820D5040, squad_actors_iterator_next);
H3_GAME_FUNCTION(8211AB20, squad_actor_iterator_new);
H3_GAME_FUNCTION(8211AB80, squad_actor_iterator_next);
H3_GAME_FUNCTION(8211AC08, actor_choose_position_or_keep);
H3_GAME_FUNCTION(8211E740, actor_set_firing_position);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(824FCD58, command_script_ask_orders);
H3_GAME_FUNCTION(824FD380, cs_point_reference_valid);
H3_GAME_FUNCTION(82504C30, actor_set_flag_2616_bit_11);
H3_GAME_FUNCTION(8250C960, shared_buffer_release);
H3_GAME_FUNCTION(8250CE58, reference_frame_vector_to_local);
H3_GAME_FUNCTION(825109F8, task_set_done);
H3_GAME_FUNCTION(82515F70, actor_stay_here);
H3_GAME_FUNCTION(82535570, formation_get_place);
H3_GAME_FUNCTION(82535688, formation_get_direction);
H3_GAME_FUNCTION(82535808, joint_get_member_behavior);
H3_GAME_FUNCTION(82536310, formation_place_is_open);
H3_GAME_FUNCTION(8254F8B0, actor_tell_unit_alertness);
H3_GAME_FUNCTION(82558DB0, joint_invite_actor);
H3_GAME_FUNCTION(82558F60, joint_state_new);
H3_GAME_FUNCTION(82559018, joint_state_try_to_join);
H3_GAME_FUNCTION(825592F0, ai_order_member_done);
H3_GAME_FUNCTION(8255A1B8, actor_set_conversation_target);
H3_GAME_FUNCTION(825637A0, actor_prop_refs_clear_state_3);
H3_GAME_FUNCTION(82564E60, actor_say);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    namespace behaviors = h3::native::behaviors;
    namespace motor_states = h3::native::motor_states;
    using namespace h3::native::objects::call_helpers;
    using h3::native::ai::knowledge::Ticks;
    using h3::native::ai::wishes::LookAt;
    using h3::native::ai::wishes::LookAtVector;
    namespace wishes = h3::native::ai::wishes;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kRamLookAhead = 0x82022BC4;  // 3.5: how far ahead it looks for a way
    constexpr uint32_t kUsualRamTime = 0x82022C0C;  // 2.5: how many seconds it rams if its tag doesn't say it
    constexpr uint32_t kFartherBy = 0x82022DBC;  // 0.1: how much farther somebody else must be
    constexpr uint32_t kPostureKinds = 0x820239E8;  // the kind of each way to hold a weapon, 20 bytes each
    constexpr uint32_t kPeekTime = 0x820242D8;  // 2.0: how many seconds it looks out at least
    constexpr uint32_t kAlmostNo = 0x8202490C;  // 0.0001: a very small number
    constexpr uint32_t kRamThrottle = 0x82032900;  // 20.0: how much it steers forward
    constexpr uint32_t kFormationRadius = 0x8203385C;  // 0.2: how near is near enough
    constexpr uint32_t kForward2D = 0x8203AACC;  // the usual direction in the plane
    constexpr uint32_t kNothing = 0x8272D274;  // the handle of nothing
    constexpr uint32_t kPeekStopRecord = 0x8272D67C;  // the same for when it stops
    constexpr uint32_t kPeekEndRecord = 0x8272D688;  // where the time of the last look is kept

    // In an actor: whom it fights just now (what it knows about them), where it is, and in which direction it looks
    constexpr uint32_t kEnemyKnown = 1196, kPlace = 856, kForward = 940;
    constexpr uint32_t kFormationNumber = 48;  // in the state of the behavior: which place of the formation it has

    // What several actors do together: 204 bytes {.., +4 the members: ten, 12 bytes each {actor, which part they have, ..}, .., +126 how many, ..}
    uint32_t Joint(const PPCContext& ctx, uint32_t joint) { return TlsElement(ctx, tls::kJointStates, joint, 204); }
    uint32_t Squad(const PPCContext& ctx, uint32_t squad) { return TlsElement(ctx, tls::kSquads, squad, 176); }

    // The state of the behavior that an actor has now, or 0. Its behaviors are inside of each other, 8 deep at most: +644 how deep it is
    uint32_t StateOf(uint32_t actor)
    {
        const int32_t depth = Short(actor + 644);
        return depth >= 0 && depth < 8 ? actor + uint32_t(Short(actor + (uint32_t(depth) + 314) * 2)) + 116 : 0;
    }
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825379AC, do_nothing_79ac, {
    return ctx.r3.u32;
})

// Begins to ram: works out the direction to the enemy, a little ahead of it, and how long it drives.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +40 the direction, .., +56 time to stand}
//   Out: r3 = 1 if there is an enemy that can be seen
H3_REPLACE_INT(8252F450, behavior_vehicle_ram_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kTime = 36, kWay = 40, kStandsFor = 56;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 825) != 0)
        return 0;
    const uint32_t knownHandle = Load32(actor + kEnemyKnown);
    if (knownHandle == kNone)
        return 0;
    // It must see the enemy, or at least have a good idea where they are
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
    if (int8_t(Load8(known + 28)) < 1 || int8_t(Load8(known + 28)) > 2)
        return 0;
    // Where will the enemy be in half a second? {.., +4 the place, .., +28 the speed}
    const uint32_t seen = Call(ctx, base, prop_reference_position, known), way = state + kWay;
    const double half = Real(kHalf), nothing = Real(kZero);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(way + i, Single(Single(Real(seen + 28 + i) * half + Real(seen + 4 + i)) - Real(actor + kPlace + i)));
    // If that is behind the vehicle, take the way to where the enemy is now
    if (Single(Real(way) * Real(actor + kForward) + Single(Real(actor + kForward + 8) * Real(way + 8)
            + Single(Real(actor + kForward + 4) * Real(way + 4)))) < nothing)
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(seen + 4 + i) - Real(actor + kPlace + i)));
    // Only over the ground, and with a length of 1
    StoreFloat(way + 8, nothing);
    Call(ctx, base, vector3d_normalize, way);
    if (!(ctx.f1.f64 > nothing))
        return 0;
    // The tag of the actor says for each vehicle how long it rams
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorHandle, Load32(Data(ctx, Load32(actor + 904))));
    uint32_t time = properties != 0 ? Ticks(ctx, Real(properties + 164)) : 0;
    if (int16_t(time) <= 0)
        time = Ticks(ctx, Real(kUsualRamTime));
    Store16(state + kTime, time);
    Store16(state + kStandsFor, kNone);
    return 1;
})

// Tells whether an actor still rams. Afterwards it stands for a while.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +56 time to stand}
//   Out: r3 = -2 if it goes on, -1 if not
H3_REPLACE_INT(8252F690, behavior_vehicle_ram_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kTime = 36, kStandsFor = 56;
    const uint32_t standsFor = SignedShort(state + kStandsFor);
    if (standsFor != kNone)
    {
        // It stands already
        const uint32_t left = standsFor - 1;
        Store16(state + kStandsFor, left);
        return int16_t(left) <= 0 ? behaviors::kIsOver : behaviors::kGoOn;
    }
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load32(actor + kEnemyKnown) != kNone && Short(state + kTime) > 0)
        return behaviors::kGoOn;
    // The time is over or the enemy is gone: now it can't move for a while. Its tag says how long for each vehicle, or else two seconds
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actorHandle, Load32(Data(ctx, Load32(actor + 904))));
    const uint32_t ticks = properties != 0 ? Ticks(ctx, Real(properties + 168)) : SignedShort(TlsSlot(ctx, kGameTime) + 4) * 2;
    Store16(state + kStandsFor, ticks);
    return (ticks & 0xFFFF) == 0 ? behaviors::kIsOver : behaviors::kGoOn;
})

// Looks whether something is in the way of a ramming vehicle; then it stops.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left}
//   Out: r3 = 1
H3_REPLACE_INT(8252F7A8, behavior_vehicle_ram_decide, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    constexpr uint32_t kTime = 36, kIsWall = 0x80, kIsLedge = 0x100, kSideSize = 16;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 825) != 0)
        return 1;
    Call(ctx, base, actor_update_own_location, actorHandle);
    if (!True(Call(ctx, base, pathfinding_sector_reference_valid, actor + 936)))
        return 1;
    Call(ctx, base, actor_get_destination_radius, actorHandle);
    const double ownRadius = ctx.f1.f64;
    // Look a bit ahead, over the ground on which the AI can go. The answer: {(byte) 1 if something is in the way, .., +16 (2 bytes) in which
    // part of the level, +20 which side of a piece of ground, +24 how far away}
    const uint32_t way = frame.Address(0), answer = frame.Address(16);
    Call(ctx, base, reference_frame_vector_to_local, uint32_t(Load16(actor + 932)), actor + kForward, way);
    ctx.f1.f64 = Real(kRamLookAhead);
    Call(ctx, base, ai_sector_path_test, actor + 920, Load32(actor + 936), Load32(kUsualPathSettings), way, 0u, 0u, answer);
    if (Load8(answer) == 0)
        return 1;
    const uint32_t side = Load32(answer + 20);
    if (side == kNone || side == 0xFFFF)
        return 1;
    // It stops at once at a ledge, so that it doesn't fall down, and at a wall when it is there
    const uint32_t ground = Call(ctx, base, structure_bsp_get_pathfinding_data, uint32_t(Load16(answer + 16)));
    const uint32_t bits = SignedShort(Load32(ground + 16) + side * kSideSize + 4);
    if ((bits & kIsLedge) != 0 || ((bits & kIsWall) != 0 && Real(answer + 24) < ownRadius))
        Store16(state + kTime, 0);
    return 1;
})

// What an actor does each moment while it rams: full speed in the direction, or it stands and looks ahead.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 time left, .., +40 the direction, .., +56 time to stand}
//   Out: r3 = nothing of use
H3_REPLACE_INT(8252F8E8, behavior_vehicle_ram_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kTime = 36, kWay = 40, kStandsFor = 56;
    if (Load16(state + kStandsFor) != 0xFFFF)
    {
        // Its time is over: it stands and looks ahead
        const uint32_t actor = Actor(ctx, actorHandle), last = Call(ctx, base, actor_stay_here, actorHandle);
        LookAtVector(actor, wishes::kAimsAndTurns, wishes::kDirection, actor + kForward);
        return last;
    }
    // It wants to move there {1 = it wants to move, .., +8 where to}
    const uint32_t actor = Actor(ctx, actorHandle);
    Store8(actor + 1568, 1);
    const double throttle = Real(kRamThrottle);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(actor + 1576 + i, Single(Real(state + kWay + i) * throttle));
    Store16(state + kTime, Load16(state + kTime) - 1u);
    Call(ctx, base, actor_set_flag_2616_bit_11, actorHandle, 1u);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kWayAhead);
    return actorHandle;
})

// Begins to look out of cover, for a random time.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 bits, +38 time left}
//   Out: r3 = 1
H3_REPLACE_INT(825305B8, behavior_cover_peek_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBits = 36, kTime = 38, kWasHit = 0x40;
    // Two to four seconds
    const double random = double(NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16);
    Store16(state + kBits, Load16(state + kBits) & ~kWasHit);
    Store16(state + kTime, Ticks(ctx, Single(Single(Single(random) * Real(kPerRandomStep) + Real(kOne)) * Real(kPeekTime))));
    // The lowest two bits: how it stands behind its cover. 0 it looks out
    const uint32_t actor = Actor(ctx, actorHandle);
    Store16(actor + 842, kNone);
    Store8(actor + 835, Load8(actor + 835) & ~3u);
    return 1;
})

// Tells whether an actor still looks out of its cover. If it is hit, it pulls its head back.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 bits, +38 time left, +40}
//        r5 nextState: the state for the behavior that follows
//   Out: r3 = -2 if it goes on, 67 for back into cover, -1 to end
H3_REPLACE_INT(825306B0, behavior_cover_peek_check, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, nextState = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kBits = 36, kTime = 38, kPause = 40, kWasHit = 0x40, kStateSize = 60;
    constexpr uint32_t kLeanBack = 24;  // an action of its body, see types/motor_names.h
    const uint32_t actor = Actor(ctx, actorHandle), unit = Load32(actor + 20), data = Data(ctx, unit);
    if (Load32(data + SignedShort(data + 358)) != motor_states::kBunker)
        return behaviors::kCover;
    // It gets hurt (the damage of the last time to its body and its shield), and isn't on fire or the like
    if (Single(Real(actor + 1016) + Real(actor + 1012)) > Real(kZero) && !True(Call(ctx, base, unit_has_active_stimulus, unit)))
    {
        // Next time it looks out for 2 to 4 seconds longer, and in half a second at the earliest
        const uint32_t more = (NextRandom(TlsSlot(ctx, tls::kRandomState)) >> 16) * 3 >> 16;
        const uint32_t timeLeft = Load16(state + kTime);
        Store16(state + kBits, Load16(state + kBits) & ~8u);
        Store16(state + kTime, Ticks(ctx, ToReal(more + 2)) + timeLeft);
        Store16(state + kPause, Ticks(ctx, Real(kHalf)));
        if (Load32(actor + kEnemyKnown) != kNone)
            Call(ctx, base, actor_prop_refs_clear_state_3, actorHandle);
        if (!True(Call(ctx, base, unit_begin_plain_task, Load32(actor + 20), kLeanBack)))
            return behaviors::kIsOver;
        // The behavior that follows goes on with the same numbers
        Store32(Load32(kPeekEndRecord) + 8, Load32(kBehaviorRound));
        Call(ctx, base, memory_copy, nextState, state, kStateSize);
        Store16(state + kBits, Load16(state + kBits) | kWasHit);
        return behaviors::kCover;
    }
    if (Load16(state + kTime) != 0)
        return behaviors::kGoOn;
    // The time is over: stop looking
    Call(ctx, base, actor_tell_unit_alertness, actorHandle);
    Store32(Load32(kPeekStopRecord) + 8, Load32(kBehaviorRound));
    return behaviors::kIsOver;
})

// Ends looking out of cover.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 bits}
//   Out: r3 = nothing of use
H3_REPLACE_INT(825308E0, behavior_cover_peek_end, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kBits = 36, kWasHit = 0x40;
    // The lowest two bits: how it stands behind its cover. 1 it hides again
    const uint32_t actor = Actor(ctx, actorHandle);
    Store16(actor + 842, kNone);
    Store8(actor + 835, (Load8(actor + 835) & ~3u) | 1);
    if ((Load16(state + kBits) & kWasHit) != 0)
        return actorHandle;
    const uint32_t last = Call(ctx, base, actor_tell_unit_alertness, actorHandle);
    // If it was talking to somebody, it is free now. Not if a script asks for it or if it wants to get into a vehicle
    const uint32_t actorNow = Actor(ctx, actorHandle);
    if (Load8(actorNow + 34) != 0 || Load32(actorNow + 1452) == kNone || Load32(actorNow + 1360) != kNone)
        return last;
    return Call(ctx, base, actor_set_conversation_target, actorHandle, kNone);
})

// Lets an actor look out of its cover.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1 if it does
H3_REPLACE_INT(82530998, behavior_cover_peek_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    enum Cover : uint32_t { kNoCover = 0, kLooksOut = 1, kHides = 2 };
    constexpr uint32_t kLeanOut = 25;  // an action of its body, see types/motor_names.h
    const uint32_t posture = Call(ctx, base, actor_get_posture, actorHandle);
    if (posture == 0)
        return 0;
    // The table of postures says it for each: at a corner on the left or right, or at a low wall
    const uint32_t cover = Load32(kPostureKinds + posture * 20);
    if (cover == kLooksOut)
        return 1;
    return cover == kHides ? Call(ctx, base, unit_begin_plain_task, Load32(Actor(ctx, actorHandle) + 20), kLeanOut) : 0;
})

// What an actor does each moment while it looks out of cover: it looks to its enemy.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +38 time left}
H3_REPLACE_INT(82530A50, behavior_cover_peek_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    if (const int32_t timeLeft = Short(state + 38); timeLeft > 0)
        Store16(state + 38, uint32_t(timeLeft - 1));
    // Shoot at the enemy
    const uint32_t actor = Actor(ctx, actorHandle);
    Store8(actor + 1636, 1);
    LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    Store8(actor + 1627, 1);
    return ctx.r3.u32;
})

// Begins to hide with a vehicle.
//   In:  r4 state: the behavior's state: {.., +36, +38}
//   Out: r3 = 1
H3_REPLACE_INT(82531780, behavior_vehicle_cover_begin, {
    const uint32_t state = ctx.r4.u32;
    Store8(state + 36, 0);
    Store16(state + 38, 0);
    return 1;
})

// An actor hides and waits if its enemy is near.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 96 (ambush) if so, otherwise -1
H3_REPLACE_INT(82531E10, impulse_proximity_ambush, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t knownHandle = Load32(Actor(ctx, actorHandle) + kEnemyKnown);
    if (knownHandle == kNone)
        return kNone;
    // The upper half of this byte: how well it can see the enemy
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60);
    if ((int8_t(Load8(known + 30)) >> 4) < 2)
        return kNone;
    // The actor's tag says how near the enemy must be
    const uint32_t properties = Call(ctx, base, actor_get_retreat_properties, actorHandle);
    return properties != 0 && !(Real(known + 52) > Real(properties + 36)) ? behaviors::kAmbush : kNone;
})

// Tells whether actors who wait hidden together still wait, or attack now.
//   In:  r4 state: the behavior's state: {.., +36 what they do together, .., +44 1 = the actor began it}
//   Out: r3 = -2 if it goes on, 96 to attack, -1 to end
H3_REPLACE_INT(82531F78, behavior_coordinated_ambush_check, {
    const uint32_t state = ctx.r4.u32;
    // {.., +126 how many take part, +128 (byte) 1 when all have been asked, .., +144 (byte) attack now, +145 (byte) it is over, ..}
    const uint32_t joint = Joint(ctx, Load32(state + 36));
    if (Load8(state + 44) == 0)
    {
        // The one who has begun it decides for the others
        if (Load8(joint + 144) != 0)
            return behaviors::kAmbush;
        return Load8(joint + 145) == 0 ? behaviors::kGoOn : behaviors::kIsOver;
    }
    if (Load8(joint + 128) != 1)
        return behaviors::kGoOn;
    // Nobody else came
    if (Short(joint + 126) < 2)
        return behaviors::kIsOver;
    Store8(joint + 144, 1);
    return behaviors::kAmbush;
})

// An actor joins others who wait hidden, or begins with it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state
//   Out: r3 = the handle of what they do together, or -1
// (name unconfirmed)
H3_REPLACE_INT(82532000, behavior_coordinated_ambush_join, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // The search goes through all that others do together and offer to this actor: {the actor, which one, +6 the behavior, +8 (byte) ..}
    const uint32_t search = frame.Address(0);
    Store16(search + 6, behaviors::kCoordinatedAmbush);
    Store32(search, actorHandle);
    Store16(search + 4, kNone);
    Store8(search + 8, 0);
    for (uint32_t offer = Call(ctx, base, actor_slot_iterator_next, search); offer != 0; offer = Call(ctx, base, actor_slot_iterator_next, search))
        if (const uint32_t joint = Call(ctx, base, joint_state_try_to_join, actorHandle, offer, state); joint != kNone)
            return joint;
    // Nobody waits: begin with it
    return Call(ctx, base, joint_state_new, actorHandle, behaviors::kCoordinatedAmbush, state);
})

// An actor asks all others of its group to join what it does.
//   In:  r3 actorHandle: the actor
//        r4 joint: what they do together
//   Out: r3 = how many said yes
// (name unconfirmed)
H3_REPLACE_INT(82532098, behavior_coordinated_ambush_ask_group, {
    const uint32_t actorHandle = ctx.r3.u32, joint = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t actor = Actor(ctx, actorHandle), group = Load32(actor + 108);
    if (group == kNone)
        return 0;
    const double one = Real(kOne);
    uint32_t count = 0;
    // The group (264 bytes) knows its first actor, and each actor the next one
    for (uint32_t member = Load32(TlsElement(ctx, kActorSquads, group, 264) + 32), next = 0; member != kNone; member = next)
    {
        const uint32_t other = Actor(ctx, member);
        next = Load32(other + 112);
        if (actor == other)
            continue;
        // Everybody fits equally well
        ctx.f1.f64 = one;
        if (True(Call(ctx, base, joint_invite_actor, actorHandle, member, joint)))
            count = Signed16(count + 1);
    }
    return count;
})

// Begins to cower in fear: chooses by chance how long it does so at least, and when it stops in any case.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 ticks for the first, +38 for the second, +40, +42}
//   Out: r3 = 1 if its tag says how
H3_REPLACE_INT(825321C8, behavior_cower_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t properties = Call(ctx, base, actor_get_retreat_properties, actorHandle);
    if (properties == 0)
        return 0;
    // Something between two numbers of the tag
    const auto Between = [&](double random, uint32_t from) {
        const double least = Real(from), most = Real(from + 4);
        return Single(random * Single(most - least) + least);
    };
    // Two of the game's own random numbers, which are the same each time a film is played
    const double first = NextRandomUnit(TlsSlot(ctx, tls::kRandomState)), second = NextRandomUnit(TlsSlot(ctx, tls::kRandomState));
    Store16(state + 36, Ticks(ctx, Between(first, properties + 20)));
    Store16(state + 40, 0);
    Store8(state + 42, 0);
    Store16(state + 38, Ticks(ctx, Between(second, properties + 28)));
    return 1;
})

// An actor doesn't cower any more.
//   In:  r4 state: the behavior's state: {.., +42}
// (name unconfirmed)
H3_REPLACE_INT(825327D8, behavior_cower_leave, {
    const uint32_t state = ctx.r4.u32;
    Store8(state + 42, 0);
    return ctx.r3.u32;
})

// Begins to attack together: the task of the squad isn't done yet.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(82532E58, behavior_engage_sync_begin, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t squadHandle = Load32(Actor(ctx, actorHandle) + 48);
    if (squadHandle == kNone)
        return 1;
    // {.., +96 the objective, +98 its task, ..}
    const uint32_t squad = Squad(ctx, squadHandle);
    if (True(Call(ctx, base, objective_task_reference_valid, squad)))
        Call(ctx, base, task_set_done, uint32_t(Load16(squad + 96)), uint32_t(Load16(squad + 98)), 0u);
    return 1;
})

// Begins to flee, and says so.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +36 a place, +40 from whom, +44, +46, +48, +50, .., +55 1 = it was set up}
//   Out: r3 = 1 if there is somebody to flee from
H3_REPLACE_INT(82534168, behavior_flee_begin, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kPlaceToGo = 36, kFrom = 40, kIsSetUp = 55, kSaysItFlees = 40;  // no character has a line for that
    const uint32_t actor = Actor(ctx, actorHandle), knownHandle = Load32(actor + 1204);
    Store8(actor + 1445, 0);
    // Somebody must be there from whom it can flee
    if (knownHandle == kNone && Load32(state + kFrom) == kNone)
        return 0;
    const uint32_t isSetUp = Load8(state + kIsSetUp);
    Store32(state + kPlaceToGo, Load32(kNothing));
    if (isSetUp == 0)
    {
        // Flee from the one whom it fears most: {.., +12 what all know about them {.., +36 the object}}
        const uint32_t target = Load32(TlsElement(ctx, kProps, Load32(actor + 1204), 60) + 12);
        const uint32_t enemy = Load32(TlsElement(ctx, kTargets, target, 196) + 36);
        Store16(state + 48, 0);
        Store8(state + kIsSetUp, 1);
        Store32(state + kFrom, enemy);
    }
    Store16(state + 44, 0);
    Store16(state + 46, 0);
    Store8(state + 50, 0);
    Call(ctx, base, actor_say, actorHandle, kSaysItFlees, kNone);
    return 1;
})

// Tells whether an actor still follows somebody, as its task says.
//   In:  r3 actorHandle: the actor
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(825350D0, behavior_follow_check, {
    const uint32_t actorHandle = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kIsThere = 2, kTaskSize = 204, kFollows = 8, kWhom = 132;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load16(actor + 1828) == kIsThere)
        return behaviors::kIsOver;
    // Only squads get tasks
    const uint32_t squadHandle = Load32(actor + 48);
    if (squadHandle == kNone)
        return behaviors::kIsOver;
    const uint32_t squad = Squad(ctx, squadHandle);
    if (!True(Call(ctx, base, objective_task_reference_valid, squad)))
        return behaviors::kIsOver;
    // The task says whether its squad follows somebody, such as a player: 0 no
    const uint32_t tasks = Load32(Load32(Load32(kScenario) + 1824) + SignedShort(squad + 96) * 20 + 12);
    const uint32_t follows = Load16(tasks + SignedShort(squad + 98) * kTaskSize + kFollows);
    return follows != 0 && Load32(squad + kWhom) != kNone ? behaviors::kGoOn : behaviors::kIsOver;
})

// Chooses a place for an actor near the one that it follows.
//   In:  r3 actorHandle: the actor
//   Out: r3 = 1
H3_REPLACE_INT(825351A8, behavior_follow_decide, {
    const uint32_t actorHandle = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 6000);
    constexpr uint32_t kWhom = 132, kNoRoom = 255, kChoiceSize = 5924, kForFollowing = 5;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load8(actor + 60) == 0)
        return 1;
    const uint32_t squadHandle = Load32(actor + 48);
    if (squadHandle == kNone)
        return 1;
    const uint32_t squad = Squad(ctx, squadHandle), leader = Load32(squad + kWhom);
    if (leader == kNone)
        return 1;
    const uint32_t leaderData = Data(ctx, leader), memory = Call(ctx, base, shared_buffer_take);
    const uint32_t isNew = frame.Address(0), more = frame.Address(4), memoryAt = frame.Address(8), choice = frame.Address(16);
    Store32(memoryAt, memory);
    // What to look for: {(2 bytes) why, .., +32 near somebody: 1, +36 their place, +48 the same as the AI counts it, +64 on which ground, +68 in
    // which room, .., +1900 1 = they move, +1904 in which direction, ..}
    Call(ctx, base, memory_fill, choice, 0u, kChoiceSize);
    Store16(choice, kForFollowing);
    Store8(choice + 32, 1);
    Call(ctx, base, object_get_origin, Load32(squad + kWhom), choice + 36);
    Store16(choice + 66, kNone);
    Store16(choice + 64, kNone);
    uint32_t roomAt = leaderData + 28;
    if (Load8(leaderData + 28) == kNoRoom)
    {
        // It is nowhere in the level
        Store16(isNew, kNone);
        roomAt = isNew;
    }
    const uint32_t room = Load16(roomAt);
    Store8(choice + 17, 1);
    Store8(choice + 92, 1);
    Store8(choice + 1900, 1);
    Store16(choice + 68, room);
    Call(ctx, base, object_get_velocities, Load32(squad + kWhom), choice + 1904, 0u);
    Call(ctx, base, vector3d_normalize, choice + 1904);
    // An actor knows itself on which ground it stands
    if (const uint32_t leaderActor = Load32(leaderData + 364); leaderActor == kNone)
    {
        Call(ctx, base, object_get_ai_place, Load32(squad + kWhom), choice + 64, choice + 48);
    }
    else
    {
        Call(ctx, base, actor_update_own_location, leaderActor);
        const uint32_t other = Actor(ctx, leaderActor);
        Store32(choice + 64, Load32(other + 936));
        Copy(choice + 48, other + 920, 16);
    }
    // Go there, if there is a good place
    const uint32_t place = Call(ctx, base, actor_choose_position_or_keep, actorHandle, choice, 0u, more, memory, isNew);
    if (place != Load32(kNothing))
        Call(ctx, base, actor_set_firing_position, actorHandle, place, 0u, Load32(more), Load8(isNew) == 0 ? 0 : memory, 1u);
    Call(ctx, base, shared_buffer_release, memoryAt);
    return 1;
})

// What an actor does each moment while it follows somebody: it looks where it goes, or to its enemy.
//   In:  r3 actorHandle: the actor
H3_REPLACE_INT(82535398, behavior_follow_act, {
    const uint32_t actorHandle = ctx.r3.u32;
    constexpr uint32_t kInVehicleAsGuest = 4, kFights = 7;
    const uint32_t actor = Actor(ctx, actorHandle);
    if (Load16(actor + 908) == kInVehicleAsGuest)
        return ctx.r3.u32;
    const bool fights = Short(actor + 770) >= int32_t(kFights);
    // It shoots only in a fight
    if (fights)
        Store8(actor + 1636, 1);
    LookAt(actor, fights ? wishes::kAimsAndTurns : wishes::kAims, wishes::kEnemy);
    return ctx.r3.u32;
})

// Tells whether an actor still walks in a formation: as long as there is somebody in front.
//   In:  r4 state: the behavior's state: {.., +36 what they do together}
//   Out: r3 = -2 if so, otherwise -1
H3_REPLACE_INT(82535400, behavior_formation_check, {
    const uint32_t state = ctx.r4.u32;
    if (Load32(TlsElement(ctx, tls::kJointStates, Load32(state + 36), 204) + 4) != kNone)
        return behaviors::kGoOn;
    return behaviors::kIsOver;
})

// An actor joins a formation, or begins one and leads it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +48 its place in the formation, +50 which formation, +52 for whom, +56 1 = a script asks
//          for it, +60, +64 two points}
//   Out: r3 = the handle of what they do together, or -1
// (name unconfirmed)
H3_REPLACE_INT(82535438, behavior_formation_join, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kKind = 50, kForWhom = 52, kByScript = 56, kLine = 5;
    // The search goes through all that others do together and offer to this actor: {the actor, which one, +6 the behavior, +8 (byte) ..}
    const uint32_t search = frame.Address(0);
    Store32(search, actorHandle);
    Store8(search + 8, 0);
    Store16(search + 6, behaviors::kFormation);
    Store16(search + 4, kNone);
    for (uint32_t offer = Call(ctx, base, actor_slot_iterator_next, search); offer != 0; offer = Call(ctx, base, actor_slot_iterator_next, search))
        if (const uint32_t joint = Call(ctx, base, joint_state_try_to_join, actorHandle, offer, state); joint != kNone)
        {
            // Its place in the formation is chosen later
            Store16(state + kFormationNumber, kNone);
            return joint;
        }
    const uint32_t joint = Call(ctx, base, joint_state_new, actorHandle, behaviors::kFormation, state);
    if (joint == kNone)
        return kNone;
    // A formation with only this actor so far, which leads it: {.., +144 (byte) it moves, +146 which kind, +148 and +152 the points of a script}
    const uint32_t entry = Joint(ctx, joint);
    Store16(state + kFormationNumber, 0);
    if (Load8(state + kByScript) == 0)
    {
        Store32(state + kForWhom, kNone);
        Store32(entry + 148, kNone);
        Store16(entry + 146, kLine);
    }
    else
    {
        Store16(entry + 146, Load16(state + kKind));
        Store32(entry + 148, Load32(state + 60));
        Store32(entry + 152, Load32(state + 64));
    }
    Store8(entry + 144, 0);
    return joint;
})

// Gives the direction of a formation: from one point of a script to the other one, or where its leader looks.
//   In:  r3 joint: the formation: {.., +4 the leader, .., +148, +152 two points}
//        r4 directionAt: where to put it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82535688, formation_get_direction, {
    const uint32_t joint = ctx.r3.u32, directionAt = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kSetSize = 52, kPointSize = 60;
    uint32_t isValid = Call(ctx, base, cs_point_reference_valid, Load32(joint + 148));
    if (True(isValid))
        isValid = Call(ctx, base, cs_point_reference_valid, Load32(joint + 152));
    if (True(isValid))
    {
        // From the first point of the script to the second. The upper half of the number of a point says in which set it is
        const uint32_t to = Load32(joint + 152), from = Load32(joint + 148), sets = Load32(Load32(Load32(kScenario) + 1064) + 4);
        const auto PointAt = [&](uint32_t point) { return Load32(sets + (point >> 16) * kSetSize + 36) + (point & 0xFFFF) * kPointSize; };
        const uint32_t toAt = PointAt(to), fromAt = PointAt(from);
        StoreFloat(directionAt, Single(Real(toAt + 32) - Real(fromAt + 32)));
        StoreFloat(directionAt + 4, Single(Real(toAt + 36) - Real(fromAt + 36)));
        Call(ctx, base, vector2d_normalize, directionAt);
        // Both at the same place
        if (ctx.f1.f64 == Real(kZero))
            Store64(directionAt, Load64(kForward2D));
        return directionAt;
    }
    // No points: where the leader looks, without up and down
    const uint32_t leader = Actor(ctx, Load32(joint + 4));
    Copy(directionAt, leader + kForward, 8);
    const double x = Real(directionAt), y = Real(directionAt + 4);
    const double length = Single(std::sqrt(Single(x * x + Single(y * y))));
    if (std::fabs(length) < Real(kAlmostNo))
    {
        Store64(directionAt, Load64(kForward2D));
        return isValid;
    }
    const double factor = Single(Real(kOne) / length);
    StoreFloat(directionAt, Single(x * factor));
    StoreFloat(directionAt + 4, Single(y * factor));
    return isValid;
})

// Gives the state of what a member of a group does.
//   In:  r3 joint: what they do together: {.., +4 the members, 12 bytes each: {actor, state}, .., +126 how many}
//        r4 member: which member
//   Out: r3 = the state, or 0
// (name unconfirmed)
H3_REPLACE_INT(82535808, joint_get_member_behavior, {
    const uint32_t joint = ctx.r3.u32, member = ctx.r4.u32;
    constexpr uint32_t kMembers = 4, kMemberSize = 12, kTakesPart = 3;
    // Is there such a member, and do they take part already?
    if (int16_t(member) < 0 || int16_t(member) >= Short(joint + 126))
        return 0;
    const uint32_t entry = joint + kMembers + Signed16(member) * kMemberSize, actor = Load32(entry);
    if (actor == kNone || Load16(entry + 4) != kTakesPart)
        return 0;
    return StateOf(Actor(ctx, actor));
})

// Chooses the place in a formation for an actor: the nearest one that nobody has who is nearer to it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 1 = it leads, .., +48 its place}
//        r5 joint: the formation
//        r6 center: where the formation is
//        r7 forward: its direction
//        r8 side: the direction to its side
//        r9 placeAt: 0, or where to put where the place is
//   Out: r3 = which place, or 0 for the leader
// (name unconfirmed)
H3_REPLACE_INT(825358B8, formation_choose_place, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, joint = ctx.r5.u32, center = ctx.r6.u32, forward = ctx.r7.u32, side = ctx.r8.u32;
    const uint32_t placeAt = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kMembers = 4, kMemberSize = 12, kMostMembers = 10;
    if (Load8(state + 44) != 0)
        return 0;
    // How far this actor is from each place, and where the places are
    const uint32_t distances = frame.Address(0), places = frame.Address(48);
    const double largest = Real(kLargest);
    const auto GetDistance = [&](uint32_t from, uint32_t place) {
        const double y = Single(Real(from + kPlace + 4) - Real(place + 4)), x = Single(Real(from + kPlace) - Real(place));
        return Single(std::sqrt(Single(y * y + Single(x * x))));
    };
    const auto GetNearest = [&](int32_t count) {
        uint32_t nearest = kNone;
        double least = largest;
        for (int32_t i = 1; i < count; ++i)
            if (const double distance = Real(distances + uint32_t(i) * 4); distance < least)
            {
                nearest = uint32_t(i);
                least = distance;
            }
        return nearest;
    };
    // Place 0 is that of the leader
    const int32_t count = Short(joint + 126);
    const uint32_t kind = Load16(joint + 146);
    for (int32_t i = 1; i < count; ++i)
    {
        const uint32_t place = places + uint32_t(i) * 8;
        const bool isThere = True(Call(ctx, base, formation_get_place, actorHandle, kind, uint32_t(i), center, forward, side, place));
        StoreFloat(distances + uint32_t(i) * 4, isThere ? GetDistance(Actor(ctx, actorHandle), place) : largest);
    }
    uint32_t best = GetNearest(count);
    while (best != kNone)
    {
        // Has somebody got this place already?
        uint32_t member = 0;
        for (; member < kMostMembers; ++member)
            if (const uint32_t other = Call(ctx, base, joint_get_member_behavior, joint, member); other != 0
                && SignedShort(other + kFormationNumber) == best)
                break;
        if (member == kMostMembers)
            break;
        // If they are farther away, this actor takes it, and the other one has to look for a new one
        const uint32_t other = Actor(ctx, Load32(joint + kMembers + member * kMemberSize));
        if (Single(GetDistance(other, places + best * 8) + Real(kFartherBy)) > Real(distances + best * 4))
        {
            Store16(StateOf(other) + kFormationNumber, kNone);
            break;
        }
        // Try the next one
        StoreFloat(distances + best * 4, largest);
        best = GetNearest(Short(joint + 126));
    }
    // Tell the caller where it is
    if (int32_t(best) >= 0 && best < kMostMembers && placeAt != 0)
        Copy(placeAt, places + best * 8, 8);
    Store16(state + kFormationNumber, best);
    return best;
})

// What an actor does each moment while it walks in a formation: it keeps its place, and looks to its side.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +44 1 = it leads, .., +48 its place}
//        r5 joint: the formation: {.., +4 the leader, .., +144 1 = it moves, +146 which formation}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82536450, behavior_formation_act, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32, joint = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kHasLeft = 1836, kWantsToMove = 1720, kFights = 7, kIsThere = 2;
    const uint32_t leaderHandle = Load32(joint + 4);
    if (leaderHandle == kNone)
        return actorHandle;
    // Where the leader looks, and the direction to its left side
    const uint32_t leader = Actor(ctx, leaderHandle);
    const uint32_t forward = frame.Address(0), way = frame.Address(8), side = frame.Address(16), place = frame.Address(32);
    StoreFloat(forward, Real(leader + kForward));
    StoreFloat(forward + 4, Real(leader + kForward + 4));
    Call(ctx, base, vector2d_normalize, forward);
    const uint32_t isMoving = Load8(joint + 144);
    StoreFloat(side, -Real(forward + 4));
    StoreFloat(side + 4, Real(forward));
    const uint32_t actor = Actor(ctx, actorHandle);
    uint32_t last = forward;
    if (isMoving != 0)
    {
        // All but the leader go to their place in the formation while the leader moves
        if (Load8(state + 44) == 0)
        {
            if (Load8(actor + kHasLeft) != 0)
                last = Call(ctx, base, actor_stay_here, actorHandle);
            if ((Load32(leader + kWantsToMove) & 1) != 0)
                last = Call(ctx, base, formation_get_place, actorHandle, uint32_t(Load16(joint + 146)), uint32_t(Load16(state + kFormationNumber)),
                    leader + kPlace, forward, side, place);
            if ((Load32(leader + kWantsToMove) & 1) != 0 && True(last))
            {
                // In which direction is its place?
                StoreFloat(way, Single(Real(place) - Real(actor + kPlace)));
                StoreFloat(way + 4, Single(Real(place + 4) - Real(actor + kPlace + 4)));
                Call(ctx, base, vector2d_normalize, way);
                const double x = Real(way), y = Real(way + 4);
                // Who is too far ahead waits
                if (Single(Real(leader + kForward + 4) * y + Single(Real(leader + kForward) * x)) < Real(kHalf))
                {
                    last = Call(ctx, base, actor_stay_here, actorHandle);
                }
                else
                {
                    // Go there: {1 = it wants to move, .., +8 the direction}
                    Store8(actor + 1568, 1);
                    StoreFloat(actor + 1576, x);
                    StoreFloat(actor + 1580, y);
                    StoreFloat(actor + 1584, Real(kZero));
                    last = way;
                }
            }
        }
        // In a fight they shoot, but only if none of the others is in the way
        if (Short(actor + 770) >= int32_t(kFights))
        {
            const uint32_t number = Load16(state + kFormationNumber);
            if (number != 0xFFFF)
                last = Call(ctx, base, formation_place_is_open, actorHandle, number, uint32_t(Load16(joint + 146)), forward, side);
            Store8(actor + 1636, number != 0xFFFF ? last : 0);
            LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
        }
        Store8(actor + 1629, 1);
        Store8(actor + 1628, 1);
        return last;
    }
    // The formation stands. Whoever is at their place turns to where all of them look
    StoreFloat(actor + 1760, Real(kFormationRadius));
    if (Load16(actor + 1828) == kIsThere)
    {
        const uint32_t direction = side;
        last = Call(ctx, base, formation_get_direction, joint, direction);
        StoreFloat(direction + 8, Real(kZero));
        LookAtVector(actor, wishes::kTurns, wishes::kDirection, direction);
        Store8(actor + 1567, 1);
        return last;
    }
    if (Short(actor + 770) >= int32_t(kFights))
    {
        Store8(actor + 1636, 0);
        LookAt(actor, wishes::kAimsAndTurns, wishes::kEnemy);
    }
    return last;
})

// An actor that leads a formation asks the others of its kind to join: those whom a script names, or its squad.
//   In:  r3 actorHandle: the actor
//        r4 joint: what they do together
//        r5 state: the behavior's state: {.., +52 for whom, or -1}
//   Out: r3 = how many said yes
// (name unconfirmed)
H3_REPLACE_INT(825366B8, behavior_formation_ask_others, {
    const uint32_t actorHandle = ctx.r3.u32, joint = ctx.r4.u32, state = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const double one = Real(kOne);
    uint32_t count = 0;
    // Only those of the same kind (+4), and not the leader itself
    const auto Invite = [&](uint32_t self, uint32_t other, uint32_t handle) {
        if (other == self || Load16(self + 4) != Load16(other + 4))
            return;
        ctx.f1.f64 = one;
        if (True(Call(ctx, base, joint_invite_actor, actorHandle, handle, joint)))
            count = Signed16(count + 1);
    };
    if (const uint32_t ai = Load32(state + 52); ai != kNone)
    {
        // Those whom a script names
        const uint32_t search = frame.Address(16);
        Call(ctx, base, ai_reference_search_begin, ai, search);
        for (uint32_t other = Call(ctx, base, squad_actors_iterator_next, search); other != 0; other = Call(ctx, base, squad_actors_iterator_next,
            search))
            Invite(Actor(ctx, actorHandle), other, Load32(search));
        return count;
    }
    const uint32_t actor = Actor(ctx, actorHandle), squad = Load32(actor + 48);
    if (squad == kNone)
        return 0;
    // Its own squad
    const uint32_t search = frame.Address(0);
    Call(ctx, base, squad_actor_iterator_new, search, squad, 1u);
    for (uint32_t other = Call(ctx, base, squad_actor_iterator_next, search); other != 0; other = Call(ctx, base, squad_actor_iterator_next, search))
        Invite(actor, other, Load32(search + 4));
    return count;
})

// Sets two times of a behavior to 0.
//   In:  r3 state: the behavior's state: {.., +46, +48}
// (name unconfirmed)
H3_REPLACE_INT(82537940, behavior_timers_clear, {
    const uint32_t state = ctx.r3.u32;
    Store16(state + 46, 0);
    Store16(state + 48, 0);
    return ctx.r3.u32;
})

// An actor ends doing what a script says: tells those who do it with it.
//   In:  r3 actorHandle: the actor
//        r4 state: the behavior's state: {.., +41 1 = it goes on elsewhere}
//   Out: r3 = nothing of use
H3_REPLACE_INT(82537968, behavior_obey_end, {
    const uint32_t actorHandle = ctx.r3.u32, state = ctx.r4.u32;
    constexpr uint32_t kActorPlanStepEnd = 0x824FD1B0, kAllRoles = 7;
    if (Load8(state + 41) != 0)
        return actorHandle;
    const uint32_t script = Load32(Actor(ctx, actorHandle) + 2692);
    // All who take part in it have to end their step, too
    if (script == kNone)
        return actorHandle;
    return Call(ctx, base, command_script_ask_orders, actorHandle, kAllRoles, kActorPlanStepEnd, script);
})
