// Whether an actor keeps going after its target, on foot or in a vehicle.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/behavior_names.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(820AE5E0, actor_find_behavior_depth);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820AFAF0, prop_reference_get_visibility_record);
H3_GAME_FUNCTION(820B6668, actor_get_vehicle_properties);
H3_GAME_FUNCTION(820B7EB8, actor_get_destination_radius);
H3_GAME_FUNCTION(820CB3C0, actor_get_presearch_properties);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;

    constexpr uint32_t kThree = 0x820242D4;

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the console did it
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Decides whether an actor still looks for a target it has lost. After some time it may stop, when the target is too far away or enough
// others do it; after a longer time it stops anyway.
//   In:  r3 actor; r4 state of the behavior {+36 number of the shared order, +48 how important, +56 and +58 least and most ticks}
//   Out: r3 = NONE stop, -2 go on
// (name unconfirmed)
H3_REPLACE_INT(82539E68, actor_pursuit_update, {
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Actor(ctx, actor), target = Load32(data + 1196);
    // How long has it done that? The shared order knows when it began {+144}
    const uint32_t order = TlsElement(ctx, tls::kJointStates, Load32(state + 36), 204);
    const double ticks = Single(double(int32_t(Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - Load32(order + 144))));
    const uint32_t properties = Call(ctx, base, actor_get_presearch_properties, actor);

    // How many others of its group do the same, and more urgently? A group is a list: each actor knows the next one {+112}
    const auto CountOthers = [&](uint32_t first) {
        int32_t others = 0;
        for (uint32_t other = first; other != kNone; other = Load32(Actor(ctx, other) + 112))
        {
            if (Actor(ctx, other) == data)
                continue;
            const int32_t depth = int16_t(Call(ctx, base, actor_find_behavior_depth, other, behaviors::kPresearch));
            if (depth == -1)
                continue;
            // The states of its behaviors follow each other, and +628 says where each begins
            const uint32_t itsState =
                depth >= 0 && depth < 8 ? Actor(ctx, other) + SignedShort(Actor(ctx, other) + 628 + uint32_t(depth) * 2) + 116 : 0;
            if (int32_t(Load32(itsState + 48)) > int32_t(Load32(state + 48)))
                others++;
        }
        return others;
    };
    const auto Stops = [&] {
        // Characters that don't do this, no target, or too long
        if (properties == 0 || target == kNone || ticks > Single(double(int16_t(Load16(state + 58)))))
            return true;
        if (!(ticks > Single(double(int16_t(Load16(state + 56))))))
            return false;
        // How far is it to where the target was last seen? By Pythagoras
        const uint32_t known = TlsElement(ctx, tls::kPropReferences, target, 60);
        Call(ctx, base, object_get_origin, Load32(known + 16), frame.Address(0));
        const uint32_t place = Call(ctx, base, prop_reference_position, known) + 4;
        const double x = Single(Real(frame.Address(0)) - Real(place)), y = Single(Real(frame.Address(4)) - Real(place + 4)),
                     z = Single(Real(frame.Address(8)) - Real(place + 8));
        if (Single(std::sqrt(Sum(x, x, z, z, y, y))) > Real(properties + 20))
            return true;
        // The character says how many may do it at most
        const int32_t most = int16_t(Load16(properties + 36));
        const uint32_t group = Load32(data + 108);
        if (most <= 0 || group == kNone)
            return false;
        return CountOthers(Load32(TlsElement(ctx, tls::kClumps, group, 264) + 32)) >= most;
    };
    if (!Stops())
        return uint32_t(-2);
    // Note for the target that it was given up
    if (target != kNone)
        if (const uint32_t record = Call(ctx, base, prop_reference_get_visibility_record, target); record != 0)
            Store16(record, Load16(record) | 8);
    return kNone;
})

// Gives how much faster an actor's vehicle comes nearer to its target than that moves away, and whether it is still far off. For running
// somebody over, or following them.
//   In:  r3 actor {+856 position, +904 vehicle}; r4 where to put how much, or 0; r5 target
//   Out: r3 = 1 still far, else 0
// (name unconfirmed)
H3_REPLACE_INT(8252FAF8, actor_vehicle_lead_get, {
    const uint32_t actor = ctx.r3.u32, out = ctx.r4.u32, target = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kGiant = 12;  // the type of a Scarab
    const uint32_t data = Actor(ctx, actor), vehicle = Load32(data + 904), vehicleData = Data(ctx, vehicle);
    const uint32_t properties = Call(ctx, base, actor_get_vehicle_properties, actor, Load32(vehicleData));
    // What does the actor know about the target? It has a record of its own when it follows them closely, else that of its group
    const uint32_t known = TlsElement(ctx, tls::kPropReferences, target, 60), follows = Load32(known + 20);
    const uint32_t prop = TlsElement(ctx, tls::kProps, Load32(known + 12), 196);
    const uint32_t record = follows != kNone ? TlsElement(ctx, tls::kTrackings, follows, 256) + 4 : prop + 84;
    // What are they in {+68}? If in nothing, they may be a giant themselves
    uint32_t around = Load32(record + 68);
    if (const uint32_t enemy = Load32(prop + 36); around == kNone && enemy != kNone)
    {
        const uint32_t unit = Load32(Actor(ctx, enemy) + 20);
        if (unit != kNone && Load8(ObjectEntry(ctx, unit) + 3) == kGiant)
            around = unit;
    }
    // The sizes of both don't count as a part of the way
    double sizes = Real(vehicleData + 44);
    if (around != kNone)
        sizes = Single(Real(Data(ctx, around) + 44) + sizes);
    // The direction to the target, made 1 long
    Call(ctx, base, object_get_velocities, vehicle, frame.Address(16), 0u);
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(frame.Address(0) + axis, Single(Real(record + 4 + axis) - Real(data + 856 + axis)));
    Call(ctx, base, vector3d_normalize, frame.Address(0));
    // How fast does each go in that direction?
    const auto InThatDirection = [&](uint32_t velocity) {
        return Sum(Real(velocity + 4), Real(frame.Address(4)), Real(velocity + 8), Real(frame.Address(8)), Real(velocity), Real(frame.Address(0)));
    };
    const double faster = Single(InThatDirection(frame.Address(16)) - InThatDirection(record + 28));
    // So far does it get nearer in that many seconds {+152, or 1}. And what is left of the way then?
    const double ahead = Single(faster * (Real(properties + 152) > Real(kZero) ? Real(properties + 152) : Real(kOne)));
    const double left = Single(Single(Real(known + 52) - sizes) - ahead);
    // Far: three times as much as what counts as "there"
    Call(ctx, base, actor_get_destination_radius, actor);
    const bool isFar = left > Single(ctx.f1.f64 * Real(kThree));
    if (out != 0)
        StoreFloat(out, ahead);
    return isFar ? 1u : 0u;
})
