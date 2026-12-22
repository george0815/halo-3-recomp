// Whether an actor keeps going after its target, on foot or in a vehicle.
//
// These versions keep what they want to change in "stores", and it is written at the end. The functions they call can only
// write to a buffer on the stack (a GuestFrame).
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_8209CB80);  // object_get_velocities
PPC_EXTERN_FUNC(sub_820AE5E0);  // actor_find_behavior_depth
PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position
PPC_EXTERN_FUNC(sub_820AFAF0);  // prop_reference_get_visibility_record
PPC_EXTERN_FUNC(sub_820B6668);  // actor_get_vehicle_properties
PPC_EXTERN_FUNC(sub_820B7EB8);  // actor_get_destination_radius: how near an actor has to come
PPC_EXTERN_FUNC(sub_820CB3C0);  // actor_get_presearch_properties: its kind's pursuit properties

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
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealThree = 0x820242D4;  // 3.0

    uint32_t Element(const StoreOverlay& memory, const PPCContext& ctx, uint32_t slot, uint32_t index, uint32_t bytes)
    {
        return memory.Load32(objects::TlsSlot(ctx, slot) + 68) + (index & 0xFFFF) * bytes;
    }
    uint32_t ObjectHeader(const StoreOverlay& memory, const PPCContext& ctx, uint32_t object)
    {
        return memory.Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
}

// Decides whether an actor still looks for a target it has lost. After some time it may stop, when the target is too
// far away or enough others do it; after a longer time it stops anyway.
//   In:  r3 actor; r4 state of the behavior {+36 number of the shared order, +48 how important, +56 and +58 least and
//        most ticks}
//   Out: r3 = NONE stop, -2 go on
// (name unconfirmed)
H3_REPLACE_STORES(82539E68, actor_pursuit_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto half = [&](uint32_t address) { return int32_t(int16_t(memory.Load16(address))); };
    constexpr uint32_t kStop = kNone, kGoOn = uint32_t(-2);
    uint32_t index = ctx.r3.u32, state = ctx.r4.u32, actor = Element(memory, ctx, tls::kActors, index, 2700);
    uint32_t order = Element(memory, ctx, 180, memory.Load32(state + 36), 204);
    // What the original function leaves on the stack
    PushFrame(memory, ctx, 25, 160);
    // How long has it done that?
    int32_t passed = int32_t(memory.Load32(objects::TlsSlot(ctx, tls::kGameTimeGlobals) + 12) - memory.Load32(order + 144));
    double ticks = Single(double(passed));
    uint32_t properties = Call(ctx, base, sub_820CB3C0, index), target = memory.Load32(actor + 1196);
    auto decide = [&]() -> std::optional<uint32_t> {
        // Characters that don't do this, no target, or too long
        if (properties == 0 || target == kNone || ticks > double(half(state + 58)))
            return kStop;
        // Not long enough yet
        if (!(ticks > double(half(state + 56))))
            return kGoOn;
        // How far is it to where the target was last seen? By Pythagoras
        uint32_t reference = Element(memory, ctx, tls::kPropReferences, target, 60);
        GuestFrame buffer(ctx, base, 16);
        Call(ctx, base, sub_8209A080, memory.Load32(reference + 16), buffer.Address(0));
        uint32_t point = Call(ctx, base, sub_820AF9F0, reference);
        double apart[3];
        for (uint32_t i = 0; i < 3; i++)
            // How far apart, for x, y and z
            apart[i] = Single(double(objects::LoadFloat(buffer.Address(i * 4))) - real(point + 4 + i * 4));
        double square = Single(apart[2] * apart[2] + Single(apart[0] * apart[0]));
        double distance = Single(std::sqrt(Single(apart[1] * apart[1] + square)));
        if (std::isnan(distance))
            return std::nullopt;
        // Too far away
        if (distance > real(properties + 20))
            return kStop;
        // How many others of the group do the same, and more urgently? The character says how many may do it at most
        int32_t most = half(properties + 36), others = 0;
        uint32_t group = memory.Load32(actor + 108), steps = 0;
        if (most <= 0 || group == kNone)
            return kGoOn;
        // Go through all actors of the group (each knows the next one)
        for (uint32_t other = memory.Load32(Element(memory, ctx, 160, group, 264) + 32), next; other != kNone; other = next)
        {
            uint32_t element = Element(memory, ctx, tls::kActors, other, 2700);
            next = memory.Load32(element + 112);
            if (++steps > 0x1000)
                return std::nullopt;
            // Not itself
            if (element == actor)
                continue;
            // 46: this behavior. How deep is it in the actor's behaviors?
            int32_t slot = int16_t(uint16_t(Call(ctx, base, sub_820AE5E0, other, 46u)));
            if (slot == -1)
                continue;
            if (slot < 0 || slot >= 8)
                return std::nullopt;  // the original reads through null
            // Its data: they follow each other, and +628 says where each begins
            uint32_t behavior = element + uint32_t(half(element + uint32_t(slot + 314) * 2)) + 116;
            if (int32_t(memory.Load32(behavior + 48)) > int32_t(memory.Load32(state + 48)))
                others++;
        }
        return others < most ? kGoOn : kStop;
    };
    std::optional<uint32_t> result = decide();
    // Note for the target that it was given up
    if (result && *result == kStop && target != kNone)
        if (uint32_t flags = Call(ctx, base, sub_820AFAF0, target))
            memory.Store16(flags, uint16_t(memory.Load16(flags) | 8));
    return result;
})

// Gives how much faster an actor's vehicle comes nearer to its target than that moves away, and whether it is still
// far off. For running somebody over, or following them.
//   In:  r3 actor {+856 position, +904 vehicle}; r4 where to put how much, or 0; r5 target
//   Out: r3 = 1 still far, else 0
// (name unconfirmed)
H3_REPLACE_STORES(8252FAF8, actor_vehicle_lead_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    StoreOverlay memory(stores);
    auto real = [&](uint32_t address) { return double(memory.LoadFloat(address)); };
    auto at = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t index = ctx.r3.u32, out = ctx.r4.u32, target = ctx.r5.u32, sp = ctx.r1.u32;
    // What the original function leaves on the stack
    Store64(memory, sp - 112, ctx.f30.u64);
    Store64(memory, sp - 104, ctx.f31.u64);
    PushFrame(memory, ctx, 21, 224);
    uint32_t actor = Element(memory, ctx, tls::kActors, index, 2700), vehicle = memory.Load32(actor + 904);
    uint32_t data = memory.Load32(ObjectHeader(memory, ctx, vehicle) + 12);
    uint32_t properties = Call(ctx, base, sub_820B6668, index, memory.Load32(data));
    if (properties == 0)
        return std::nullopt;  // the original reads through null
    // What does the actor know about the target? Either its own or a shared record
    uint32_t reference = Element(memory, ctx, tls::kPropReferences, target, 60), known = memory.Load32(reference + 20);
    uint32_t prop = Element(memory, ctx, 144, memory.Load32(reference + 12), 196);
    uint32_t record = known != kNone ? memory.Load32(objects::TlsSlot(ctx, 360) + 68) + ((known << 8) & 0x00FFFF00) + 4 : prop + 84;
    // Both have a size. If the target drives or sits in something, that counts
    double radii = real(data + 44);
    uint32_t other = memory.Load32(record + 68), owner = memory.Load32(prop + 36);
    if (other == kNone && owner != kNone)
    {
        // 12 = giant (a Scarab): the target may be walking on it
        uint32_t unit = memory.Load32(Element(memory, ctx, tls::kActors, owner, 2700) + 20);
        if (unit != kNone && memory.Load8(ObjectHeader(memory, ctx, unit) + 3) == 12)
            other = unit;
    }
    if (other != kNone)
        radii = Single(real(memory.Load32(ObjectHeader(memory, ctx, other) + 12) + 44) + radii);
    GuestFrame buffer(ctx, base, 32);
    uint32_t way = buffer.Address(0), velocity = buffer.Address(16);
    Call(ctx, base, sub_8209CB80, vehicle, velocity, 0u);
    for (uint32_t i = 0; i < 12; i += 4)
        // The direction to the target, 1 long
        h3::GuestRef<uint32_t>(way + i) = SingleBits(Single(real(record + 4 + i) - real(actor + 856 + i)));
    Call(ctx, base, sub_8209B308, way);
    const double d[3] = { at(way), at(way + 4), at(way + 8) };
    // How fast does each go in that direction?
    double own = Single(at(velocity) * d[0] + Single(at(velocity + 8) * d[2] + Single(at(velocity + 4) * d[1])));
    double theirs = Single(real(record + 28) * d[0] + Single(real(record + 36) * d[2] + Single(real(record + 32) * d[1])));
    double scale = real(properties + 152) > real(kRealZero) ? real(properties + 152) : real(kRealOne);
    // The difference; and what is left of the way without both sizes and that
    double lead = Single(Single(own - theirs) * scale), left = Single(Single(real(reference + 52) - radii) - lead);
    Call(ctx, base, sub_820B7EB8, index);
    // Three times as far as what counts as "there"
    double near = Single(ctx.f1.f64 * real(kRealThree));
    if (std::isnan(lead) || std::isnan(left) || std::isnan(near))
        return std::nullopt;
    if (out != 0)
        memory.Store32(out, SingleBits(lead));
    return left > near ? 1 : 0;
})
