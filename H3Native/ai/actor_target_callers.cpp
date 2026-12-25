// How actors (the AI's soldiers) deal with their target and their way: where the target is, whether to boost towards it,
// how to keep near the leader, where to look, and how to steer a vehicle.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can
// only write to a buffer on the stack (a GuestFrame); it is copied from there.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "game/network_notify.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820ADCF0);  // character_get_general_properties
PPC_EXTERN_FUNC(sub_820CB800);  // squad_get_task_state_word (its leader)
PPC_EXTERN_FUNC(sub_8211E1F8);  // actor_look_point_get
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820C1510);  // cluster_is_visible: a script condition
PPC_EXTERN_FUNC(sub_820E9A90);  // character_get_vitality_properties
PPC_EXTERN_FUNC(sub_820AE150);  // character_get_movement_properties
PPC_EXTERN_FUNC(sub_820B8188);  // point_to_marker_point_vector
PPC_EXTERN_FUNC(sub_820C4E80);  // marker_points_vector
PPC_EXTERN_FUNC(sub_82081358);  // sine (hooked)
PPC_EXTERN_FUNC(sub_82081428);  // cosine (hooked)
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_820B48C8);  // object_find_player_inside: the vehicle an object is in
PPC_EXTERN_FUNC(sub_820B4560);  // actor_weapon_lacks_flag_24
PPC_EXTERN_FUNC(sub_820BB210);  // vector2d_angle_between: the angle between two directions in the plane
PPC_EXTERN_FUNC(sub_82518400);  // actor_path_get_length: how far an actor's vehicle is from its point
PPC_EXTERN_FUNC(sub_820B7EB8);  // actor_get_destination_radius: how near it has to come
PPC_EXTERN_FUNC(sub_82518F20);  // actor_get_swarm_properties: the actor's properties of a kind
PPC_EXTERN_FUNC(sub_82518ED8);  // character_get_morph_properties
PPC_EXTERN_FUNC(sub_820BF508);  // prop_reference_get_state: a prop reference's position record
PPC_EXTERN_FUNC(sub_82528238);  // creature_second_list_iterator_next: an object iterator's next
PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth
PPC_EXTERN_FUNC(sub_820B7FD8);  // ai_point_distance_squared_to_position: the squared distance of two positions
PPC_EXTERN_FUNC(sub_820CA9F8);  // actor_turn_direction_get
PPC_EXTERN_FUNC(sub_8256A038);  // pathfinding_hint_reference_valid
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid
PPC_EXTERN_FUNC(sub_8209E680);  // structure_bsp_get_pathfinding_data
PPC_EXTERN_FUNC(sub_820995C8);  // vector3d_from_angles: a unit vector from two angles
PPC_EXTERN_FUNC(sub_820CEBD8);  // reference_frame_vector_to_world: a vector out of a marker's space
PPC_EXTERN_FUNC(sub_820B0178);  // objective_task_reference_valid: whether a squad's task still holds

namespace
{
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    namespace objects = h3::native::objects;
    namespace cseries = h3::native::cseries;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using cseries::PushFrame;
    using cseries::Store64;
    using cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kLeaderDistance = 0x82026480;  // 8.0
    constexpr uint32_t kRealTwenty = 0x82032900;  // 20.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealThreeHalves = 0x82026484;  // 1.5
    constexpr uint32_t kZeroVector = 0x8203AA90;  // (0, 0, 0)
    constexpr uint32_t kForward = 0x8203AACC;  // (1, 0, 0): forward
    constexpr uint32_t kGlobalsPointer = 0x827CF604;  // the game's globals: values that count for the whole game
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")

    constexpr uint32_t kMostTurn = 0x820249C8;  // 2 pi, a full turn
    constexpr uint32_t kRadians = 0x82024FD4;  // pi / 180: from degrees to radians
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // pi / 2, a quarter of a turn
    constexpr uint32_t kUp = 0x8203AAE4;  // (0, 0, 1): up

    constexpr uint32_t kThreeQuarters = 0x82022B14;  // 0.75
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0
    constexpr uint32_t kRealFive = 0x82024264;  // 5.0
    constexpr uint32_t kRealFifth = 0x8203385C;  // 0.2

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    uint32_t ObjectData(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }
    void CopyWords(StoreOverlay& memory, uint32_t to, uint32_t from)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, memory.Load32(from + i));
    }
    // Copies a result from the buffer to where the caller wants it. It has to be read from the game's memory
    // itself, not through the overlay
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// Gives where a target is and where it looks.
//   In:  r3 kind: 1 an object, 2 something the actor knows of, 3 an actor; r4 which one; r5 where to put its object;
//        r6 where to put its place; r7 where to put the direction
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(825251D8, target_get_position, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r4.u32, outObject = ctx.r5.u32, outPosition = ctx.r6.u32, outFacing = ctx.r7.u32;
    int32_t kind = int16_t(uint16_t(ctx.r3.u32));
    PushFrame(memory, ctx, 32, 96);
    memory.Store32(outObject, kNone);
    if (handle == kNone || kind < 1 || kind > 3)
        return 0;
    // An object: where it really is
    if (kind == 1)
    {
        memory.Store32(outObject, handle);
        uint32_t data = ObjectData(memory, ctx, handle);
        GuestFrame buffer(ctx, base, 16);
        Call(ctx, base, sub_8209A080, handle, buffer.Address(0));
        CopyOut(memory, outPosition, buffer.Address(0));
        CopyWords(memory, outFacing, data + 32);
        return 1;
    }
    uint32_t position, facing, object;
    // Something the actor knows of: where the actor believes it to be, that needn't be right
    if (kind == 2)
    {
        uint32_t reference = Element(memory, ctx, tls::kPropReferences, handle, 60);
        uint32_t prop = Call(ctx, base, sub_820AF9F0, reference);
        object = memory.Load32(reference + 16);
        position = prop + 4;
        facing = prop + 56;
    }
    else
    {
        // An actor: here the place and the direction are known exactly
        uint32_t actor = Element(memory, ctx, tls::kActors, handle, 2700);
        object = memory.Load32(actor + 20);
        position = actor + 856;
        facing = actor + 844;
    }
    // Hand over all three
    memory.Store32(outObject, object);
    CopyWords(memory, outPosition, position);
    CopyWords(memory, outFacing, facing);
    return 1;
})

// Has an actor pull its vehicle together ("turtle") for some seconds when that has taken much damage.
//   In:  r3 actor {+904 vehicle, +1400 since when it does that}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "vehicle_turtle")
H3_REPLACE_STORES(8253DE50, impulse_vehicle_turtle, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, frame = PushFrame(memory, ctx, 26, 144);
    uint32_t actor = Element(memory, ctx, tls::kActors, index, 2700), data = ObjectData(memory, ctx, memory.Load32(actor + 904));
    uint32_t properties = Call(ctx, base, sub_820B6668, index, memory.Load32(data));
    uint32_t running = (memory.Load32(actor + 1720) >> 2) & 1, reference = memory.Load32(actor + 1196);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals), flag = running;
    // It has no target, or doesn't know how
    if (properties == 0 || reference == kNone)
        flag = 0;
    // Not yet: begin when the vehicle has taken enough damage (+268), and note the time
    else if (running == 0)
    {
        if (real(data + 268) > real(properties + 188))
        {
            flag = 1;
            memory.Store32(actor + 1400, memory.Load32(time + 12));
        }
    }
    else
    {
        // It does already: for how long?
        int32_t ticks = int32_t(memory.Load32(time + 12) - memory.Load32(actor + 1400));
        Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
        double seconds = Single(real(time + 8) * Single(double(ticks)));
        // At least this long, but not longer than that. In between it stops when the target is farther away than a
        // distance that goes with its weapon
        if (seconds < real(properties + 192))
            flag = 1;
        else if (seconds > real(properties + 196))
            flag = 0;
        else if (uint32_t weapon = Call(ctx, base, sub_820AFB40, index))
            if (real(Element(memory, ctx, tls::kPropReferences, reference, 60) + 52) > real(weapon + 24))
                flag = 0;
    }
    // Crouch: that is what makes the vehicle do it
    memory.Store8(actor + 1629, uint8_t(flag));
    memory.Store8(actor + 1628, uint8_t(flag));
    return kNone;
})

// Gives places to stand a worse score when they are too far from the squad's leader.
//   In:  r3 actor; r4 state of the search; r5 how many places; r6 the places (136 bytes: +12 where, +76 possible,
//        +92 score)
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8255F030, firing_positions_leader_score, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r4.u32, positions = ctx.r6.u32, frame = PushFrame(memory, ctx, 29, 128);
    int32_t count = int16_t(uint16_t(ctx.r5.u32));
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    // What does its character say about this?
    uint32_t properties = Call(ctx, base, sub_820ADCF0, memory.Load32(actor + 92));
    uint16_t mode = memory.Load16(state + 2012);
    // Only on foot, and when it should stay with somebody
    if (memory.Load32(actor + 904) != kNone || (properties != 0 && (memory.Load32(properties) & 0x100) != 0) ||
        (mode != 1 && mode != 2))
        return properties;
    uint32_t leader = Call(ctx, base, sub_820CB800, uint32_t(int32_t(int16_t(uint16_t(memory.Load32(actor + 48))))));
    // How far is too far? The character can say it
    double limit = real(kLeaderDistance);
    if (properties != 0 && real(properties + 16) > real(kRealZero))
        limit = real(properties + 16);
    uint32_t result;
    {
        GuestFrame buffer(ctx, base, 16);
        result = Call(ctx, base, sub_8211E1F8, leader, buffer.Address(0));
        if (result == buffer.Address(0))
            result = frame + 80;
        CopyOut(memory, frame + 80, buffer.Address(0));
    }
    // Where the leader is
    double x = real(frame + 80), y = real(frame + 84), twenty = real(kRealTwenty);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t position = positions + uint32_t(i) * 136;
        if (memory.Load8(position + 76) == 0)
            continue;
        // By Pythagoras, as seen from above
        double dy = Single(y - real(position + 16)), dx = Single(x - real(position + 12));
        double distance = Single(std::sqrt(Single(dx * dx + Single(dy * dy)))), score = real(position + 92);
        if (std::isnan(distance) || std::isnan(score))
            return std::nullopt;
        if (distance > limit)
            memory.Store32(position + 92, SingleBits(Single(score - twenty)));
    }
    return result;
})

// Lets an actor keep away from something: it adds a push away from it, that gets stronger the nearer it is.
//   In:  r3 1 only within the radius; r4 the object; r6 where the actor is; r7 the pushes so far; r8 the strongest so
//        far; f1 radius
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(8255C938, avoidance_push_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    bool inside = (ctx.r3.u32 & 0xFF) != 0;
    uint32_t object = ctx.r4.u32, point = ctx.r6.u32, vector = ctx.r7.u32, strongest = ctx.r8.u32;
    double radius = ctx.f1.f64;
    // The original leaves its registers on the stack; so do we
    Store64(memory, ctx.r1.u32 - 40, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 29, 160), direction = frame + 80;
    double length;
    {
        GuestFrame buffer(ctx, base, 16);
        // The direction from the actor to the object, and how far
        Call(ctx, base, sub_8209A080, object, buffer.Address(0));
        CopyOut(memory, frame + 96, buffer.Address(0));
        for (uint32_t i = 0; i < 12; i += 4)
            h3::GuestRef<uint32_t>(buffer.Address(i)) = SingleBits(Single(real(frame + 96 + i) - real(point + i)));
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        length = ctx.f1.f64;
        CopyOut(memory, direction, buffer.Address(0));
    }
    if (std::isnan(length) || std::isnan(radius))
        return std::nullopt;
    // Fully within the radius; from there to twice the radius it goes down to nothing
    double push = real(kRealOne);
    if (!(length < radius))
    {
        double reach = Single(radius * real(kRealTwo));
        // Too far away: this one doesn't push
        if (inside || !(length < reach))
            return direction;
        push = Single(Single(reach - length) / radius);
        if (!(push > real(kRealZero)))
            return direction;
    }
    double before = real(strongest), moved[3];
    for (uint32_t i = 0; i < 3; i++)
        // Minus: away from it
        if (std::isnan(moved[i] = Single(real(direction + i * 4) * -push + real(vector + i * 4))))
            return std::nullopt;
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(vector + i * 4, SingleBits(moved[i]));
    if (push > before)
        memory.Store32(strongest, SingleBits(push));
    return direction;
})

// Works out whether a flock (birds, for example) has to move: only when somebody could see it.
//   In:  r3 flock
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8255BB98, flock_update, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t scenario = memory.Load32(kScenario), group = Element(memory, ctx, 308, ctx.r3.u32, 76), any = 0;
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68), object = memory.Load32(group + 8);
    // Go through its animals. One that is in a part of the level that is active counts
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps == 0x1000)
            return std::nullopt;
        // Find the animal, and the part of its data that only animals have. That knows the next one
        uint32_t header = headers + (object & 0xFFFF) * 16, data = memory.Load32(header + 12);
        uint32_t block = memory.Load32(data + 368) == 1 ? data + uint32_t(int32_t(int16_t(memory.Load16(data + 374)))) : 0;
        object = block != 0 ? memory.Load32(block + 4) : kNone;
        uint32_t active = memory.Load8(header + 2) & 1;
        any |= active;
        if (block != 0)
            memory.Store8(block + 10, uint8_t(active));
    }
    // And through the places where they come from: can any be seen? One bit for each
    if (memory.Load8(group + 17) != 0)
    {
        int32_t index = int16_t(memory.Load16(group + 2));
        // The group's number has to be one that the level has
        memory.Store16(group + 24, 0);
        if (index >= 0 && index < int32_t(memory.Load32(scenario + 1548)))
        {
            // The group in the level's file (72 bytes each), and its places (36 bytes each)
            uint32_t record = memory.Load32(scenario + 1552) + uint32_t(index) * 72;
            for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(record + 16)); i++)
            {
                if (i == 0x7FFF)
                    return std::nullopt;
                // Is anybody able to see this place?
                if ((Call(ctx, base, sub_820C1510, memory.Load32(record + 20) + i * 36 + 32) & 0xFF) == 0)
                    continue;
                any = 1;
                memory.Store16(group + 24, uint16_t(memory.Load16(group + 24) | objects::ShiftBit(i)));
            }
        }
    }
    memory.Store8(group + 16, uint8_t(any));
    return any;
})

// Ends what an actor does together with others when its time is over.
//   In:  r3 actor
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820B6060, actor_group_slots_expire, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 26, 144);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), result = ctx.r3.u32;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = actor + 648 + i * 16, until = memory.Load32(slot + 12);
        // Four places. This one is free, has no end, or it isn't time yet
        if (memory.Load16(slot) == 0xFFFF || memory.Load32(slot + 8) == kNone || until == kNone ||
            int32_t(until) >= int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            continue;
        // Leave the others: the place there is free again
        if (memory.Load32(slot + 4) == 1)
        {
            uint32_t member = Element(memory, ctx, 180, memory.Load32(slot + 8), 204) +
                uint32_t(int32_t(int16_t(memory.Load16(slot + 2))) * 12);
            memory.Store32(member + 4, kNone);
            memory.Store16(member + 8, 1);
            result = 1;
        }
        // And the place here
        memory.Store16(slot, 0xFFFF);
        memory.Store32(slot + 12, 0);
        memory.Store32(slot + 8, kNone);
        memory.Store16(slot + 2, 0xFFFF);
        memory.Store32(slot + 4, 0);
    }
    return result;
})

// Notes for a task when the first actor has arrived where the task wants it.
//   In:  r3 actor {+48 squad, +832 1 when it has arrived}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82502E70, actor_objective_arrival_update, {
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, result, 2700);
    PushFrame(memory, ctx, 31, 96);
    if (memory.Load8(actor + 832) == 0)
        return result;
    // Its squad may have a task
    uint32_t squad = memory.Load32(actor + 48);
    if (squad != kNone)
    {
        squad = Element(memory, ctx, tls::kSquads, squad, 176);
        result = Call(ctx, base, sub_820B0178, squad);
        if ((result & 0xFF) != 0)
        {
            // Find the running task: where those of the objective begin, plus its number
            uint32_t objective = memory.Load16(squad + 96);
            int32_t task = int16_t(uint16_t(memory.Load16(Element(memory, ctx, 368, objective, 10) + 2) + memory.Load16(squad + 98)));
            uint32_t record = objects::TlsSlot(ctx, 732) + uint32_t(task * 56);
            uint16_t flags = memory.Load16(record + 10);
            // It hasn't begun: only note that somebody was there
            if (memory.Load32(record) == kNone)
            {
                memory.Store16(record + 10, flags | 2048);
                memory.Store32(record + 20, kNone);
            }
            // The first one: note the time
            else if ((flags & 2048) == 0 && memory.Load32(record + 20) == kNone)
                memory.Store32(record + 20, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
            return objective;
        }
    }
    memory.Store8(actor + 832, 0);
    return result;
})

// Gives an actor its starting place: which squad, fire team and place it was made from.
//   In:  r3 actor; r4 squad; r5 fire team; r6 starting location
//   Out: r3 is what the last function left, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(8254D148, actor_starting_location_set, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    // From the squad to the fire team (96 bytes each) to the location (136 bytes each)
    uint32_t zone = memory.Load32(memory.Load32(kScenario) + 912) + ((ctx.r4.u32 << 6) & 0x003FFFC0);
    uint32_t area = memory.Load32(zone + 52) + uint32_t(int32_t(int16_t(uint16_t(ctx.r5.u32))) * 96);
    uint32_t point = memory.Load32(area + 88) + uint32_t(int32_t(int16_t(uint16_t(ctx.r6.u32))) * 136);
    uint32_t unit = memory.Load32(actor + 20), value = memory.Load32(point + 4);
    memory.Store16(actor + 56, uint16_t(ctx.r5.u32));
    memory.Store16(actor + 58, uint16_t(ctx.r6.u32));
    memory.Store32(actor + 52, value);
    if (unit == kNone)
        return unit;
    // Tell the others in a network game
    return h3::native::game::ObjectChanged(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), unit);
})

// Notes for an actor that it was hit hard, and from where: it may stagger.
//   In:  r3 unit; r5 direction; f1 how much
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(824F9FE0, unit_actor_damage_direction_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t unit = ctx.r3.u32, direction = ctx.r5.u32;
    PushFrame(memory, ctx, 31, 96);
    // The AI is turned off
    if (memory.Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return unit;
    uint32_t actor = memory.Load32(ObjectData(memory, ctx, unit) + 364);
    if (actor == kNone)
        return unit;
    actor = Element(memory, ctx, tls::kActors, actor, 2700);
    uint32_t properties = Call(ctx, base, sub_820E9A90, memory.Load32(actor + 92));
    double amount = ctx.f1.f64;
    // It takes more than that
    if (properties == 0 || !(amount > double(memory.LoadFloat(properties + 80))))
        return properties;
    memory.Store32(actor + 1320, SingleBits(amount));
    memory.Store8(actor + 1316, 1);
    GuestFrame buffer(ctx, base, 16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(direction + i);
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    // It has no direction: take forward
    if (ctx.f1.f64 == double(memory.LoadFloat(kRealZero)))
        CopyWords(memory, actor + 1324, kForward);
    else
        CopyOut(memory, actor + 1324, buffer.Address(0));
    return actor + 1324;
})

// Gives the way from one point of an actor's path to the next.
//   In:  r3 actor; r4 which step; r5 where to put it
//   Out: r3 = 1, or 0 when there is no such step
// (name unconfirmed)
H3_REPLACE_STORES(82518520, actor_path_step_vector_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), path = actor + 1836, out = ctx.r5.u32;
    int32_t step = int16_t(uint16_t(ctx.r4.u32));
    uint32_t vector = PushFrame(memory, ctx, 29, 128) + 80;
    // It has no path, or there is no such step. A step has 28 bytes
    if (memory.Load8(path) == 0 || memory.Load16(actor + 1828) != 1 || step < 0 || step >= int8_t(memory.Load8(path + 62)))
        return 0;
    uint32_t point = path + uint32_t(step) * 28 + 76;
    {
        GuestFrame buffer(ctx, base, 16);
        // The first step begins where the actor is, all others where the one before ends
        if (step == 0)
            Call(ctx, base, sub_820B8188, actor + 856, point, buffer.Address(0));
        else
            Call(ctx, base, sub_820C4E80, point - 28, point, buffer.Address(0));
        CopyOut(memory, vector, buffer.Address(0));
    }
    uint32_t unit = memory.Load32(actor + 20);
    if (unit != kNone)
    {
        uint32_t data = ObjectData(memory, ctx, unit);
        uint32_t kind = memory.Load32(data + uint32_t(int32_t(int16_t(memory.Load16(data + 358)))));
        // Only those that fly go up or down
        if (kind != 7 && kind != 8)
            memory.Store32(vector + 8, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    }
    CopyWords(memory, out, vector);
    return 1;
})

// Gives where a small creature wants to go.
//   In:  r4 creature; r5 where to put forward; r6 where to put up
//   Out: r3 = 1, or 0 when it doesn't want to go anywhere
// (name unconfirmed)
H3_REPLACE_STORES(82526308, creature_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t object = ctx.r4.u32, outForward = ctx.r5.u32, outUp = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 160);
    uint32_t data = ObjectData(memory, ctx, object), found = 0;
    uint32_t block = memory.Load32(data + 368) == 0 ? data + uint32_t(int32_t(int16_t(memory.Load16(data + 374)))) : 0;
    uint32_t order = block + 40;
    // 2 is an order that says how it is meant to look
    if (memory.Load16(block + 44) == 2)
    {
        uint16_t flags = memory.Load16(order + 6);
        // It has a direction
        if ((flags & 4) != 0)
        {
            CopyWords(memory, outForward, order + 12);
            found = 1;
        }
        // It has a place to go to: work out the direction from where it is
        else if ((flags & 0x200) != 0)
        {
            GuestFrame buffer(ctx, base, 32);
            // Where is it now?
            Call(ctx, base, sub_8209A080, object, buffer.Address(0));
            CopyOut(memory, frame + 96, buffer.Address(0));
            // The way from there to where it was ordered to go, 1 long
            Call(ctx, base, sub_820B8188, buffer.Address(0), order + 8, buffer.Address(16));
            Call(ctx, base, sub_8209B308, buffer.Address(16));
            CopyOut(memory, frame + 80, buffer.Address(16));
            if (std::isnan(ctx.f1.f64))
                return std::nullopt;
            // It isn't there already: then that is the direction
            if (ctx.f1.f64 > double(memory.LoadFloat(kRealZero)))
            {
                CopyWords(memory, outForward, frame + 80);
                found = 1;
            }
        }
    }
    CopyWords(memory, outUp, found != 0 ? kForward : kZeroVector);
    return found;
})

// Lets the AI come closer to a unit, or stops that. There is a list of eight units that the AI knows by number; this
// sets how near it should come, and for how long.
//   In:  r3 unit; r4 1 on, 0 off; f1 how near (a distance); f2 for how many seconds, 0 for ever
//   Out: r3 = 1, or 0 when the unit has no place in the list
// (name from the script function ai_bring_forward, which calls it)
H3_REPLACE_STORES(824FF018, ai_bring_forward_to_unit, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals), slot = 0;
    // There are eight places
    while (slot < 8 && objects::Load32(globals + slot * 16 + 1020) != ctx.r3.u32)
        slot++;
    // It isn't in any of the eight
    if (slot == 8)
        return 0;
    StoreOverlay memory(stores);
    uint32_t at = globals + slot * 16;
    // Turn it off: only take the flag away
    if ((ctx.r4.u32 & 0xFF) == 0)
    {
        memory.Store16(at + 1028, uint16_t(memory.Load16(at + 1028) & ~2));
        return 1;
    }
    if (ppc::FlushModeOn() || std::isnan(ctx.f2.f64))
        return std::nullopt;
    // No time given: for ever
    int32_t ticks = -1;
    if (ctx.f2.f64 > double(memory.LoadFloat(kRealZero)))
    {
        // Seconds times ticks per second, plus a half to round to the nearest
        int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
        Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(rate)));
        ticks = objects::TruncateToInt32(Single(Single(double(rate)) * ctx.f2.f64 + double(memory.LoadFloat(kRealHalf))));
        memory.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
        ticks = int16_t(uint16_t(ticks));
    }
    int32_t left = int16_t(memory.Load16(at + 1030));
    // The longer time counts. -1 is for ever
    if (ticks == -1 || (left != -1 && left < ticks))
        memory.Store16(at + 1030, uint16_t(ticks));
    memory.Store32(at + 1032, SingleBits(ctx.f1.f64));
    memory.Store16(at + 1028, uint16_t(memory.Load16(at + 1028) | 2));
    return 1;
})

// Gives how far an actor can jump, in metres, probably: by its character, or by its body's definition.
//   In:  r3 actor; r4 where to put whether it can jump any distance, or 0
//   Out: f1
// (name unconfirmed)
H3_REPLACE_STORES_FLOAT(825172F8, actor_jump_distance_get, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), out = ctx.r4.u32;
    PushFrame(memory, ctx, 32, 96);
    uint32_t data = ObjectData(memory, ctx, memory.Load32(actor + 20));
    uint32_t properties = Call(ctx, base, sub_820AE150, memory.Load32(actor + 92));
    if (out != 0)
        memory.Store8(out, 0);
    int32_t count = properties != 0 ? int16_t(memory.Load16(properties + 26)) : 0;
    // The character doesn't say it
    if (count <= 0)
    {
        if (memory.Load8(data + 154) != 0)
            return memory.LoadFloat(kRealThreeHalves);
        return memory.LoadFloat(objects::RawTagAddress(memory.Load32(data)) + 792);
    }
    if (out != 0)
        memory.Store8(out, count >= 7 ? 1 : 0);
    // 1 to 6 are steps; the game's globals have a number for each
    uint32_t globals = memory.Load32(kGlobalsPointer), index = uint32_t(count < 6 ? count : 6) - 1;
    if (globals == 0 || int32_t(memory.Load32(globals + 200)) <= 0)
        return memory.LoadFloat(kRealZero);
    return memory.LoadFloat(memory.Load32(globals + 204) + (index + 37) * 4);
})

namespace
{
    // Lets an actor aim in a direction, given as an angle. The cosine and sine of the angle are the direction.
    // False: let the original function handle it
    bool FiringDirectionSet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t vector, uint32_t actor, uint32_t angle)
    {
        double value = double(memory.LoadFloat(angle));
        GuestFrame buffer(ctx, base, 16);
        // Cosine and sine turn the angle into a direction. The first function gives the cosine...
        ctx.f1.f64 = value;
        Call(ctx, base, sub_82081428);
        h3::GuestRef<uint32_t>(buffer.Address(0)) = SingleBits(ctx.f1.f64);
        // ... the second the sine
        ctx.f1.f64 = value;
        Call(ctx, base, sub_82081358);
        h3::GuestRef<uint32_t>(buffer.Address(4)) = SingleBits(ctx.f1.f64);
        h3::GuestRef<uint32_t>(buffer.Address(8)) = objects::FloatRegisterBits(memory.Load32(kRealZero));
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        if (std::isnan(ctx.f1.f64))
            return false;
        CopyOut(memory, vector, buffer.Address(0));
        // It has no direction
        if (!(ctx.f1.f64 > double(memory.LoadFloat(kRealZero))))
            return true;
        // Shoot into this direction
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 5);
        CopyWords(memory, actor + 1520, vector);
        memory.Store8(actor + 1567, 1);
        return true;
    }
}

// Where an actor looks and shoots on its way to a vehicle: at its enemy, where it goes, or at the vehicle.
//   In:  r3 actor {+1360 the vehicle}; r4 the behavior's state {+36 angle, +44 1 when the angle is used}
//   Out: r3 is what the last function left
// (name from the game's own list of behaviors: "enter_vehicle")
H3_REPLACE_STORES(8253EBA0, behavior_enter_vehicle_act, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    Store64(memory, ctx.r1.u32 - 72, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 25, 176) + 80;
    uint32_t result = Call(ctx, base, sub_820B48C8, memory.Load32(actor + 1360), 0u, 0u);
    // Into a certain direction
    if (memory.Load8(state + 44) != 0)
    {
        if (!FiringDirectionSet(memory, ctx, base, vector, actor, state + 36))
            return std::nullopt;
        result = vector;
    }
    // In a fight, and on foot: at its target
    else if (int16_t(memory.Load16(actor + 770)) >= 7 && result == kNone)
    {
        memory.Store32(actor + 1516, 2);
        memory.Store16(actor + 1512, 4);
    }
    // Else where it goes
    else if (memory.Load8(actor + 1836) != 0)
    {
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 0);
    }
    // And it looks at that object
    uint32_t target = memory.Load32(actor + 1360);
    memory.Store16(actor + 1536, 2);
    memory.Store32(actor + 1540, 7);
    memory.Store32(actor + 1544, target);
    memory.Store8(actor + 1636, 1);
    memory.Store32(actor + 1572, 138);
    memory.Store8(actor + 1630, 1);
    return result;
})

// Where an actor shoots that is stuck somewhere and gets out of there.
//   In:  r3 actor; r4 the behavior's state {+36 flags: 0x20 for a certain angle, +40 the angle}
//   Out: r3 is what the last function left
// (name from the game's own list of behaviors: "cure_isolation")
H3_REPLACE_STORES(825479B0, behavior_cure_isolation_act, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    // Find the actor (2,700 bytes each)
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    Store64(memory, ctx.r1.u32 - 40, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 29, 144) + 80;
    // The order brings its own direction: use that
    if ((memory.Load32(state + 36) & 0x20) != 0)
    {
        if (!FiringDirectionSet(memory, ctx, base, vector, actor, state + 40))
            return std::nullopt;
        return vector;
    }
    // Else it needs a target
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == kNone)
        return index;
    // Is its target somebody whom it sees?
    int32_t kind = int8_t(memory.Load8(Element(memory, ctx, tls::kPropReferences, reference, 60) + 28));
    if (kind < 1 || kind > 2)
        return index;
    uint32_t result = Call(ctx, base, sub_820B4560, index);
    // It can shoot: let the original function handle it
    if ((result & 0xFF) != 0)
        return std::nullopt;
    return result;
})

// Works out in which direction a vehicle should steer next: towards where it wants to go, but neither too far nor too
// fast.
//   In:  r3 actor; r4 vehicle; r5 where the vehicle looks; r10 where to put the angle; on the stack: where to put the
//        direction; f1 and f2 how far it should turn; f3 how much more than usual is allowed; f4 how far it turns now
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820CA9F8, actor_turn_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, vehicle = ctx.r4.u32, forward = ctx.r5.u32, outAngle = ctx.r10.u32, out = memory.Load32(sp + 84);
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    PushFrame(memory, ctx, 28, 144);
    // What the character says about driving
    uint32_t properties =
        Call(ctx, base, sub_820B6668, ctx.r3.u32, memory.Load32(ObjectData(memory, ctx, vehicle)));
    if (properties == 0)
        return std::nullopt;  // the original reads through null
    double zero = real(kRealZero), radians = real(kRadians), scale = ctx.f3.f64, current = ctx.f4.f64;
    double turn = Single(ctx.f1.f64 + ctx.f2.f64), gain = real(properties + 72);
    double most = real(properties + 64), step = real(properties + 68);
    if (std::isnan(turn) || std::isnan(gain) || std::isnan(most) || std::isnan(step) || std::isnan(scale) || std::isnan(current))
        return std::nullopt;
    // Between -limit and limit
    auto clamp = [](double value, double limit) {
        double raised = value > -limit ? value : -limit;
        return !(raised < limit) ? limit : raised;
    };
    if (gain > zero)
        turn = Single(gain * turn);
    // The most it may turn: from degrees to radians, or a quarter turn
    most = most > zero ? Single(most * radians) : real(kQuarterTurn);
    if (scale > zero)
        most = Single(most * scale);
    // From there to how far it turns now
    turn = Single(clamp(turn, most) - current);
    // And the most it may change at once
    if (step > zero)
    {
        if (!(Single(turn * current) < zero) && scale > zero)
            step = Single(step * scale);
        step = Single(step * radians);
    }
    else
        step = real(kMostTurn);
    double angle = Single(clamp(turn, step) + current);
    // Turn the vehicle's direction by that angle, as seen from above. Leave out how steep it is (z = 0), and make it
    // one long
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(forward);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = memory.Load32(forward + 4);
    h3::GuestRef<uint32_t>(buffer.Address(8)) = SingleBits(zero);
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    double length = ctx.f1.f64;
    if (std::isnan(length) || std::isnan(angle))
        return std::nullopt;
    // A length of 0 means that it points straight up or down: it can't be turned then
    if (length != zero)
    {
        // The cosine and the sine of the angle, then turn around "up"
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, sub_8209B278, buffer.Address(0), kUp);
    }
    // Give the direction, and the angle too when it was turned
    CopyOut(memory, out, buffer.Address(0));
    if (length == zero)
        return 0;
    memory.Store32(outAngle, SingleBits(angle));
    return 1;
})

// Lets a vehicle steer towards a direction, and remembers how far it turns.
//   In:  r3 actor {+2140 how far it turned last, +2148 now}; r4 vehicle; r6 where the vehicle looks; r7 where it
//        should go; r8 where to put the direction; f1 an additional turn
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(8256CFB0, actor_steer_toward, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32, vehicle = ctx.r4.u32, forward = ctx.r6.u32, wanted = ctx.r7.u32, out = ctx.r8.u32;
    uint32_t sp = ctx.r1.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    double turn = ctx.f1.f64, zero = double(memory.LoadFloat(kRealZero));
    Store64(memory, sp - 72, ctx.f30.u64);
    Store64(memory, sp - 64, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 26, 160);
    // The angle between where it looks and where it should go
    Call(ctx, base, sub_820BB210, forward, wanted);
    memory.Store32(frame + 84, out);
    // The called function has more arguments than registers. The ninth one goes on the stack, so make room for it
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = buffer.Address(16);
    ctx.f2.f64 = turn;
    ctx.f3.f64 = zero;
    ctx.f4.f64 = double(memory.LoadFloat(actor + 2140));
    ctx.r10.u64 = buffer.Address(8);
    uint32_t result = Call(ctx, base, sub_820CA9F8, index, vehicle, forward);
    // There is none: straight on
    if ((result & 0xFF) == 0)
    {
        memory.Store32(actor + 2148, SingleBits(zero));
        CopyWords(memory, out, forward);
        return result;
    }
    memory.Store32(actor + 2148, objects::Load32(buffer.Address(8)));
    CopyOut(memory, out, buffer.Address(16));
    return result;
})

// Tells a unit which special place it goes through with a step of its path: where to climb or to jump.
//   In:  r3 actor; r4 step
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(82515638, actor_path_step_unit_set, {
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, result, 2700);
    uint32_t step = actor + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 28) + 1900, frame = PushFrame(memory, ctx, 31, 112);
    // Only one of kind 8 is that
    if (memory.Load16(step) != 8)
        return result;
    // It has to have a body
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == kNone)
        return result;
    // Two questions, one after the other; the first "no" ends it
    result = Call(ctx, base, sub_8256A038, step + 8);
    if ((result & 0xFF) == 0)
        return result;
    result = Call(ctx, base, sub_820B36B8, step + 4);
    if ((result & 0xFF) == 0)
        return result;
    result = Call(ctx, base, sub_8209E680, uint32_t(memory.Load16(step + 8)));
    // The place in the map of ways
    uint32_t point = memory.Load32(result + 76) + uint32_t(int32_t(int16_t(memory.Load16(step + 10))) * 20);
    uint32_t data = ObjectData(memory, ctx, unit), flags = memory.Load32(data + 1024);
    // It leads nowhere now
    if ((memory.Load32(point + 8) & 1) == 0)
    {
        memory.Store32(data + 1024, flags & ~1u);
        memory.Store16(data + 1028, 0xFFFF);
        memory.Store16(data + 1030, 0xFFFF);
        return result;
    }
    uint32_t next = memory.Load32(point + 4) & 0xFFFF;
    // Upper half: part of the level; lower half: which place
    uint32_t value = next != 0xFFFF ? uint32_t(memory.Load16(step + 8)) << 16 | next : kNone;
    memory.Store16(frame + 80, uint16_t(value >> 16));
    memory.Store16(frame + 82, uint16_t(value));
    memory.Store32(data + 1024, flags | 1);
    memory.Store32(data + 1028, value);
    return result;
})

// Gives which way is "up" at a firing position.
//   In:  r3 firing position {+12 reference frame, +16 flags, +28 two angles}; r4 where to put it
//   Out: r3 = 1, or 0 when the thing it is on is gone
// (name unconfirmed)
H3_REPLACE_STORES(8256A6B8, firing_point_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 30, 128);
    // Straight up
    if ((memory.Load16(point + 16) & 0x80) != 0)
    {
        CopyWords(memory, out, kUp);
        return 1;
    }
    GuestFrame buffer(ctx, base, 32);
    // From two angles to a direction, as seen from what it is on; then turn it with that
    Call(ctx, base, sub_820995C8, buffer.Address(0), point + 28);
    CopyOut(memory, frame + 80, buffer.Address(0));
    uint32_t result = Call(ctx, base, sub_820CEBD8, uint32_t(memory.Load16(point + 12)), buffer.Address(0), buffer.Address(16));
    CopyOut(memory, out, buffer.Address(16));
    return result;
})

// Whether an actor in a vehicle stays in cover. If its enemy is too far away for long enough, or it is almost where it
// wanted to go, that is over.
//   In:  r3 actor {+904 vehicle, +1196 enemy}; r4 the behavior's state {+36 it has a way, +38 for how many ticks the enemy
//        has been too far away}
//   Out: r3 = -2 (go on), -1 (over), or -3 (over, and what contains it, too)
// (name from the game's own list of behaviors: "vehicle_cover")
H3_REPLACE_STORES(82531798, behavior_vehicle_cover_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    // The vehicle that the actor drives
    uint32_t frame = PushFrame(memory, ctx, 24, 160), vehicle = memory.Load32(actor + 904);
    if (vehicle == kNone)
        return kNone;
    // What does its character say about driving this vehicle?
    uint32_t properties = Call(ctx, base, sub_820B6668, index, memory.Load32(ObjectData(memory, ctx, vehicle)));
    // Who is its enemy?
    uint32_t target = memory.Load32(actor + 1196);
    if (target == kNone || properties == 0)
        return kNone;
    // How far away is too far, for how long that is allowed, and how far away the target is now
    double range = real(properties + 176), longest = real(properties + 180);
    double distance = real(Element(memory, ctx, tls::kPropReferences, target, 60) + 52);
    if (std::isnan(range) || std::isnan(distance) || std::isnan(longest))
        return std::nullopt;
    // The character doesn't say how far is too far: 20
    if (!(range > real(kRealZero)))
        range = real(kRealTwenty);
    // Count while it is too far away
    uint32_t ticks = distance > range ? (memory.Load16(state + 38) + 1) & 0xFFFF : 0;
    memory.Store16(state + 38, uint16_t(ticks));
    // It is on its way to a place: is it almost there?
    if (memory.Load8(state + 36) != 0)
    {
        Call(ctx, base, sub_82518400, index, kNone);
        double left = ctx.f1.f64;
        Call(ctx, base, sub_820B7EB8, index);
        double near = Single(ctx.f1.f64 * real(kRealTwo));
        if (std::isnan(left) || std::isnan(near))
            return std::nullopt;
        if (left < near)
            return uint32_t(-3);
    }
    // Ticks times seconds per tick
    int32_t count = int16_t(uint16_t(ticks));
    Store64(memory, frame + 80, uint64_t(int64_t(count)));
    double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(count)));
    return seconds > longest ? uint32_t(-3) : uint32_t(-2);
})

// Notes which characters a squad can have, so that what they need is loaded in time.
//   In:  r3 list {8 bytes each, 30 at most, +240 how many}; r4 squad; r5 fire team
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8256E590, squad_spawn_characters_add, {
    constexpr uint32_t kWantedKinds = 0x828A1ECC;  // which parts of the level are loaded: a bit for each
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, sp = ctx.r1.u32, scenario = memory.Load32(kScenario);
    int32_t squad = int16_t(uint16_t(ctx.r4.u32)), group = int16_t(uint16_t(ctx.r5.u32));
    auto count = [&] { return int32_t(int16_t(memory.Load16(list + 240))); };
    // The original leaves its registers on the stack; so do we
    cseries::SaveRegisters(memory, ctx, 26);
    // It is full, or there is no such squad
    if (count() >= 30 || squad < 0 || squad >= int32_t(memory.Load32(scenario + 920)) || group < 0)
        return list;
    // The squad (64 bytes each), and the group in it (108 bytes each)
    uint32_t squadAt = memory.Load32(scenario + 924) + uint32_t(squad) * 64;
    if (group >= int32_t(memory.Load32(squadAt + 52)))
        return list;
    uint32_t groupAt = memory.Load32(squadAt + 56) + uint32_t(group) * 108, seen[2] = { 0, 0 };
    // Two words with one bit for each character: which have been seen already?
    Store64(memory, sp - 64, 0);
    int32_t wanted = int16_t(uint16_t(memory.Load32(kWantedKinds)));
    for (int32_t i = 0; i < int32_t(memory.Load32(groupAt + 96)); i++)
    {
        if (i >= 0x7FFF)
            return std::nullopt;
        // Which character, and which part of the level it needs
        uint32_t entry = memory.Load32(groupAt + 100) + uint32_t(i) * 8, kind = memory.Load16(entry + 4);
        int32_t character = int16_t(memory.Load16(entry));
        if (character < 0 || character >= 64)
            return std::nullopt;  // the original's bits are past its 8 bytes
        // One bit for each that was seen. >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t word = uint32_t(character) >> 5, bit = 1u << (character & 31);
        if ((seen[word] & bit) != 0)
            continue;
        seen[word] |= bit;
        memory.Store32(sp - 64 + word * 4, seen[word]);
        // It is in the list already
        for (int32_t j = 0; j < count(); j++)
            if (int16_t(memory.Load16(list + uint32_t(j) * 8 + 2)) == character && memory.Load16(list + uint32_t(j) * 8) == kind)
                return list;
        // Is its part of the level loaded? Then add each of its variants
        uint32_t palette = memory.Load32(scenario + 972);
        if ((kind & 63) >= 32 || (uint32_t(wanted) & (1u << (kind & 31))) == 0 || int32_t(memory.Load32(scenario + 968)) <= 0
            || palette == 0 || character >= int32_t(memory.Load32(palette + 60)))
            continue;
        // How many variants does this character have?
        int32_t variants = int32_t(memory.Load32(memory.Load32(palette + 64) + uint32_t(character) * 12));
        for (int32_t k = 0; k < variants; k++)
        {
            // Add it to the end of the list (8 bytes each)
            uint32_t to = list + uint32_t(count()) * 8;
            memory.Store16(to + 2, uint16_t(character));
            memory.Store16(to, uint16_t(kind));
            memory.Store16(to + 4, uint16_t(k));
            memory.Store16(to + 6, 0);
            // The list has room for 30
            memory.Store16(list + 240, uint16_t(count() + 1));
            if (count() >= 30)
                return list;
        }
    }
    return list;
})

// Whether a swarm (many small creatures that one actor leads) goes on scattering. It does as long as one of the
// creatures is near the target, and for some time after that.
//   In:  r3 actor {+24 swarm, +1196 target}; r4 the behavior's state {+36 1 when none was near any more, +38 since how
//        many ticks}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "scatter")
H3_REPLACE_STORES(82570778, behavior_scatter_check, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    // It needs a target, and it has to lead a swarm
    uint32_t frame = PushFrame(memory, ctx, 26, 144), target = memory.Load32(actor + 1196), squad = memory.Load32(actor + 24);
    constexpr uint32_t kGoOn = uint32_t(-2);
    if (target == kNone || squad == kNone)
        return kNone;
    // And its character has to say how a swarm behaves
    uint32_t properties = Call(ctx, base, sub_82518F20, index);
    if (properties == 0)
        return kNone;
    // With this flag there is no waiting: go on
    if ((memory.Load32(actor + 816) & 0x100000) != 0)
        return kGoOn;
    // None was near any more: how long ago? Ticks times seconds per tick
    if (memory.Load8(state + 36) != 0)
    {
        int32_t ticks = int16_t(uint16_t(memory.Load16(state + 38) + 1));
        memory.Store16(state + 38, uint16_t(ticks));
        Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
        double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(ticks)));
        return seconds < real(properties + 8) ? kGoOn : kNone;
    }
    // Where the target is
    uint32_t position = Call(ctx, base, sub_820BF508, target);
    // Three quarters of the distance from which on it scatters
    double range = Single(real(properties + 4) * real(kThreeQuarters));
    const double at[3] = { real(position + 4), real(position + 8), real(position + 12) };
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(memory.Load32(objects::TlsSlot(ctx, 292) + 68) + (squad & 0xFFFF) * 52 + 24);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = kNone;
    bool near = false;
    for (uint32_t steps = 0; !near; steps++)
    {
        // Go through the creatures
        uint32_t member = Call(ctx, base, sub_82528238, buffer.Address(0));
        if (member == 0)
            break;
        if (steps > 0x1000)
            return std::nullopt;
        uint32_t point = member + uint32_t(int32_t(int16_t(memory.Load16(member + 374))));
        if (memory.Load32(member + 368) != 0 || point == 0)
            continue;
        // By Pythagoras
        double x = Single(at[0] - real(point + 20)), y = Single(at[1] - real(point + 24)), z = Single(at[2] - real(point + 28));
        double square = Single(y * y + Single(x * x + Single(z * z)));
        if (std::isnan(square) || std::isnan(range))
            return std::nullopt;
        near = Single(std::sqrt(square)) < range;
    }
    memory.Store32(frame + 80, objects::Load32(buffer.Address(0)));
    memory.Store32(frame + 84, objects::Load32(buffer.Address(4)));
    // None is near: from now on the time counts
    if (!near)
        memory.Store8(state + 36, 1);
    return kGoOn;
})

// Has a flood creature that is a tank walk when it is near its goal and run otherwise, and lets it hold up its arms for a
// while when it was hit hard.
//   In:  r3 actor {+1012 how much it is under fire, +1150 for how many ticks it still protects itself}
//   Out: r3 = NONE
// (name from the game's own list of behaviors: "tank_throttle_control")
H3_REPLACE_STORES(82573CA0, impulse_tank_throttle_control, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, index, 2700), frame = PushFrame(memory, ctx, 28, 128);
    uint32_t properties = Call(ctx, base, sub_82518ED8, memory.Load32(actor + 92)), flags = memory.Load32(actor + 1720);
    int32_t held = int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, index, behaviors::kPerimeter)));
    double zero = real(kRealZero);
    // What the character says, or a usual value
    auto setting = [&](uint32_t offset, uint32_t standard) {
        double value = real(properties + offset);
        return value > zero ? value : real(standard);
    };
    bool mode = false;
    if (held == -1 && properties != 0 && memory.Load8(actor + 1836) != 0 && memory.Load16(actor + 1828) == 1
        && memory.Load32(actor + 1196) != kNone)
    {
        Call(ctx, base, sub_820B7FD8, actor + 1856, actor + 856);
        double distance = Single(std::sqrt(ctx.f1.f64));
        if (std::isnan(distance))
            return std::nullopt;
        // It begins to walk when it is near, and only stops when it is a good deal farther away: so it doesn't change all
        // the time
        mode = (flags >> 31) != 0 ? !(distance > setting(128, kRealFive)) : distance < setting(132, kRealThree);
        memory.Store8(actor + 1624, mode ? 1 : 0);
    }
    memory.Store32(actor + 1720, mode ? flags | 0x80000000 : flags & 0x7FFFFFFF);
    // Protect itself? Not without enough damage
    if (properties == 0 || !(real(actor + 1012) > setting(136, kRealFifth)))
        return kNone;
    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    int32_t ticks = objects::TruncateToInt32(Single(Single(double(rate)) * setting(140, kRealThree) + real(kRealHalf)));
    memory.Store32(frame + 80, uint32_t(ticks));
    memory.Store32(frame + 84, uint32_t(rate));
    memory.Store16(actor + 1150, uint16_t(ticks));
    return kNone;
})
