// Actor target and position writers over read-only callees (docs/
// ROADMAP.md 6.4 simulation, AI; addresses 8252-8255): what a target
// handle names, a charge flag from the target's distance, scores of firing
// positions far from the squad's leader, a push away from an object,
// decompiled as H3_REPLACE_STORES (replace.h). The callees store only to
// their stack or an output given in a GuestFrame (read back into recorded
// stores); they are called (guest_call.h). Frames are recorded
// (cseries/call_frame.h). Float natives decline when the host is in flush
// mode and on NaN inputs. Reads that follow a store go through a
// StoreOverlay. Names are guesses ("name unconfirmed").

#include "cseries/call_frame.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "game/network_notify.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820AF9F0);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820AFB40);  // actor_get_current_weapon_properties
PPC_EXTERN_FUNC(sub_820ADCF0);
PPC_EXTERN_FUNC(sub_820CB800);  // squad_get_task_state_word (its leader)
PPC_EXTERN_FUNC(sub_8211E1F8);  // actor_look_point_get
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820C1510);  // a script condition
PPC_EXTERN_FUNC(sub_820E9A90);
PPC_EXTERN_FUNC(sub_820AE150);
PPC_EXTERN_FUNC(sub_820B8188);  // point_to_marker_point_vector
PPC_EXTERN_FUNC(sub_820C4E80);  // marker_points_vector
PPC_EXTERN_FUNC(sub_82081358);  // sine (hooked)
PPC_EXTERN_FUNC(sub_82081428);  // cosine (hooked)
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_820B48C8);  // the vehicle an object is in
PPC_EXTERN_FUNC(sub_820B4560);
PPC_EXTERN_FUNC(sub_820BB210);  // the angle between two directions in the plane
PPC_EXTERN_FUNC(sub_82518400);  // how far an actor's vehicle is from its point
PPC_EXTERN_FUNC(sub_820B7EB8);  // how near it has to come
PPC_EXTERN_FUNC(sub_82518F20);  // the actor's properties of a kind
PPC_EXTERN_FUNC(sub_82518ED8);
PPC_EXTERN_FUNC(sub_820BF508);  // a prop reference's position record
PPC_EXTERN_FUNC(sub_82528238);  // an object iterator's next
PPC_EXTERN_FUNC(sub_820AE5E0);
PPC_EXTERN_FUNC(sub_820B7FD8);  // the squared distance of two positions
PPC_EXTERN_FUNC(sub_820CA9F8);  // actor_turn_direction_get
PPC_EXTERN_FUNC(sub_8256A038);
PPC_EXTERN_FUNC(sub_820B36B8);
PPC_EXTERN_FUNC(sub_8209E680);
PPC_EXTERN_FUNC(sub_820995C8);  // a unit vector from two angles
PPC_EXTERN_FUNC(sub_820CEBD8);  // a vector out of a marker's space
PPC_EXTERN_FUNC(sub_820B0178);  // whether a squad's task still holds

namespace
{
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
    // lis -32254 (0x82020000) + 9500: 0.0, - 800 1.0, + 7612 2.0, + 16228;
    // lis -32253 (0x82030000) + 10496: 20.0.
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kLeaderDistance = 0x82026480;
    constexpr uint32_t kRealTwenty = 0x82032900;
    // + 11712: 0.5, + 9500 + 16232: 1.5; lis -32252 (0x82040000) - 21872 the
    // zero vector, - 21812 (1, 0, 0); lis -32131 - 2556 the globals tag.
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealThreeHalves = 0x82026484;
    constexpr uint32_t kZeroVector = 0x8203AA90;
    constexpr uint32_t kForward = 0x8203AACC;
    constexpr uint32_t kGlobalsPointer = 0x827CF604;
    constexpr uint32_t kScenario = 0x827CFF08;  // lis -32131 (0x827D0000) - 248

    // lis -32254 (0x82020000) + 18888 and + 1548 from it; lis -32256 + 2704;
    // lis -32252 - 21788 (0, 0, 1).
    constexpr uint32_t kMostTurn = 0x820249C8;
    constexpr uint32_t kRadians = 0x82024FD4;
    constexpr uint32_t kQuarterTurn = 0x82000A90;
    constexpr uint32_t kUp = 0x8203AAE4;

    // lis -32254 (0x82020000) + 11028 0.75, + 17108 3.0, + 16996 5.0; lis
    // -32253 + 14428 0.2.
    constexpr uint32_t kThreeQuarters = 0x82022B14;
    constexpr uint32_t kRealThree = 0x820242D4;
    constexpr uint32_t kRealFive = 0x82024264;
    constexpr uint32_t kRealFifth = 0x8203385C;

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
    // An output in a GuestFrame, read from memory itself: the frame's
    // addresses can overlap the recorded stack stores the overlay shows.
    void CopyOut(StoreOverlay& memory, uint32_t to, uint32_t buffer)
    {
        for (uint32_t i = 0; i < 12; i += 4)
            memory.Store32(to + i, objects::Load32(buffer + i));
    }
}

// target_get_position(s16 r3 kind, r4 handle, r5 out object, r6 out
// position, r7 out facing) -> bool: 1 an object (its origin, +32), 2 a
// prop reference (its prop's +4 / +56, object +16), 3 an actor (+856 /
// +844, unit +20); else the object is NONE. LR and the 96-byte frame
// recorded (name unconfirmed).
H3_REPLACE_STORES(825251D8, target_get_position, {
    StoreOverlay memory(stores);
    uint32_t handle = ctx.r4.u32, outObject = ctx.r5.u32, outPosition = ctx.r6.u32, outFacing = ctx.r7.u32;
    int32_t kind = int16_t(uint16_t(ctx.r3.u32));
    PushFrame(memory, ctx, 32, 96);
    memory.Store32(outObject, kNone);
    if (handle == kNone || kind < 1 || kind > 3)
        return 0;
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
        uint32_t actor = Element(memory, ctx, tls::kActors, handle, 2700);
        object = memory.Load32(actor + 20);
        position = actor + 856;
        facing = actor + 844;
    }
    memory.Store32(outObject, object);
    CopyWords(memory, outPosition, position);
    CopyWords(memory, outFacing, facing);
    return 1;
})

// actor_vehicle_boost_update(r3 actor) -> NONE: bytes +1628 / +1629 = a
// flag that starts (time +1400) when the vehicle's (+904) real +268 is
// above the vehicle properties' +188, lasts at least their +192 and at
// most +196 seconds, and then while the target isn't farther than the
// weapon properties' +24; 0 without properties or a target. Saves r26-r31,
// a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(8253DE50, actor_vehicle_boost_update, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, frame = PushFrame(memory, ctx, 26, 144);
    uint32_t actor = Element(memory, ctx, tls::kActors, index, 2700), data = ObjectData(memory, ctx, memory.Load32(actor + 904));
    uint32_t properties = Call(ctx, base, sub_820B6668, index, memory.Load32(data));
    uint32_t running = (memory.Load32(actor + 1720) >> 2) & 1, reference = memory.Load32(actor + 1196);
    uint32_t time = objects::TlsSlot(ctx, tls::kGameTimeGlobals), flag = running;
    if (properties == 0 || reference == kNone)
        flag = 0;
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
        int32_t ticks = int32_t(memory.Load32(time + 12) - memory.Load32(actor + 1400));
        Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
        double seconds = Single(real(time + 8) * Single(double(ticks)));
        if (seconds < real(properties + 192))
            flag = 1;
        else if (seconds > real(properties + 196))
            flag = 0;
        else if (uint32_t weapon = Call(ctx, base, sub_820AFB40, index))
            if (real(Element(memory, ctx, tls::kPropReferences, reference, 60) + 52) > real(weapon + 24))
                flag = 0;
    }
    memory.Store8(actor + 1629, uint8_t(flag));
    memory.Store8(actor + 1628, uint8_t(flag));
    return kNone;
})

// firing_positions_leader_score(r3 actor, r4 state, s16 r5 count, r6
// positions (136 bytes)): on foot (+904 NONE), with state u16 +2012 1 or 2
// and follow properties (sub_820ADCF0 of +92) without bit 8: each position
// with byte +76 farther (in the plane) from the squad leader's point than
// the properties' +16 (or [0x82026480]) loses 20.0 of its score +92.
// Saves r29-r31, a 128-byte frame. Result: the r3 the last callee leaves
// (name unconfirmed).
H3_REPLACE_STORES(8255F030, firing_positions_leader_score, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t state = ctx.r4.u32, positions = ctx.r6.u32, frame = PushFrame(memory, ctx, 29, 128);
    int32_t count = int16_t(uint16_t(ctx.r5.u32));
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    uint32_t properties = Call(ctx, base, sub_820ADCF0, memory.Load32(actor + 92));
    uint16_t mode = memory.Load16(state + 2012);
    if (memory.Load32(actor + 904) != kNone || (properties != 0 && (memory.Load32(properties) & 0x100) != 0) ||
        (mode != 1 && mode != 2))
        return properties;
    uint32_t leader = Call(ctx, base, sub_820CB800, uint32_t(int32_t(int16_t(uint16_t(memory.Load32(actor + 48))))));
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
    double x = real(frame + 80), y = real(frame + 84), twenty = real(kRealTwenty);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t position = positions + uint32_t(i) * 136;
        if (memory.Load8(position + 76) == 0)
            continue;
        double dy = Single(y - real(position + 16)), dx = Single(x - real(position + 12));
        double distance = Single(std::sqrt(Single(dx * dx + Single(dy * dy)))), score = real(position + 92);
        if (std::isnan(distance) || std::isnan(score))
            return std::nullopt;
        if (distance > limit)
            memory.Store32(position + 92, SingleBits(Single(score - twenty)));
    }
    return result;
})

// avoidance_push_add(r3 bool only inside, r4 object, r6 point, r7 vector,
// r8 strongest, f1 radius) -> the frame's direction (frame +80): the
// vector moves away from the object's origin by 1.0 inside the radius,
// falling to 0.0 at twice it (nothing there with r3 set); the strongest
// push is kept. Saves r29-r31 and f31, a 160-byte frame (name
// unconfirmed).
H3_REPLACE_STORES(8255C938, avoidance_push_add, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    bool inside = (ctx.r3.u32 & 0xFF) != 0;
    uint32_t object = ctx.r4.u32, point = ctx.r6.u32, vector = ctx.r7.u32, strongest = ctx.r8.u32;
    double radius = ctx.f1.f64;
    Store64(memory, ctx.r1.u32 - 40, ctx.f31.u64);
    uint32_t frame = PushFrame(memory, ctx, 29, 160), direction = frame + 80;
    double length;
    {
        GuestFrame buffer(ctx, base, 16);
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
    double push = real(kRealOne);
    if (!(length < radius))
    {
        double reach = Single(radius * real(kRealTwo));
        if (inside || !(length < reach))
            return direction;
        push = Single(Single(reach - length) / radius);
        if (!(push > real(kRealZero)))
            return direction;
    }
    double before = real(strongest), moved[3];
    for (uint32_t i = 0; i < 3; i++)
        if (std::isnan(moved[i] = Single(real(direction + i * 4) * -push + real(vector + i * 4))))
            return std::nullopt;
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(vector + i * 4, SingleBits(moved[i]));
    if (push > before)
        memory.Store32(strongest, SingleBits(push));
    return direction;
})

// tls308_group_update(r3 group) -> whether it is active: each object of its
// chain (+8, next at the s16 +374 block +4) gets byte +10 of its block =
// header flag 0x1; with byte +17, u16 +24 = a bit for each condition
// (36 bytes, +32, sub_820C1510) of its scenario record (+1552, 72 bytes)
// that holds. Byte +16 = any flag or condition. LR, r30 / r31 and the
// 112-byte frame recorded (name unconfirmed).
H3_REPLACE_STORES(8255BB98, tls308_group_update, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 30, 112);
    uint32_t scenario = memory.Load32(kScenario), group = Element(memory, ctx, 308, ctx.r3.u32, 76), any = 0;
    uint32_t headers = memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68), object = memory.Load32(group + 8);
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps == 0x1000)
            return std::nullopt;
        uint32_t header = headers + (object & 0xFFFF) * 16, data = memory.Load32(header + 12);
        uint32_t block = memory.Load32(data + 368) == 1 ? data + uint32_t(int32_t(int16_t(memory.Load16(data + 374)))) : 0;
        object = block != 0 ? memory.Load32(block + 4) : kNone;
        uint32_t active = memory.Load8(header + 2) & 1;
        any |= active;
        if (block != 0)
            memory.Store8(block + 10, uint8_t(active));
    }
    if (memory.Load8(group + 17) != 0)
    {
        int32_t index = int16_t(memory.Load16(group + 2));
        memory.Store16(group + 24, 0);
        if (index >= 0 && index < int32_t(memory.Load32(scenario + 1548)))
        {
            uint32_t record = memory.Load32(scenario + 1552) + uint32_t(index) * 72;
            for (uint32_t i = 0; int32_t(i) < int32_t(memory.Load32(record + 16)); i++)
            {
                if (i == 0x7FFF)
                    return std::nullopt;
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

// actor_group_slots_expire(r3 actor) -> r3 as it came, or 1 once a slot
// was left: of the actor's four 16-byte slots (+648), those in use whose
// time (+12) has passed are cleared; one of kind 1 (+4) first leaves its
// TLS 180 element's (+8, 204 bytes) member s16 +2: +4 = NONE, u16 +8 = 1
// (82559190, inlined). Saves r26-r31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(820B6060, actor_group_slots_expire, {
    StoreOverlay memory(stores);
    PushFrame(memory, ctx, 26, 144);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), result = ctx.r3.u32;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t slot = actor + 648 + i * 16, until = memory.Load32(slot + 12);
        if (memory.Load16(slot) == 0xFFFF || memory.Load32(slot + 8) == kNone || until == kNone ||
            int32_t(until) >= int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12)))
            continue;
        if (memory.Load32(slot + 4) == 1)
        {
            uint32_t member = Element(memory, ctx, 180, memory.Load32(slot + 8), 204) +
                uint32_t(int32_t(int16_t(memory.Load16(slot + 2))) * 12);
            memory.Store32(member + 4, kNone);
            memory.Store16(member + 8, 1);
            result = 1;
        }
        memory.Store16(slot, 0xFFFF);
        memory.Store32(slot + 12, 0);
        memory.Store32(slot + 8, kNone);
        memory.Store16(slot + 2, 0xFFFF);
        memory.Store32(slot + 4, 0);
    }
    return result;
})

// actor_objective_arrival_update(r3 actor) -> the r3 it leaves: with byte
// +832: a squad (+48) whose task still holds (sub_820B0178) has its task's
// record (TLS 732, 56 bytes) stamped with the time (+20, unless set or u16
// +10 bit 11; +0 NONE: bit 11 set, +20 = NONE) (825109F8, inlined); else
// the byte is cleared. LR, r31 and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(82502E70, actor_objective_arrival_update, {
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, result, 2700);
    PushFrame(memory, ctx, 31, 96);
    if (memory.Load8(actor + 832) == 0)
        return result;
    uint32_t squad = memory.Load32(actor + 48);
    if (squad != kNone)
    {
        squad = Element(memory, ctx, tls::kSquads, squad, 176);
        result = Call(ctx, base, sub_820B0178, squad);
        if ((result & 0xFF) != 0)
        {
            uint32_t objective = memory.Load16(squad + 96);
            int32_t task = int16_t(uint16_t(memory.Load16(Element(memory, ctx, 368, objective, 10) + 2) + memory.Load16(squad + 98)));
            uint32_t record = objects::TlsSlot(ctx, 732) + uint32_t(task * 56);
            uint16_t flags = memory.Load16(record + 10);
            if (memory.Load32(record) == kNone)
            {
                memory.Store16(record + 10, flags | 2048);
                memory.Store32(record + 20, kNone);
            }
            else if ((flags & 2048) == 0 && memory.Load32(record + 20) == kNone)
                memory.Store32(record + 20, memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
            return objective;
        }
    }
    memory.Store8(actor + 832, 0);
    return result;
})

// actor_firing_position_set(r3 actor, r4 zone, r5 s16 area, r6 s16 point)
// -> r3 as the notice leaves it, NONE without a unit: u16 +56 / +58 = the
// area and point, +52 = that point's (136 bytes) +4 in the scenario's
// zones (+912); then object_changed for the unit (+20), a tail call (name
// unconfirmed).
H3_REPLACE_STORES(8254D148, actor_firing_position_set, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    uint32_t zone = memory.Load32(memory.Load32(kScenario) + 912) + ((ctx.r4.u32 << 6) & 0x003FFFC0);
    uint32_t area = memory.Load32(zone + 52) + uint32_t(int32_t(int16_t(uint16_t(ctx.r5.u32))) * 96);
    uint32_t point = memory.Load32(area + 88) + uint32_t(int32_t(int16_t(uint16_t(ctx.r6.u32))) * 136);
    uint32_t unit = memory.Load32(actor + 20), value = memory.Load32(point + 4);
    memory.Store16(actor + 56, uint16_t(ctx.r5.u32));
    memory.Store16(actor + 58, uint16_t(ctx.r6.u32));
    memory.Store32(actor + 52, value);
    if (unit == kNone)
        return unit;
    return h3::native::game::ObjectChanged(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), unit);
})

// unit_actor_damage_direction_set(r3 unit, r5 direction, f1 amount): with
// the AI running and an amount above the actor's (+364) properties' +80:
// actor +1320 = the amount, byte +1316 = 1, +1324 the direction normalized
// ((1, 0, 0) for none). LR, r31 and the 96-byte frame recorded. Result:
// the r3 the last call leaves (name unconfirmed).
H3_REPLACE_STORES(824F9FE0, unit_actor_damage_direction_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t unit = ctx.r3.u32, direction = ctx.r5.u32;
    PushFrame(memory, ctx, 31, 96);
    if (memory.Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return unit;
    uint32_t actor = memory.Load32(ObjectData(memory, ctx, unit) + 364);
    if (actor == kNone)
        return unit;
    actor = Element(memory, ctx, tls::kActors, actor, 2700);
    uint32_t properties = Call(ctx, base, sub_820E9A90, memory.Load32(actor + 92));
    double amount = ctx.f1.f64;
    if (properties == 0 || !(amount > double(memory.LoadFloat(properties + 80))))
        return properties;
    memory.Store32(actor + 1320, SingleBits(amount));
    memory.Store8(actor + 1316, 1);
    GuestFrame buffer(ctx, base, 16);
    for (uint32_t i = 0; i < 12; i += 4)
        h3::GuestRef<uint32_t>(buffer.Address(i)) = memory.Load32(direction + i);
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    if (ctx.f1.f64 == double(memory.LoadFloat(kRealZero)))
        CopyWords(memory, actor + 1324, kForward);
    else
        CopyOut(memory, actor + 1324, buffer.Address(0));
    return actor + 1324;
})

// actor_path_step_vector_get(r3 actor, r4 s16 step, r5 out) -> bool: the
// vector to that step of the actor's path (+1836, steps of 28 bytes from
// +64, s8 +62 of them) from the one before, or from the head (+856) for
// the first; flat unless the unit is of kind 7 or 8. Saves r29-r31, a
// 128-byte frame (name unconfirmed).
H3_REPLACE_STORES(82518520, actor_path_step_vector_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), path = actor + 1836, out = ctx.r5.u32;
    int32_t step = int16_t(uint16_t(ctx.r4.u32));
    uint32_t vector = PushFrame(memory, ctx, 29, 128) + 80;
    if (memory.Load8(path) == 0 || memory.Load16(actor + 1828) != 1 || step < 0 || step >= int8_t(memory.Load8(path + 62)))
        return 0;
    uint32_t point = path + uint32_t(step) * 28 + 76;
    {
        GuestFrame buffer(ctx, base, 16);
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
        if (kind != 7 && kind != 8)
            memory.Store32(vector + 8, objects::FloatRegisterBits(memory.Load32(kRealZero)));
    }
    CopyWords(memory, out, vector);
    return 1;
})

// creature_direction_get(r4 object, r5 out forward, r6 out up) -> bool: an
// object with a kind 0 block whose u16 +44 is 2: its +52 direction (flag
// 0x4 of u16 +46), or the one to its marker point (+48, flag 0x200). The
// up is (1, 0, 0), or zero without one. Saves r28-r31, a 160-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(82526308, creature_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t object = ctx.r4.u32, outForward = ctx.r5.u32, outUp = ctx.r6.u32, frame = PushFrame(memory, ctx, 28, 160);
    uint32_t data = ObjectData(memory, ctx, object), found = 0;
    uint32_t block = memory.Load32(data + 368) == 0 ? data + uint32_t(int32_t(int16_t(memory.Load16(data + 374)))) : 0;
    uint32_t order = block + 40;
    if (memory.Load16(block + 44) == 2)
    {
        uint16_t flags = memory.Load16(order + 6);
        if ((flags & 4) != 0)
        {
            CopyWords(memory, outForward, order + 12);
            found = 1;
        }
        else if ((flags & 0x200) != 0)
        {
            GuestFrame buffer(ctx, base, 32);
            Call(ctx, base, sub_8209A080, object, buffer.Address(0));
            CopyOut(memory, frame + 96, buffer.Address(0));
            Call(ctx, base, sub_820B8188, buffer.Address(0), order + 8, buffer.Address(16));
            Call(ctx, base, sub_8209B308, buffer.Address(16));
            CopyOut(memory, frame + 80, buffer.Address(16));
            if (std::isnan(ctx.f1.f64))
                return std::nullopt;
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

// ai_unit_slot_update(r3 unit, r4 bool on, f1 level, f2 seconds) -> bool
// found: the unit's slot of the AI globals' eight (+1020, 16 bytes): on:
// +1032 = the level, s16 +1030 = the time in ticks (-1 for none) when
// that is longer, u16 +1028 gets 0x2; off: loses it. Converts at -16 (name
// unconfirmed).
H3_REPLACE_STORES(824FF018, ai_unit_slot_update, {
    uint32_t globals = objects::TlsSlot(ctx, tls::kAiGlobals), slot = 0;
    while (slot < 8 && objects::Load32(globals + slot * 16 + 1020) != ctx.r3.u32)
        slot++;
    if (slot == 8)
        return 0;
    StoreOverlay memory(stores);
    uint32_t at = globals + slot * 16;
    if ((ctx.r4.u32 & 0xFF) == 0)
    {
        memory.Store16(at + 1028, uint16_t(memory.Load16(at + 1028) & ~2));
        return 1;
    }
    if (ppc::FlushModeOn() || std::isnan(ctx.f2.f64))
        return std::nullopt;
    int32_t ticks = -1;
    if (ctx.f2.f64 > double(memory.LoadFloat(kRealZero)))
    {
        int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
        Store64(memory, ctx.r1.u32 - 16, uint64_t(int64_t(rate)));
        ticks = objects::TruncateToInt32(Single(Single(double(rate)) * ctx.f2.f64 + double(memory.LoadFloat(kRealHalf))));
        memory.Store32(ctx.r1.u32 - 16, uint32_t(ticks));
        ticks = int16_t(uint16_t(ticks));
    }
    int32_t left = int16_t(memory.Load16(at + 1030));
    if (ticks == -1 || (left != -1 && left < ticks))
        memory.Store16(at + 1030, uint16_t(ticks));
    memory.Store32(at + 1032, SingleBits(ctx.f1.f64));
    memory.Store16(at + 1028, uint16_t(memory.Load16(at + 1028) | 2));
    return 1;
})

// actor_grenade_chance_get(r3 actor, r4 optional out bool) -> f1: by the
// grenade properties' (sub_820AE150 of +92) s16 +26: the globals' entry
// for 1 to 6 (+148), the out byte whether it is above 6; without one 1.5,
// or a biped's definition's +792. LR and the 96-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES_FLOAT(825172F8, actor_grenade_chance_get, {
    StoreOverlay memory(stores);
    uint32_t actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700), out = ctx.r4.u32;
    PushFrame(memory, ctx, 32, 96);
    uint32_t data = ObjectData(memory, ctx, memory.Load32(actor + 20));
    uint32_t properties = Call(ctx, base, sub_820AE150, memory.Load32(actor + 92));
    if (out != 0)
        memory.Store8(out, 0);
    int32_t count = properties != 0 ? int16_t(memory.Load16(properties + 26)) : 0;
    if (count <= 0)
    {
        if (memory.Load8(data + 154) != 0)
            return memory.LoadFloat(kRealThreeHalves);
        return memory.LoadFloat(objects::RawTagAddress(memory.Load32(data)) + 792);
    }
    if (out != 0)
        memory.Store8(out, count >= 7 ? 1 : 0);
    uint32_t globals = memory.Load32(kGlobalsPointer), index = uint32_t(count < 6 ? count : 6) - 1;
    if (globals == 0 || int32_t(memory.Load32(globals + 200)) <= 0)
        return memory.LoadFloat(kRealZero);
    return memory.LoadFloat(memory.Load32(globals + 204) + (index + 37) * 4);
})

namespace
{
    // The unit vector of an angle in the plane, as 825479B0 and 8253EBA0
    // build it (cosine, sine, 0.0, normalized) at their frame +80; into the
    // actor as a firing direction (u16 +1512 = 4, +1516 = 5, +1520, byte
    // +1567 = 1). false: decline.
    bool FiringDirectionSet(StoreOverlay& memory, PPCContext& ctx, uint8_t* base, uint32_t vector, uint32_t actor, uint32_t angle)
    {
        double value = double(memory.LoadFloat(angle));
        GuestFrame buffer(ctx, base, 16);
        ctx.f1.f64 = value;
        Call(ctx, base, sub_82081428);
        h3::GuestRef<uint32_t>(buffer.Address(0)) = SingleBits(ctx.f1.f64);
        ctx.f1.f64 = value;
        Call(ctx, base, sub_82081358);
        h3::GuestRef<uint32_t>(buffer.Address(4)) = SingleBits(ctx.f1.f64);
        h3::GuestRef<uint32_t>(buffer.Address(8)) = objects::FloatRegisterBits(memory.Load32(kRealZero));
        Call(ctx, base, sub_8209B308, buffer.Address(0));
        if (std::isnan(ctx.f1.f64))
            return false;
        CopyOut(memory, vector, buffer.Address(0));
        if (!(ctx.f1.f64 > double(memory.LoadFloat(kRealZero))))
            return true;
        memory.Store16(actor + 1512, 4);
        memory.Store32(actor + 1516, 5);
        CopyWords(memory, actor + 1520, vector);
        memory.Store8(actor + 1567, 1);
        return true;
    }
}

// actor_vehicle_firing_mode_set(r3 actor, r4 state) -> the r3 the last
// call leaves: with state byte +44 a firing direction from its angle +36;
// else, on foot and in combat (s16 +770 of 7 up), u16 +1512 = 4 and +1516 =
// 2, or with a path (byte +1836) 2 and 0. Then it looks at +1360 (u16 +1536
// = 2, +1540 = 7, +1544), bytes +1636 and +1630 = 1, +1572 = 138. Saves
// r25-r31 and f31, a 176-byte frame (name unconfirmed).
H3_REPLACE_STORES(8253EBA0, actor_vehicle_firing_mode_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, ctx.r3.u32, 2700);
    Store64(memory, ctx.r1.u32 - 72, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 25, 176) + 80;
    uint32_t result = Call(ctx, base, sub_820B48C8, memory.Load32(actor + 1360), 0u, 0u);
    if (memory.Load8(state + 44) != 0)
    {
        if (!FiringDirectionSet(memory, ctx, base, vector, actor, state + 36))
            return std::nullopt;
        result = vector;
    }
    else if (int16_t(memory.Load16(actor + 770)) >= 7 && result == kNone)
    {
        memory.Store32(actor + 1516, 2);
        memory.Store16(actor + 1512, 4);
    }
    else if (memory.Load8(actor + 1836) != 0)
    {
        memory.Store16(actor + 1512, 2);
        memory.Store32(actor + 1516, 0);
    }
    uint32_t target = memory.Load32(actor + 1360);
    memory.Store16(actor + 1536, 2);
    memory.Store32(actor + 1540, 7);
    memory.Store32(actor + 1544, target);
    memory.Store8(actor + 1636, 1);
    memory.Store32(actor + 1572, 138);
    memory.Store8(actor + 1630, 1);
    return result;
})

// actor_turn_firing_mode_set(r3 actor, r4 state) -> the r3 the last call
// leaves: with state flag 0x20 (+36) a firing direction from its angle +40;
// else a target whose prop reference s8 +28 is 1 or 2 and that can be fired
// at (sub_820B4560): the original runs (it goes on to 820BF9A8). Saves
// r29-r31 and f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(825479B0, actor_turn_firing_mode_set, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    Store64(memory, ctx.r1.u32 - 40, ctx.f31.u64);
    uint32_t vector = PushFrame(memory, ctx, 29, 144) + 80;
    if ((memory.Load32(state + 36) & 0x20) != 0)
    {
        if (!FiringDirectionSet(memory, ctx, base, vector, actor, state + 40))
            return std::nullopt;
        return vector;
    }
    uint32_t reference = memory.Load32(actor + 1196);
    if (reference == kNone)
        return index;
    int32_t kind = int8_t(memory.Load8(Element(memory, ctx, tls::kPropReferences, reference, 60) + 28));
    if (kind < 1 || kind > 2)
        return index;
    uint32_t result = Call(ctx, base, sub_820B4560, index);
    if ((result & 0xFF) != 0)
        return std::nullopt;
    return result;
})

// actor_turn_direction_get(r3 actor, r4 vehicle, r5 forward, r10 out
// angle, caller's +84 out vector, f1, f2 wanted turn, f3 scale, f4 current
// turn) -> bool: the forward's plane direction turned by an angle: f1 + f2
// (x the vehicle properties' +72), at most their +64 degrees, changing by
// at most +68 from the current one (both x the scale). Saves r28-r31, f30 /
// f31, a 144-byte frame (name unconfirmed).
H3_REPLACE_STORES(820CA9F8, actor_turn_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t sp = ctx.r1.u32, vehicle = ctx.r4.u32, forward = ctx.r5.u32, outAngle = ctx.r10.u32, out = memory.Load32(sp + 84);
    Store64(memory, sp - 56, ctx.f30.u64);
    Store64(memory, sp - 48, ctx.f31.u64);
    PushFrame(memory, ctx, 28, 144);
    uint32_t properties =
        Call(ctx, base, sub_820B6668, ctx.r3.u32, memory.Load32(ObjectData(memory, ctx, vehicle)));
    if (properties == 0)
        return std::nullopt;  // the original reads through null
    double zero = real(kRealZero), radians = real(kRadians), scale = ctx.f3.f64, current = ctx.f4.f64;
    double turn = Single(ctx.f1.f64 + ctx.f2.f64), gain = real(properties + 72);
    double most = real(properties + 64), step = real(properties + 68);
    if (std::isnan(turn) || std::isnan(gain) || std::isnan(most) || std::isnan(step) || std::isnan(scale) || std::isnan(current))
        return std::nullopt;
    auto clamp = [](double value, double limit) {
        double raised = value > -limit ? value : -limit;
        return !(raised < limit) ? limit : raised;
    };
    if (gain > zero)
        turn = Single(gain * turn);
    most = most > zero ? Single(most * radians) : real(kQuarterTurn);
    if (scale > zero)
        most = Single(most * scale);
    turn = Single(clamp(turn, most) - current);
    if (step > zero)
    {
        if (!(Single(turn * current) < zero) && scale > zero)
            step = Single(step * scale);
        step = Single(step * radians);
    }
    else
        step = real(kMostTurn);
    double angle = Single(clamp(turn, step) + current);
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(forward);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = memory.Load32(forward + 4);
    h3::GuestRef<uint32_t>(buffer.Address(8)) = SingleBits(zero);
    Call(ctx, base, sub_8209B308, buffer.Address(0));
    double length = ctx.f1.f64;
    if (std::isnan(length) || std::isnan(angle))
        return std::nullopt;
    if (length != zero)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        Call(ctx, base, sub_8209B278, buffer.Address(0), kUp);
    }
    CopyOut(memory, out, buffer.Address(0));
    if (length == zero)
        return 0;
    memory.Store32(outAngle, SingleBits(angle));
    return 1;
})

// actor_steer_toward(r3 actor, r4 vehicle, r6 forward, r7 wanted, r8 out, f1
// turn) -> bool: actor_turn_direction_get for the angle from the forward to
// the wanted direction (sub_820BB210) and the actor's last one (+2140);
// +2148 = the new angle, out = the direction; without one 0.0 and the
// forward. Saves r26-r31, f30 / f31, a 160-byte frame (name unconfirmed).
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
    Call(ctx, base, sub_820BB210, forward, wanted);
    memory.Store32(frame + 84, out);
    // The callee's ninth argument is at +84 of its caller's frame: the
    // buffer space starts at +80.
    GuestFrame buffer(ctx, base, 32);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = buffer.Address(16);
    ctx.f2.f64 = turn;
    ctx.f3.f64 = zero;
    ctx.f4.f64 = double(memory.LoadFloat(actor + 2140));
    ctx.r10.u64 = buffer.Address(8);
    uint32_t result = Call(ctx, base, sub_820CA9F8, index, vehicle, forward);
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

// actor_path_step_unit_set(r3 actor, r4 s16 step): a step of kind 8 (+1900,
// 28 bytes) that holds (sub_8256A038, sub_820B36B8): the unit (+20) gets
// the step's area and its point's +4 (20 bytes) as two u16 at data +1028
// and bit 0 of +1024, or NONE and the bit cleared when the point's +8 bit 0
// is clear. LR, r31 and the 112-byte frame recorded. Result: the r3 the
// last call leaves (name unconfirmed).
H3_REPLACE_STORES(82515638, actor_path_step_unit_set, {
    StoreOverlay memory(stores);
    uint32_t result = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, result, 2700);
    uint32_t step = actor + uint32_t(int32_t(int16_t(uint16_t(ctx.r4.u32))) * 28) + 1900, frame = PushFrame(memory, ctx, 31, 112);
    if (memory.Load16(step) != 8)
        return result;
    uint32_t unit = memory.Load32(actor + 20);
    if (unit == kNone)
        return result;
    result = Call(ctx, base, sub_8256A038, step + 8);
    if ((result & 0xFF) == 0)
        return result;
    result = Call(ctx, base, sub_820B36B8, step + 4);
    if ((result & 0xFF) == 0)
        return result;
    result = Call(ctx, base, sub_8209E680, uint32_t(memory.Load16(step + 8)));
    uint32_t point = memory.Load32(result + 76) + uint32_t(int32_t(int16_t(memory.Load16(step + 10))) * 20);
    uint32_t data = ObjectData(memory, ctx, unit), flags = memory.Load32(data + 1024);
    if ((memory.Load32(point + 8) & 1) == 0)
    {
        memory.Store32(data + 1024, flags & ~1u);
        memory.Store16(data + 1028, 0xFFFF);
        memory.Store16(data + 1030, 0xFFFF);
        return result;
    }
    uint32_t next = memory.Load32(point + 4) & 0xFFFF;
    uint32_t value = next != 0xFFFF ? uint32_t(memory.Load16(step + 8)) << 16 | next : kNone;
    memory.Store16(frame + 80, uint16_t(value >> 16));
    memory.Store16(frame + 82, uint16_t(value));
    memory.Store32(data + 1024, flags | 1);
    memory.Store32(data + 1028, value);
    return result;
})

// firing_point_direction_get(r3 point, r4 out) -> 1: (0, 0, 1) with u16 +16
// bit 7, else the direction of the angles at +28, out of the space of the
// marker u16 +12. LR, r30 / r31 and the 128-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(8256A6B8, firing_point_direction_get, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    uint32_t point = ctx.r3.u32, out = ctx.r4.u32, frame = PushFrame(memory, ctx, 30, 128);
    if ((memory.Load16(point + 16) & 0x80) != 0)
    {
        CopyWords(memory, out, kUp);
        return 1;
    }
    GuestFrame buffer(ctx, base, 32);
    Call(ctx, base, sub_820995C8, buffer.Address(0), point + 28);
    CopyOut(memory, frame + 80, buffer.Address(0));
    uint32_t result = Call(ctx, base, sub_820CEBD8, uint32_t(memory.Load16(point + 12)), buffer.Address(0), buffer.Address(16));
    CopyOut(memory, out, buffer.Address(16));
    return result;
})

// actor_vehicle_chase_update(r3 actor, r4 state) -> -1 without a vehicle
// (+904), a target (+1196) or its properties; -3 when done: near enough
// (byte +36; less than twice sub_820B7EB8) or too long too far away; else
// -2. Ticks with the target further off than the properties' +176 (20.0
// when not above 0.0) count in u16 +38, else 0; their +180 is the longest
// time. Saves r24-r31, a 160-byte frame (name unconfirmed).
H3_REPLACE_STORES(82531798, actor_vehicle_chase_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    uint32_t frame = PushFrame(memory, ctx, 24, 160), vehicle = memory.Load32(actor + 904);
    if (vehicle == kNone)
        return kNone;
    uint32_t properties = Call(ctx, base, sub_820B6668, index, memory.Load32(ObjectData(memory, ctx, vehicle)));
    uint32_t target = memory.Load32(actor + 1196);
    if (target == kNone || properties == 0)
        return kNone;
    double range = real(properties + 176), longest = real(properties + 180);
    double distance = real(Element(memory, ctx, tls::kPropReferences, target, 60) + 52);
    if (std::isnan(range) || std::isnan(distance) || std::isnan(longest))
        return std::nullopt;
    if (!(range > real(kRealZero)))
        range = real(kRealTwenty);
    uint32_t ticks = distance > range ? (memory.Load16(state + 38) + 1) & 0xFFFF : 0;
    memory.Store16(state + 38, uint16_t(ticks));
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
    int32_t count = int16_t(uint16_t(ticks));
    Store64(memory, frame + 80, uint64_t(int64_t(count)));
    double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(count)));
    return seconds > longest ? uint32_t(-3) : uint32_t(-2);
})

// squad_spawn_characters_add(r3 list, r4 s16 squad, r5 s16 group) -> r3 as
// it came: each character (s16 palette index, u16 +4 kind) of the group
// (108 bytes, +96 / +100 of 8) not seen before, of a wanted kind (bits
// [0x828A1ECC]), adds its palette entry's (12 bytes) count of 8-byte
// entries {kind, index, number, 0} to the list (at most 30, count u16
// +240); one already in the list ends it. r26-r31 and the bits seen (sp -
// 64) recorded, no frame (name unconfirmed).
H3_REPLACE_STORES(8256E590, squad_spawn_characters_add, {
    constexpr uint32_t kWantedKinds = 0x828A1ECC;
    StoreOverlay memory(stores);
    uint32_t list = ctx.r3.u32, sp = ctx.r1.u32, scenario = memory.Load32(kScenario);
    int32_t squad = int16_t(uint16_t(ctx.r4.u32)), group = int16_t(uint16_t(ctx.r5.u32));
    auto count = [&] { return int32_t(int16_t(memory.Load16(list + 240))); };
    cseries::SaveRegisters(memory, ctx, 26);
    if (count() >= 30 || squad < 0 || squad >= int32_t(memory.Load32(scenario + 920)) || group < 0)
        return list;
    uint32_t squadAt = memory.Load32(scenario + 924) + uint32_t(squad) * 64;
    if (group >= int32_t(memory.Load32(squadAt + 52)))
        return list;
    uint32_t groupAt = memory.Load32(squadAt + 56) + uint32_t(group) * 108, seen[2] = { 0, 0 };
    Store64(memory, sp - 64, 0);
    int32_t wanted = int16_t(uint16_t(memory.Load32(kWantedKinds)));
    for (int32_t i = 0; i < int32_t(memory.Load32(groupAt + 96)); i++)
    {
        if (i >= 0x7FFF)
            return std::nullopt;
        uint32_t entry = memory.Load32(groupAt + 100) + uint32_t(i) * 8, kind = memory.Load16(entry + 4);
        int32_t character = int16_t(memory.Load16(entry));
        if (character < 0 || character >= 64)
            return std::nullopt;  // the original's bits are past its 8 bytes
        uint32_t word = uint32_t(character) >> 5, bit = 1u << (character & 31);
        if ((seen[word] & bit) != 0)
            continue;
        seen[word] |= bit;
        memory.Store32(sp - 64 + word * 4, seen[word]);
        for (int32_t j = 0; j < count(); j++)
            if (int16_t(memory.Load16(list + uint32_t(j) * 8 + 2)) == character && memory.Load16(list + uint32_t(j) * 8) == kind)
                return list;
        uint32_t palette = memory.Load32(scenario + 972);
        if ((kind & 63) >= 32 || (uint32_t(wanted) & (1u << (kind & 31))) == 0 || int32_t(memory.Load32(scenario + 968)) <= 0
            || palette == 0 || character >= int32_t(memory.Load32(palette + 60)))
            continue;
        int32_t variants = int32_t(memory.Load32(memory.Load32(palette + 64) + uint32_t(character) * 12));
        for (int32_t k = 0; k < variants; k++)
        {
            uint32_t to = list + uint32_t(count()) * 8;
            memory.Store16(to + 2, uint16_t(character));
            memory.Store16(to, uint16_t(kind));
            memory.Store16(to + 4, uint16_t(k));
            memory.Store16(to + 6, 0);
            memory.Store16(list + 240, uint16_t(count() + 1));
            if (count() >= 30)
                return list;
        }
    }
    return list;
})

// actor_squad_guard_update(r3 actor, r4 state) -> NONE without a target
// (+1196), a squad (+24) or its properties, or while waiting; -2 when done
// (flag 0x100000 of +816, or after the properties' +8 seconds). It waits
// (byte +36) once one of the squad's objects is within 0.75 x their +4 of
// the target; from then on u16 +38 counts ticks. Saves r26-r31, a 144-byte
// frame (name unconfirmed).
H3_REPLACE_STORES(82570778, actor_squad_guard_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    uint32_t frame = PushFrame(memory, ctx, 26, 144), target = memory.Load32(actor + 1196), squad = memory.Load32(actor + 24);
    constexpr uint32_t kDone = uint32_t(-2);
    if (target == kNone || squad == kNone)
        return kNone;
    uint32_t properties = Call(ctx, base, sub_82518F20, index);
    if (properties == 0)
        return kNone;
    if ((memory.Load32(actor + 816) & 0x100000) != 0)
        return kDone;
    if (memory.Load8(state + 36) != 0)
    {
        int32_t ticks = int16_t(uint16_t(memory.Load16(state + 38) + 1));
        memory.Store16(state + 38, uint16_t(ticks));
        Store64(memory, frame + 80, uint64_t(int64_t(ticks)));
        double seconds = Single(real(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 8) * Single(double(ticks)));
        return seconds < real(properties + 8) ? kDone : kNone;
    }
    uint32_t position = Call(ctx, base, sub_820BF508, target);
    double range = Single(real(properties + 4) * real(kThreeQuarters));
    const double at[3] = { real(position + 4), real(position + 8), real(position + 12) };
    GuestFrame buffer(ctx, base, 16);
    h3::GuestRef<uint32_t>(buffer.Address(0)) = memory.Load32(memory.Load32(objects::TlsSlot(ctx, 292) + 68) + (squad & 0xFFFF) * 52 + 24);
    h3::GuestRef<uint32_t>(buffer.Address(4)) = kNone;
    bool near = false;
    for (uint32_t steps = 0; !near; steps++)
    {
        uint32_t member = Call(ctx, base, sub_82528238, buffer.Address(0));
        if (member == 0)
            break;
        if (steps > 0x1000)
            return std::nullopt;
        uint32_t point = member + uint32_t(int32_t(int16_t(memory.Load16(member + 374))));
        if (memory.Load32(member + 368) != 0 || point == 0)
            continue;
        double x = Single(at[0] - real(point + 20)), y = Single(at[1] - real(point + 24)), z = Single(at[2] - real(point + 28));
        double square = Single(y * y + Single(x * x + Single(z * z)));
        if (std::isnan(square) || std::isnan(range))
            return std::nullopt;
        near = Single(std::sqrt(square)) < range;
    }
    memory.Store32(frame + 80, objects::Load32(buffer.Address(0)));
    memory.Store32(frame + 84, objects::Load32(buffer.Address(4)));
    if (!near)
        memory.Store8(state + 36, 1);
    return kDone;
})

// actor_range_mode_update(r3 actor) -> NONE: flag 0x80000000 of +1720 (and
// byte +1624): at its position (byte +1836, u16 +1828 == 1) with a target,
// nearer than the properties' +132 (3.0 when not above 0.0), kept until
// further than +128 (5.0). When further from it (+1012) than +136 (0.2),
// u16 +1150 = +140 (3.0) seconds in ticks. Saves r28-r31, a 128-byte frame
// (name unconfirmed).
H3_REPLACE_STORES(82573CA0, actor_range_mode_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, actor = Element(memory, ctx, tls::kActors, index, 2700), frame = PushFrame(memory, ctx, 28, 128);
    uint32_t properties = Call(ctx, base, sub_82518ED8, memory.Load32(actor + 92)), flags = memory.Load32(actor + 1720);
    int32_t held = int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, index, 38u)));
    double zero = real(kRealZero);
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
        mode = (flags >> 31) != 0 ? !(distance > setting(128, kRealFive)) : distance < setting(132, kRealThree);
        memory.Store8(actor + 1624, mode ? 1 : 0);
    }
    memory.Store32(actor + 1720, mode ? flags | 0x80000000 : flags & 0x7FFFFFFF);
    if (properties == 0 || !(real(actor + 1012) > setting(136, kRealFifth)))
        return kNone;
    int32_t rate = int16_t(memory.Load16(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 4));
    int32_t ticks = objects::TruncateToInt32(Single(Single(double(rate)) * setting(140, kRealThree) + real(kRealHalf)));
    memory.Store32(frame + 80, uint32_t(ticks));
    memory.Store32(frame + 84, uint32_t(rate));
    memory.Store16(actor + 1150, uint16_t(ticks));
    return kNone;
})
