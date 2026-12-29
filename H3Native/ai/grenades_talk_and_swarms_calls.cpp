// Functions for actors that throw grenades or equipment, for who answers whom, and for swarms: how they are made, steered and stopped.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AE150, character_get_movement_properties);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820BBEE0, actor_set_flags_1720_2616);
H3_GAME_FUNCTION(820BEFB0, actor_get_current_grenade_properties);
H3_GAME_FUNCTION(820BF368, unit_get_head_position);
H3_GAME_FUNCTION(820BF508, prop_reference_get_state);
H3_GAME_FUNCTION(820C51D0, ai_point_get_world_position);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E2C88, object_set_body_velocities);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820FAF30, object_tell_groups_nearby);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(82318C60, object_set_velocities);
H3_GAME_FUNCTION(8231B370, object_attach_to_bone);
H3_GAME_FUNCTION(82320120, object_ids_equal);
H3_GAME_FUNCTION(82340750, aim_with_gravity);
H3_GAME_FUNCTION(824F8BD8, actor_arc_is_free);
H3_GAME_FUNCTION(824F8F38, unit_get_controlled);
H3_GAME_FUNCTION(824FF238, actor_create);
H3_GAME_FUNCTION(825006F0, actor_set_active);
H3_GAME_FUNCTION(82502128, actor_was_attacked);
H3_GAME_FUNCTION(82505B80, actor_leads_task_of);
H3_GAME_FUNCTION(8251D400, grenade_plan_arc);
H3_GAME_FUNCTION(82521488, speech_choose_line);
H3_GAME_FUNCTION(82522430, unit_get_importance);
H3_GAME_FUNCTION(82523218, vocalization_timers_allocate);
H3_GAME_FUNCTION(82527898, swarm_spawner_send_creature);
H3_GAME_FUNCTION(82527990, swarm_spawner_set);
H3_GAME_FUNCTION(82527D58, swarm_source_make_place);
H3_GAME_FUNCTION(825280A0, swarm_spawner_push_creature);
H3_GAME_FUNCTION(825281E0, swarm_target_end);
H3_GAME_FUNCTION(82528368, swarm_spawners_allocate);
H3_GAME_FUNCTION(82528440, spawner_globals_allocate);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(82567EC8, actor_find_remembered_obstacle);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::vectors;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kNoName = 0x820009C0;  // an empty name
    constexpr uint32_t kAlmostStill = 0x82000A6C;  // 0.00000001: the square of a speed that counts as standing
    constexpr uint32_t kPerRandomStep = 0x82000B34;  // 0.000015259022: makes a random number of 16 bits a part of 1
    constexpr uint32_t kFasterGrenades = 0x820242D8;  // 2.0: how fast grenades fly on a certain setting of the mission
    constexpr uint32_t kThrowSpeedStep = 0x82035544;  // 0.02: a little more than what is needed
    constexpr uint32_t kThrowSpeed = 0x820397E8;  // 7.0: how fast equipment is thrown at most
    constexpr uint32_t kNoTurn = 0x8203AAC8;  // the matrix that changes nothing
    constexpr uint32_t kForwardX = 0x8203AACC;  // the usual direction forward: its first number
    constexpr uint32_t kUpX = 0x8203AAE4;  // the usual direction up: its first number
}

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(8251E7C8, do_nothing_e7c8, {
    return ctx.r3.u32;
})

// Makes room in the state of the game for the times at which things were said last, and puts the address into the thread's slot 600.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82523218, vocalization_timers_allocate, {
    constexpr uint32_t kGameStateSetVocalizationTimers = 0x8251E388;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSpeechTimers, kGameStateSetVocalizationTimers);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(825232B8, state_allocate_unnamed_232b8, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, vocalization_timers_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 600.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825232D0, slot_600_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kSpeechTimers + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Gives back the piece of the game's state in the thread's slot 252.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82523390, slot_252_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kSpokenLines + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82524E54, do_nothing_4e54, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(82526F58, do_nothing_6f58, {
    return ctx.r3.u32;
})

// Gives back the piece of the game's state in the thread's slot 292.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82528348, slot_292_state_free, {
    const uint32_t handle = ctx.r3.u32;
    Store32(tls::kSwarms + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(handle + 4));
})

// Makes room in the state of the game for what makes swarms (five places), and puts its address into the thread's slot 444.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82528368, swarm_spawners_allocate, {
    constexpr uint32_t kGameStateSetSwarmSpawner = 0x82524598;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSwarmSpawners, kGameStateSetSwarmSpawner);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(82528408, state_allocate_unnamed_28408, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, swarm_spawners_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 444.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(82528420, slot_444_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kSwarmSpawners + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Makes room in the state of the game for the numbers that all makers of swarms share, and puts its address into the thread's slot 640.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82528440, spawner_globals_allocate, {
    constexpr uint32_t kGameStateSetSpawnerGlobals = 0x825245A8;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSpawnerGlobals, kGameStateSetSpawnerGlobals);
})

// Makes room for data in the state of the game, without a kind.
//   In:  r3 handle: where to remember which piece it is
//        r4 size: how many bytes
//        r5 name: its name
// (name unconfirmed)
H3_REPLACE_INT(825284E0, state_allocate_unnamed_284e0, {
    const uint32_t handle = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, spawner_globals_allocate, handle, name, kNoName, size);
})

// Gives back the piece of the game's state in the thread's slot 640.
//   In:  r3 handle: which piece: {.., +4 number}
// (name unconfirmed)
H3_REPLACE_INT(825284F8, slot_640_state_free, {
    const uint32_t handle = ctx.r3.u32;
    const uint32_t value = Load32(handle + 4);
    Store32(tls::kSpawnerGlobals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, value);
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825285EC, do_nothing_85ec, {
    return ctx.r3.u32;
})

// Does nothing.
// (name unconfirmed)
H3_REPLACE_INT(825286C0, do_nothing_86c0, {
    return ctx.r3.u32;
})

// An actor gets into a vehicle: ends the way to it, and tells which kind of steering it needs.
//   In:  r3 actorHandle: the actor
//        r4 the vehicle
//        r5 seat: which seat
//        r6 kindAt: 0, or where to put the kind: 4 for those that some characters steer in their own way, otherwise -1
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82519440, actor_begin_entering_seat, {
    const uint32_t actorHandle = ctx.r3.u32, vehicle = ctx.r4.u32, seat = ctx.r5.u32, kindAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t actor = Actor(ctx, actorHandle);
    // Was it on its way to just this seat? Then it is there: the way (+1372) is over
    if (SignedShort(actor + 1374) == Signed16(seat) && Load32(actor + 1364) == vehicle)
    {
        const uint32_t wayBits = SignedShort(actor + 1372);
        Store16(actor + 1376, 2);
        Store16(actor + 1384, 0);
        Store16(actor + 1372, wayBits & 0xFFFFFFFB);
    }
    if (kindAt != 0)
    {
        // No special steering, as far as we know
        Store32(kindAt, kNone);
    }
    // Only a vehicle (kind 1) has more to tell
    if (Load8(ObjectEntry(ctx, vehicle) + 3) != 1)
        return actorHandle;
    Call(ctx, base, actor_set_flags_1720_2616, actorHandle, 0u);
    if (kindAt == 0)
        return actorHandle;
    // Only one kind of vehicle can be steered in a special way
    const uint32_t physicsType = Call(ctx, base, vehicle_get_physics_type, vehicle);
    if (physicsType != 2)
        return physicsType;
    const uint32_t movementProperties = Call(ctx, base, character_get_movement_properties, Load32(actor + 92));
    if (movementProperties == 0)
        return 0;
    // The one who drives has to be a biped (kind 0) ...
    const uint32_t unit = Load32(actor + 20);
    if (unit == kNone)
        return movementProperties;
    if (Load8(ObjectEntry(ctx, unit) + 3) != 0)
        return movementProperties;
    // ... and its settings have to say that it does
    if ((Load32(movementProperties) & 0x200) == 0)
        return movementProperties;
    Store32(kindAt, 4);
    return movementProperties;
})

// An actor learns about an object, and tells the others near it.
//   In:  r3 actorHandle: the actor
//        r4 the object
//        r5 knownId: what it knows about the object already, or -1 to look for that
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8251BF28, actor_learn_and_tell_about_object, {
    const uint32_t actorHandle = ctx.r3.u32, object = ctx.r4.u32, knownId = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, actor_learn_about_object, actorHandle, object, 1u, kNone, 0u, knownId, 0u, kNone);
    // What the others are told: which object it is, and that it was just found
    Store32(frame.Address(12), object);
    Store16(frame.Address(0), 0);
    Store16(frame.Address(2), 1);
    Store32(frame.Address(4), 3);
    return Call(ctx, base, object_tell_groups_nearby, actorHandle, object, 1u, 0u, frame.Address(0));
})

// Tells whether an actor can throw a grenade at a target: neither too near nor too far, and it knows well enough where the target is.
//   In:  r3 actorHandle: the actor
//        r4 position: where the target is
//        r5 knownHandle: what the actor knows about it, or -1
//        r6 objectAt: where to put the target
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8251D8E8, actor_can_throw_grenade_at, {
    const uint32_t actorHandle = ctx.r3.u32, position = ctx.r4.u32, knownHandle = ctx.r5.u32, objectAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kScriptWantsIt = 0x400000, kHasNoPlace = 1 << 6;
    // {.., +24 the least and +28 the largest distance}
    const uint32_t grenade = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    if (grenade == 0)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    const bool isOrdered = (Load32(actor + 1720) & kScriptWantsIt) != 0;  // then nothing is checked
    if (!isOrdered)
    {
        // How far is it from the actor's head to the target? Not too near and not too far
        const auto Way = [&](uint32_t axis) { return Single(Real(position + axis) - Real(actor + 856 + axis)); };
        const double x = Way(0), y = Way(4), z = Way(8);
        const double distance = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
        if (!(distance > Real(grenade + 24)) || !(distance < Real(grenade + 28)))
            return 0;
    }
    // Only a place, nobody whom the actor knows
    if (knownHandle == kNone)
        return 1;
    const uint32_t known = TlsElement(ctx, kProps, knownHandle, 60), lastState = Call(ctx, base, prop_reference_position, known);
    if (!isOrdered)
    {
        if (Load8(TlsElement(ctx, kTargets, Load32(known + 12), 196) + 43) == 0 || Load8(lastState + 100) != 0)
            return 0;
        // A target that isn't in sight has to be known well enough: certainty 1 or 2 ...
        const int32_t certainty = Byte(known + 28);
        if (certainty < 1)
            return 0;
        if (certainty > 2)
        {
            // ... or, from 3 on, a search for it that still has a place to look at
            const uint32_t handle = Load32(known + 20), tracking = handle != kNone ? TlsElement(ctx, kTrackings, handle, 256) : 0;
            if (tracking == 0 || (Load16(tracking + 116) & kHasNoPlace) != 0)
                return 0;
        }
    }
    // Tell the caller who it is
    Store32(objectAt, Load32(lastState + 68));
    return 1;
})

// Works out how an actor has to throw a grenade to hit a place, and keeps it.
//   In:  r3 actorHandle: the actor
//        r5 the place, 16 bytes
//        r6 knownHandle: what the actor knows about the target
//        r7 the target, or -1
//        r8 options: bit 1 = kept, bit 2 = nobody checks whether the way is free
//   Out: r3 = 1 if it can hit
// (name unconfirmed)
H3_REPLACE_INT(8251DCE8, actor_plan_grenade, {
    const uint32_t actorHandle = ctx.r3.u32, place = ctx.r5.u32, knownHandle = ctx.r6.u32, target = ctx.r7.u32, options = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // Which grenade the actor has.
    GuestFrame frame(ctx, base, 192);
    const uint32_t currentGrenadeProperties = Call(ctx, base, actor_get_current_grenade_properties, actorHandle);
    Call(ctx, base, ai_point_get_world_position, place, frame.Address(80));
    if (currentGrenadeProperties == 0)
        return 0;
    const uint32_t actor = Actor(ctx, actorHandle);
    Store32(frame.Address(48), Load32(actor + 844));
    const uint32_t handZ = Load32(actor + 852);
    Store32(frame.Address(52), Load32(actor + 848));
    Store32(frame.Address(56), handZ);
    // The skulls count only in the campaign. Bit 8 is "Catch": enemies throw faster
    const uint32_t difficultyBits = Load32(TlsSlot(ctx, kGame) + 16) == 1 ? Load32(TlsSlot(ctx, kGame) + 340) : 0;
    double speedFactor = 0;
    if (((difficultyBits >> 3) & 1) == 0)
        speedFactor = Real(kOne);
    else
        speedFactor = Real(kFasterGrenades);
    const double speed = Real(currentGrenadeProperties + 20);
    const uint32_t grenadeKind = Load16(currentGrenadeProperties + 4);
    // Where the plan is to be written: speed, flight time, and so on
    Store32(frame.Address(20), frame.Address(96));
    Store32(frame.Address(28), frame.Address(32));
    Store32(frame.Address(12), frame.Address(36));
    Store32(frame.Address(4), frame.Address(40));
    ctx.f2.f64 = Single(speed * speedFactor);
    // The arc from the hand to the target.
    const uint32_t canHit = Call(ctx, base, grenade_plan_arc, grenadeKind, frame.Address(48), 0u, 0u, frame.Address(80), 0u, 0u,
        frame.Address(64));
    if (!True(canHit))
        return 0;
    // Nobody of the own team stands in its way.
    if ((Signed16(options) & 2) == 0)
    {
        ctx.f1.f64 = Real(frame.Address(36));
        ctx.f2.f64 = Real(frame.Address(32));
        const uint32_t isFree = Call(ctx, base, actor_arc_is_free, actorHandle, frame.Address(48), 0u, frame.Address(96), 0u,
            target, (Load32(actor + 904) != kNone ? 1u : 0u));
        if (!True(isFree))
            return 0;
    }
    const uint32_t directionX = Load32(frame.Address(64));
    const uint32_t directionY = Load32(frame.Address(68));
    const uint32_t directionZ = Load32(frame.Address(72));
    const double throwSpeed = Real(frame.Address(40));
    // Keep the plan in the actor: place, target, direction and speed. It is good for one second
    Store16(actor + 2496, Load16(TlsSlot(ctx, kGameTime) + 4));
    Store32(actor + 2504, Load32(place));
    Store32(actor + 2508, Load32(place + 4));
    Store32(actor + 2512, Load32(place + 8));
    const uint32_t placePart = Load32(place + 12);
    StoreFloat(actor + 2540, throwSpeed);
    Store32(actor + 2520, knownHandle);
    Store32(actor + 2524, target);
    Store32(actor + 2528, directionX);
    Store32(actor + 2532, directionY);
    Store32(actor + 2516, placePart);
    const uint32_t bits = Load32(actor + 1720);
    Store32(actor + 2536, directionZ);
    // Bit 0x200000: the plan is there; bit 0x400000: it is thrown without looking again whether the way is free
    const uint32_t newBits = (Signed16(options) & 1) != 0 ? bits | 0x200000 : bits & 0xFFDFFFFF;
    Store32(actor + 1720, newBits);
    if ((Signed16(options) & 2) == 0)
    {
        Store32(actor + 1720, newBits & 0xFFBFFFFF);
        return 1;
    }
    Store32(actor + 1720, newBits | 0x400000);
    return 1;
})

// Works out how an actor has to throw a piece of equipment: to the place from a script, or for some kinds at its target.
//   In:  r3 actorHandle: the actor
//        r4 equipment: what it throws
//        r5 velocityAt: gets how it flies
//   Out: r3 = 1 if it can
// (name unconfirmed)
H3_REPLACE_INT(8251E0F8, actor_aim_equipment, {
    const uint32_t actorHandle = ctx.r3.u32, equipment = ctx.r4.u32, velocityAt = ctx.r5.u32;
    constexpr uint32_t kIsEquipment = 1 << 3, kHasPlaceFromScript = 1 << 30, kIsThrownAtTarget = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    if (equipment == kNone || (ShiftBit(Load8(ObjectEntry(ctx, equipment) + 3)) & kIsEquipment) == 0)
        return 0;
    // Where to?
    const uint32_t actor = Actor(ctx, actorHandle), place = frame.Address(64), direction = frame.Address(80), start = frame.Address(96);
    if ((Load32(actor + 1720) & kHasPlaceFromScript) != 0)
        Call(ctx, base, ai_point_get_world_position, actor + 2544, place);
    else
    {
        const uint32_t known = Load32(actor + 1196);
        if (known == kNone || (Load16(TagData(Load32(Data(ctx, equipment))) + 438) & kIsThrownAtTarget) == 0)
            return 0;
        // {.., +4 where the target is, as far as the actor knows}
        Copy(place, Call(ctx, base, prop_reference_get_state, known) + 4, 12);
    }
    // The direction from the head to there, seen from above. Only if the actor looks about there: at most 60 degrees off
    StoreFloat(direction, Single(Real(place) - Real(actor + 856)));
    StoreFloat(direction + 4, Single(Real(place + 4) - Real(actor + 860)));
    StoreFloat(direction + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, direction);
    if (!(ctx.f1.f64 > Real(kZero)))
        return 0;
    const double along = Single(Real(actor + 940) * Real(direction)
        + Single(Real(actor + 944) * Real(direction + 4) + Single(Real(actor + 948) * Real(direction + 8))));
    if (!(along > Real(kHalf)))
        return 0;
    uint32_t last = Call(ctx, base, unit_get_head_position, Load32(actor + 20), start);
    // Works out how to throw something with a certain speed so that it comes down at the place. The arguments from the ninth on: the
    // direction, two answers that aren't used here, and three that aren't wanted
    const uint32_t neededAt = frame.Address(48);
    const auto Aim = [&](double speed, uint32_t speedAt) {
        Store32(frame.Address(4), direction);
        Store32(frame.Address(12), frame.Address(56));
        Store32(frame.Address(20), frame.Address(52));
        for (uint32_t at : { 28u, 36u, 44u })
            Store32(frame.Address(at), 0);
        ctx.f1.f64 = speed;
        ctx.f2.f64 = Real(kOne);  // the usual gravity
        last = Call(ctx, base, aim_with_gravity, last, 0u, start, place, speedAt, 0u, 0u, 0u);
    };
    // First: how fast must it at least be thrown to get there? Then: with a little more speed, in which direction?
    Aim(Real(kThrowSpeed), neededAt);
    const double needed = Real(neededAt);
    if (!(needed < Real(kThrowSpeed)))
        return 0;
    const double speed = Single(needed + Real(kThrowSpeedStep));
    Aim(speed, 0);
    if (!True(last))
        return 0;
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(velocityAt + at, Single(Real(direction + at) * speed));
    // This place is used up
    Store32(actor + 1720, Load32(actor + 1720) & ~kHasPlaceFromScript);
    return 1;
})

// Looks for somebody among those who do something together with a speaker who has something fitting to say. The most important one with
// the best line wins.
//   In:  r3 rule: the rule for what is said
//        r4 speech: what happens: {.., +44 the speaker's unit, +48 its actor}
//        r5 only handed on
//        r6 mustBeNear: 1 if it has to be near
//        r7 numberAt: where to put a number of the line
//        r8 lineAt: where to put the line
//        r9 weightAt: where to put how good the line fits
//        r10 importanceAt: where to put how important the partner is
//   Out: r3 = the partner's unit, or -1
// (name unconfirmed)
H3_REPLACE_INT(82522B20, speech_find_partner, {
    const uint32_t rule = ctx.r3.u32, speech = ctx.r4.u32, third = ctx.r5.u32, mustBeNear = ctx.r6.u32, numberAt = ctx.r7.u32, lineAt = ctx.r8.u32;
    const uint32_t weightAt = ctx.r9.u32, importanceAt = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kStates = 116, kDeepest = 644, kLevels = 628, kLevelCount = 8, kBehaviors = 197;  // of the behaviors that an actor is in
    constexpr uint32_t kJointSize = 204, kMembers = 10, kMemberSize = 12, kTakesPart = 3, kIsConversation = 1;
    const uint32_t speaker = Load32(speech + 48);
    const double zero = Real(kZero);
    // The behaviors that the speaker is in lie on top of each other. From the innermost one up: is one of them a conversation with others?
    // {.., +116 what it remembers, .., +152 what it does together with others}
    const auto FindConversation = [&]() -> uint32_t {
        if (speaker == 0)
            return 0;
        for (int32_t depth = Short(speaker + kDeepest); depth >= 0; --depth)
        {
            if (depth >= int32_t(kLevelCount))
                continue;
            const uint32_t state = speaker + SignedShort(speaker + kLevels + uint32_t(depth) * 2);
            const int32_t behavior = Short(state + kStates);
            if (behavior < 0 || behavior >= int32_t(kBehaviors))
                continue;
            const uint32_t definition = Load32(kBehaviorTable + uint32_t(behavior) * 12);
            const int32_t kind = Short(definition + 2);
            if ((kind == 1 || kind == 2) && Load8(definition + 64) != 0
                && Load32(TlsElement(ctx, tls::kJointStates, Load32(state + 152), kJointSize) + 132) == kIsConversation)
                return state;
        }
        return 0;
    };
    uint32_t answer = kNone, bestLine = kNone, bestNumber = kNone;
    double best = zero, bestImportance = zero, bestWeight = zero;
    if (const uint32_t conversation = FindConversation(); conversation != 0)
    {
        // Go through all who take part {who, +4 (2 bytes) what they do, ..}
        const uint32_t together = Load32(conversation + 152), weightHere = frame.Address(0), numberHere = frame.Address(4);
        for (uint32_t i = 0; i < kMembers; ++i)
        {
            const uint32_t member = TlsElement(ctx, tls::kJointStates, together, kJointSize) + 4 + i * kMemberSize, partner = Load32(member);
            if (partner == kNone || Load16(member + 4) != kTakesPart)
                continue;
            // Somebody else, and near enough if that matters
            const uint32_t own = Load32(Load32(speech + 44) + 364);
            if (partner == own || (True(mustBeNear) && !True(Call(ctx, base, actor_leads_task_of, own, partner))))
                continue;
            const uint32_t unitAt = Actor(ctx, partner) + 20;
            if (Load32(unitAt) == kNone)
                continue;
            // Has this one a line for an answer, and how well does it fit?
            const uint32_t line = Call(ctx, base, speech_choose_line, rule, speech, third, Load32(unitAt), numberHere, weightHere);
            const double weight = Real(weightHere);
            if (int16_t(line) == -1 || !(weight > zero))
                continue;
            Call(ctx, base, unit_get_importance, Load32(unitAt));
            const double importance = ctx.f1.f64, product = Single(importance * weight);
            if (!(product > best))
                continue;
            // The best one so far
            answer = Load32(unitAt);
            best = product;
            bestImportance = importance;
            bestWeight = weight;
            bestLine = line;
            bestNumber = Load32(numberHere);
        }
    }
    // Tell the caller about the best one
    StoreFloat(weightAt, bestWeight);
    StoreFloat(importanceAt, bestImportance);
    Store32(numberAt, bestNumber);
    Store16(lineAt, bestLine);
    return answer;
})

// Makes room in the shared memory for the table with what was said.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(825232F0, spoken_lines_share, {
    constexpr uint32_t kSpokenLinesConnect = 0x8251E398;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kSpokenLines, kSpokenLinesConnect);
})

// Tells this thread where the table with the swarms is now.
//   In:  r3 the table
//   Out: r3 = the thread's place for it
// (name unconfirmed)
H3_REPLACE_INT(82524580, swarms_connect, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t place = tls::kSwarms + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, place, table);
    return place;
})

// A map ends: all animals of swarms forget their swarm, and the table is closed.
// (name unconfirmed)
H3_REPLACE_INT(825245B8, swarms_dispose_from_old_map, {
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(0), 0);
    Store32(frame.Address(24), 0x86868686);
    Store32(frame.Address(8), 0);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    Store32(frame.Address(20), kNone);
    Store32(frame.Address(4), 2048);
    // Go through all objects of the kinds that are wanted
    while (True(Call(ctx, base, object_iterator_next, frame.Address(0))))
    {
        // Only animals (kind 11, bit 2048): their own data lie at +374, unless something else holds them (+368)
        const uint32_t creature = Load32(frame.Address(0));
        if (Load32(creature + 368) != 0)
            continue;
        const uint32_t partOffset = SignedShort(creature + 374);
        const uint32_t creaturePart = partOffset + creature;
        if (creaturePart == 0)
            continue;
        Store32(creaturePart + 8, kNone);
        Store32(creaturePart + 4, kNone);
        Store32(creaturePart + 12, kNone);
    }
    // The table isn't valid any more
    Store8(TlsSlot(ctx, tls::kSwarms) + 41, 0);
    return ctx.r3.u32;
})

// A small animal has reached a body: it sits down on it and begins with the animation for it.
//   In:  r3 creature: the animal
//        r4 object: what it sits on
//        r5 contact: where it touches: {+0 the bone, .., +60 the direction away from it, .., +96 the place}
//        r6 forward: where the animal looks
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82526198, creature_begin_eating, {
    const uint32_t creature = ctx.r3.u32, object = ctx.r4.u32, contact = ctx.r5.u32, lookAt = ctx.r6.u32;
    constexpr uint32_t kAnimated = 374, kIsDone = 368;  // in the animal: where the part with its animation is; and it isn't alive any more
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // The animal stands on the body: "up" is the direction away from it. Forward is turned until it is at right angles to that
    const uint32_t up = contact + 60, forward = frame.Address(0);
    const double zero = Real(kZero);
    WriteVector(forward, Cross(ReadVector(up), ReadVector(lookAt)));
    const uint32_t data = Data(ctx, creature);
    Call(ctx, base, vector3d_normalize, forward);
    bool canTurn = ctx.f1.f64 > zero;
    if (canTurn)
    {
        WriteVector(forward, Cross(ReadVector(forward), ReadVector(up)));
        Call(ctx, base, vector3d_normalize, forward);
        canTurn = ctx.f1.f64 > zero;
    }
    // (If it looked straight at the body, there is no such direction: then it isn't turned)
    Call(ctx, base, object_move_and_tell, creature, contact + 96, canTurn ? forward : 0, canTurn ? up : 0, 0u, 0u);
    // It holds on to the body, and begins to bite
    Call(ctx, base, object_attach_to_bone, object, creature, Load16(contact));
    if (const uint32_t animated = data + SignedShort(data + kAnimated); Load32(data + kIsDone) == 0 && animated != 0)
    {
        Store32(animated + 172, names::kCombat);
        Store32(animated + 168, names::kInfect);
        Store8(animated + 164, 1);  // it is a new one
    }
    return 1;
})

// An animal of a swarm was hit: the swarm remembers it, and its actor gets to know who it was.
//   In:  r3 creature: the animal
//        r4 attacker: who did it
//        r5 damageKind: what kind of damage
// (name unconfirmed)
H3_REPLACE_INT(82526F60, swarm_creature_was_attacked, {
    const uint32_t creature = ctx.r3.u32, attacker = ctx.r4.u32, damageKind = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, creature);
    // Something else holds it: then it has no data of its own
    if (Load32(data + 368) != 0)
        return creature;
    const uint32_t partOffset = SignedShort(data + 374);
    const uint32_t creaturePart = partOffset + data;
    if (creaturePart == 0)
        return creature;
    // Only an animal with an actor and a swarm
    if (Load32(creaturePart + 4) == kNone)
        return creature;
    const uint32_t swarm = Load32(creaturePart + 8);
    if (swarm == kNone)
        return creature;
    // Who is behind it? For a vehicle its driver (not for kind 9 of damage)
    const uint32_t controlled = Call(ctx, base, unit_get_controlled, attacker, ((Signed16(damageKind) - 9) != 0 ? 1u : 0u));
    const uint32_t swarmData = TlsElement(ctx, tls::kSwarms, swarm, 52);
    const uint32_t creatureCount = SignedShort(swarmData + 20);
    const uint32_t hitCount = Load16(swarmData + 28);
    // One hit more, and when it was
    Store16(swarmData + 28, hitCount + 1);
    Store32(swarmData + 32, Load32(TlsSlot(ctx, kGameTime) + 12));
    // For the actor it counts only as much as this animal is a part of the swarm
    ctx.f1.f64 = Single(Real(kOne) / ToReal(creatureCount));
    return Call(ctx, base, actor_was_attacked, Load32(creaturePart + 4), damageKind, 0u, controlled, 0u, kZeroVector);
})

// All animals of a swarm stop where they are.
//   In:  r3 swarm: the swarm {.., +24 its first animal}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82527560, swarm_stand_still, {
    const uint32_t swarm = ctx.r3.u32;
    constexpr uint32_t kSwarmBytes = 52, kWishBytes = 48, kWishes = 376;
    // in the animal: it isn't alive any more; where its part for the swarm is; a bit
    constexpr uint32_t kIsDone = 368, kAnimated = 374, kHasGoal = 1;
    GuestFrame frame(ctx, base, 112);
    const uint32_t wish = frame.Address(0);
    uint32_t last = swarm;
    for (uint32_t creature = Load32(TlsElement(ctx, tls::kSwarms, swarm, kSwarmBytes) + 24), next = kNone; creature != kNone; creature = next)
    {
        // Who is next? {.., +12 the next animal}
        const uint32_t data = Data(ctx, creature), part = data + SignedShort(data + kAnimated);
        next = Load32(data + kIsDone) == 0 && part != 0 ? Load32(part + 12) : kNone;
        // No wish to move, in the usual posture, and looking where it looks now
        // {how it feels, +4 what it does, .., +24 forward, +36 up}
        SetToZero(wish, kWishBytes);
        Store32(wish, names::kCombat);
        Store32(wish + 4, names::kIdle);
        Copy(wish + 24, kForwardX, 12);
        Copy(wish + 36, kUpX, 12);
        Call(ctx, base, object_get_orientation, creature, wish + 24, wish + 36);
        last = Call(ctx, base, memory_copy, Data(ctx, creature) + kWishes, wish, kWishBytes);
        // It had a goal: forget it
        const uint32_t now = Data(ctx, creature);
        Store16(now + 364, Load16(now + 364) & ~kHasGoal);
    }
    return last;
})

// Takes a free place for something that makes swarms.
//   In:  r3 settings: what it makes, or 0
//   Out: r3 = its number, or -1
// (name unconfirmed)
H3_REPLACE_INT(825277C8, swarm_spawner_new, {
    const uint32_t settings = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kPlaces = 5, kSpawnerSize = 120;
    constexpr int32_t kMost = 25;
    const auto Spawner = [&](uint32_t which) { return TlsSlot(ctx, tls::kSwarmSpawners) + which * kSpawnerSize; };
    // Look for a free place: +4 is how many animals it still has to make, 0 means free
    uint32_t which = 0;
    while (which < kPlaces && Short(Spawner(which) + 4) > 0)
        ++which;
    // Not more than 25 animals at the same time
    if (which == kPlaces || Short(TlsSlot(ctx, tls::kSpawnerGlobals)) >= kMost)
        return kNone;
    if (settings != 0)
        Call(ctx, base, swarm_spawner_set, settings, Spawner(which));
    // Is there a place from which they can come?
    return True(Call(ctx, base, swarm_source_make_place, frame.Address(0), which)) ? which : kNone;
})

// An animal was made by something that makes swarms: gives it a push and a time to live.
//   In:  r3 spawner: what made it
//        r4 creature: the animal
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82527898, swarm_spawner_send_creature, {
    const uint32_t spawner = ctx.r3.u32, creature = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, creature);
    // First the push
    const uint32_t result = Call(ctx, base, swarm_spawner_push_creature, spawner, creature);
    const uint32_t offset = Signed16(spawner) * 120;
    const uint32_t entry = TlsSlot(ctx, tls::kSwarmSpawners) + offset;
    // Does it live only for some time?
    const double shortestTime = Real(entry + 104);
    const double nothing = Real(kZero);
    if (!(shortestTime > nothing))
        return result;
    const double longestTime = Real(entry + 108);
    if (!(longestTime > nothing))
        return result;
    // The next random number of the game's own row, which is the same each time a film is played
    const uint32_t newSeed = NextRandom(TlsSlot(ctx, tls::kRandomState));
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const double perRandomStep = Real(kPerRandomStep);
    const double half = Real(kHalf);
    // How long, in ticks. (The game adds the two times here, where a difference would make more sense)
    Store16(data + 572, ToWhole(Single((Single(Single(Single(double(newSeed >> 16)) * perRandomStep) * Single(longestTime - shortestTime)
        + shortestTime)) * ToReal(ticksPerSecond) + half)));
    return result;
})

// Writes down what something that makes swarms shall make.
//   In:  r3 settings: {the character, +4 the object, +8 the kind, +12 where its place is, +16 (2 bytes) the bone, +18 (2 bytes) how many,
//          +20 ten numbers: .., +32 slowest, +36 fastest, .., +44 and +48 how long they live, +52 and +56 how long to wait between two}
//        r4 spawner: its entry {its swarm, +4 (2 bytes) how many, +6 (2 bytes) ticks until the next, +8 (2 bytes) bits, +12 the character,
//          +16 the object, +20 the kind, +24 the place, +76 (2 bytes) the bone, +80 the ten numbers}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82527990, swarm_spawner_set, {
    const uint32_t settings = ctx.r3.u32, spawner = ctx.r4.u32;
    constexpr uint32_t kAtObject = 0, kIsLast = 2;  // a kind; a bit: no other one comes after the next
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t kind = Load32(settings + 8);
    Store32(spawner + 20, kind);
    Copy(spawner + 12, settings, 8);
    // Where: at a bone of an object, or without any turn at the middle of the level
    const uint32_t last = Call(ctx, base, memory_copy, spawner + 24, kind == kAtObject ? Load32(settings + 12) : kNoTurn, 52u);
    Store16(spawner + 76, kind == kAtObject ? Load16(settings + 16) : kNone);
    // It has no swarm yet
    const uint32_t count = Load16(settings + 18);
    Store32(spawner, kNone);
    Store16(spawner + 4, count);
    Store16(spawner + 8, 0);
    Copy(spawner + 80, settings + 20, 40);
    // How long until the next one: a random time between the two. All consoles and films get the same random number
    const double shortest = Real(settings + 52), range = Single(Real(settings + 56) - shortest);
    const double seconds = Single(NextRandomUnit(TlsSlot(ctx, tls::kRandomState)) * range + shortest);
    Store16(spawner + 6, ToWhole(Single(seconds * ToReal(SignedShort(TlsSlot(ctx, kGameTime) + 4)) + Real(kHalf))));
    if (int16_t(count) <= 1)
        Store16(spawner + 8, kIsLast);
    return last;
})

// Makes the first animal of something that makes swarms, and its swarm with it. It belongs to the squad of the object that made it.
//   In:  r3 spawner: what makes it
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82527B10, swarm_spawner_make_first, {
    const uint32_t spawner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 240);
    constexpr uint32_t kSpawnerSize = 120, kSwarmSize = 52, kOnlyOne = 2;
    enum : uint32_t { kBody = 0, kVehicle = 1, kScenery = 6, kGiant = 12 };  // types of objects
    const uint32_t place = frame.Address(0);
    const uint32_t isReady = Call(ctx, base, swarm_source_make_place, place, spawner);
    if (!True(isReady))
        return isReady;
    // {the swarm, .., +8 (2 bytes) bits, .., +12 which kind of creature, +16 the object that makes them}
    const uint32_t entry = TlsSlot(ctx, tls::kSwarmSpawners) + Signed16(spawner) * kSpawnerSize;
    const auto MakesOnlyOne = [&] { return (Load16(entry + 8) & kOnlyOne) != 0; };
    if (MakesOnlyOne())
    {
        // Just one: it is told to appear differently
        Store32(place + 36, 1);
        Store16(place + 54, 3);
    }
    // To which squad does an object of the level belong? Its entry in the level's file knows, if the designers have placed it there
    const auto SquadOfPlacedObject = [&](uint32_t data) {
        const uint32_t placedBy = Signed8(Load8(data + 155)), type = Load32(kObjectTypes + Signed8(Load8(data + 154)) * 4);
        if ((placedBy != 0 && placedBy != 1) || Load16(type + 10) == 0xFFFF)
            return kNone;
        // The type says where the list is in the level's file, and how large its entries are
        const uint32_t scenario = Load32(kScenario), list = scenario + SignedShort(type + 10), entrySize = SignedShort(type + 14);
        const uint32_t entries = Load32(list + 4);
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(list)); ++i)
        {
            // Look for the entry that this thing was made from: {.., +56 its number, .., +126 (2 bytes) the squad}. The squad has to exist
            const uint32_t placement = entries + i * entrySize;
            if (!True(Call(ctx, base, object_ids_equal, placement + 56, data + 148)))
                continue;
            const int32_t squad = Short(placement + 126);
            return squad >= 0 && squad < int32_t(Load32(scenario + 908)) ? uint32_t(squad) : kNone;
        }
        return kNone;
    };
    uint32_t squad = kNone;
    if (const uint32_t object = Load32(entry + 16); object != kNone)
    {
        const uint32_t data = Data(ctx, object), type = Signed8(Load8(data + 154));
        if (type == kScenery)
            squad = SquadOfPlacedObject(data);
        else if (type == kBody || type == kVehicle || type == kGiant)
            if (const uint32_t itsActor = Load32(data + 364); itsActor != kNone)
                squad = Signed16(Load32(Actor(ctx, itsActor) + 48));
    }
    // The new actor begins to live. It has a swarm: the maker keeps it for all that follow, and sends its first creature off
    uint32_t answer = Call(ctx, base, actor_create, Load32(entry + 12), squad, kNone, place, 4u);
    if (const uint32_t newActor = answer; newActor != kNone)
    {
        answer = Call(ctx, base, actor_set_active, newActor, 1u);
        if (const uint32_t swarm = Load32(Actor(ctx, newActor) + 24); swarm != kNone)
        {
            const uint32_t data = TlsElement(ctx, tls::kSwarms, swarm, kSwarmSize);
            Store8(data + 49, 1);
            Store32(entry, swarm);
            answer = Call(ctx, base, swarm_spawner_send_creature, spawner, Load32(data + 24));
        }
    }
    if (!MakesOnlyOne())
        return answer;
    // Just one: the maker is done
    Call(ctx, base, swarm_target_end, spawner);
    return spawner;
})

// Gives an animal a push away from what made it, with a random speed.
//   In:  r3 spawner: what made it
//        r4 creature: the animal
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(825280A0, swarm_spawner_push_creature, {
    const uint32_t spawner = ctx.r3.u32, creature = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    // Where it looks is where it goes
    Call(ctx, base, object_get_orientation, creature, frame.Address(8), 0u);
    const uint32_t offset = Signed16(spawner) * 120;
    const uint32_t entry = TlsSlot(ctx, tls::kSwarmSpawners) + offset;
    const double slowest = Real(entry + 96);
    const double fastest = Real(entry + 100);
    // The next random number of the game's own row, which is the same each time a film is played
    const uint32_t newSeed = NextRandom(TlsSlot(ctx, tls::kRandomState));
    const double perStep = Real(kPerRandomStep);
    const double forwardX = Real(frame.Address(8));
    const double forwardY = Real(frame.Address(12));
    const double forwardZ = Real(frame.Address(16));
    const uint32_t random = newSeed >> 16;
    const double randomShort = Single(double(random));
    const double part = Single(randomShort * perStep);
    // A random speed between the slowest and the fastest one
    const double range = Single(fastest - slowest);
    const double more = part * range;
    const double speed = Single(more + slowest);
    const double speedX = Single(forwardX * speed);
    StoreFloat(frame.Address(8), speedX);
    const double speedY = Single(forwardY * speed);
    StoreFloat(frame.Address(12), speedY);
    const double speedZ = Single(forwardZ * speed);
    StoreFloat(frame.Address(16), speedZ);
    // The object gets this speed, and its body in the physics, too
    Call(ctx, base, object_set_velocities, creature, frame.Address(8), 0u, 0u);
    const uint32_t result = Call(ctx, base, object_set_body_velocities, creature, frame.Address(8), 0u, 1u);
    if (!(Single(speedY * speedY + Single(speedX * speedX + Single(speedZ * speedZ))) > Real(kAlmostStill)))
        return result;
    // It moves: let go of it, and wake it up
    Call(ctx, base, object_set_fixed_in_physics, creature, 0u);
    Call(ctx, base, object_wake, creature);
    return Call(ctx, base, object_family_wake, creature);
})

// Makes room in the shared memory for the table with the swarms.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(825282A8, swarms_share, {
    constexpr uint32_t kSwarmsConnect = 0x82524580;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kSwarms, kSwarmsConnect);
})

// An actor remembers a thing in its way for at least five seconds more, and no longer only for a short time.
//   In:  r3 actorHandle: the actor
//        r4 order: {the thing, +4 (byte) 1 = there is one}
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82528780, actor_remember_obstacle_longer, {
    const uint32_t actorHandle = ctx.r3.u32, order = ctx.r4.u32;
    constexpr uint32_t kFive = 0x82024264, kOnlyShort = 1;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    if (Load8(order + 4) == 0)
        return actorHandle;
    // It may not be among the three things that the actor remembers {the thing, +4 (2 bytes) for how many ticks, +6 (2 bytes) bits}
    const uint32_t obstacle = Call(ctx, base, actor_find_remembered_obstacle, actorHandle, Load32(order));
    if (obstacle == 0)
        return 0;
    Store16(obstacle + 6, Load16(obstacle + 6) & ~kOnlyShort);
    // Whichever is longer: the time that is left, or five seconds
    const uint32_t ticksPerSecond = SignedShort(TlsSlot(ctx, kGameTime) + 4);
    const int32_t left = Short(obstacle + 4), wanted = int32_t(ToWhole(Single(ToReal(ticksPerSecond) * Real(kFive) + Real(kHalf))));
    Store16(obstacle + 4, uint32_t(left > wanted ? left : wanted));
    return obstacle;
})

// Can a character jump from one place to another, and isn't it too far down?
//   In:  r3 from where; r5 where to; r7 (short) which height it can jump, 0 to 5: down, step, crouch, stand, storey, tower
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82528E58, path_jump_is_possible, {
    const uint32_t from = ctx.r3.u32, to = ctx.r5.u32, height = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double nothing = Real(kZero);
    const uint32_t globals = Load32(kGameGlobalsTag);
    double jumpSpeed = nothing;
    // The game's globals say how fast one has to jump off for each of the six heights ..
    if (int16_t(height) >= 0 && int16_t(height) < 6 && globals != 0 && int32_t(Load32(globals + 200)) > 0)
        jumpSpeed = Real(((Signed16(height) + 37) << 2) + Load32(globals + 204));
    const double fromHeight = Real(from + 8);
    const double toHeight = Real(to + 8);
    uint32_t answer = 1;
    // .. and how deep one may fall with it (0: as deep as one likes)
    if (fromHeight > toHeight)
    {
        double deepestFall = nothing;
        if (int16_t(height) >= 0 && int16_t(height) < 6 && globals != 0 && int32_t(Load32(globals + 200)) > 0)
            deepestFall = Real(((Signed16(height) + 43) << 2) + Load32(globals + 204));
        answer = deepestFall == nothing || Single(fromHeight - toHeight) < deepestFall ? 1u : 0u;
    }
    if (!True(answer))
        return answer;
    const double gravityScale = Real(kOne);
    Store32(frame.Address(44), 0);
    Store32(frame.Address(36), 0);
    Store32(frame.Address(28), 0);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(12), 0);
    // Is there an arc with this speed? Nobody wants to know how it looks
    Store32(frame.Address(4), frame.Address(48));
    ctx.f1.f64 = jumpSpeed;
    ctx.f2.f64 = gravityScale;
    return Call(ctx, base, aim_with_gravity, from, 0u, from, to, 0u, 0u, 0u, 1u);
})
