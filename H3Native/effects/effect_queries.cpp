// Effects as a whole: explosions, sparks, smoke from an engine. An effect (156 bytes) goes through one or more steps
// ("events", 20 bytes each) and ends by itself, or goes on until somebody stops it.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/call_frame.h"
#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
#include <initializer_list>
#include <optional>

PPC_EXTERN_FUNC(sub_82232C40);  // contrail_try_and_get: data array lookup in TLS 520

namespace
{
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kEffectBytes = 156;
    constexpr uint32_t kTlsEffectLocations = 200;
    constexpr uint32_t kEffectLocationBytes = 20;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    // sub_82142B10: the effect's location r4 steps along its location chain (+8 low 16 bits = the next) when its
    // definition's flags (+0) have bit
    // 1, else its first location (effect +72).
    uint32_t EffectLocation(const PPCContext& ctx, uint32_t effect, int32_t steps)
    {
        // The first one
        uint32_t locations = objects::Load32(objects::TlsSlot(ctx, kTlsEffectLocations) + objects::kDataArrayElements);
        uint32_t location = locations + (objects::Load32(effect + 72) & 0xFFFF) * kEffectLocationBytes;
        uint32_t definitionFlags = objects::Load32(objects::RawTagAddress(objects::Load32(effect + 8)));
        // Do several run at the same time? Then go along the list
        if (((definitionFlags >> 1) & 1) == 0 || steps <= 0)
            return location;
        for (int32_t i = 0; i < steps; i++)
            location = locations + (objects::Load32(location + 8) & 0xFFFF) * kEffectLocationBytes;
        return location;
    }
}

// Gives how far one of an effect's steps is.
//   In:  r3 effect, or NONE; r4 which step; r5 its number; r6 where to put how far, 0 to 1
//   Out: r3 = 0 it goes on, 1 it waits, 2 it is over
// (name unconfirmed)
H3_REPLACE_STORES(82146870, effect_get_location_progress, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t effectIndex = ctx.r3.u32, out = ctx.r6.u32;
    int32_t locationIndex = int32_t(ctx.r4.u32);
    if (run == h3::native::Run::Check && out >= kLowestGuestAddress)
        stores.Watch(out, 4);
    // There is no effect: over
    if (effectIndex == objects::kNone)
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        return 2u;
    }
    uint32_t effect = objects::Load32(objects::TlsSlot(ctx, tls::kEffects) + objects::kDataArrayElements) +
        (effectIndex & 0xFFFF) * kEffectBytes;
    uint32_t flags = objects::Load32(effect + 4);
    // Is it going on? A looping one says so with a flag
    bool active;
    if (((flags >> 5) & 1) || ((flags >> 1) & 1))
        active = ((flags >> 12) & 1) != 0;
    else
    {
        uint32_t entry = objects::Load32(effect + 68);
        if (entry == objects::kNone || h3::native::Call(ctx, base, sub_82232C40, entry) != 0)
            active = true;
        else
            active = ((flags >> 12) & 1) != 0;
    }
    // Is it still the same step?
    uint32_t location = EffectLocation(ctx, effect, locationIndex);
    if (int32_t(objects::Load8(location + 3)) != locationIndex || objects::Load16(location + 4) != (ctx.r5.u32 & 0xFFFF))
    {
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealOne)));
        return 2u;
    }
    // Bit 0 it has begun, bit 1 it is held
    uint8_t locationFlags = objects::Load8(location + 2);
    bool started = (locationFlags & 1) != 0;
    bool inProgress = started && (locationFlags & 2) == 0;
    if (started)
        // How long it has gone on, divided by how long it takes
        stores.Store32(out, objects::SingleBits(objects::Single(
            double(objects::LoadFloat(location + 12)) / double(objects::LoadFloat(location + 16)))));
    else
        stores.Store32(out, objects::FloatRegisterBits(objects::Load32(kRealZero)));
    if (active && inProgress)
        return 0u;
    return ((flags >> 22) & 1) ? 2u : 1u;
})

namespace
{
    // Takes an effect off its object. (The code of effect_detach_from_object)
    std::optional<uint32_t> EffectDetach(h3::native::cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t effect)
    {
        constexpr uint32_t kTlsEffects = 136;
        namespace cseries = h3::native::cseries;
        // Do both still exist?
        uint32_t element = cseries::DatumTryAndGet(objects::TlsSlot(ctx, kTlsEffects), effect);
        if (element == 0)
            return effect;
        uint32_t header = cseries::DatumTryAndGet(objects::TlsSlot(ctx, objects::kTlsObjects), memory.Load32(element + 48));
        if (header == 0)
            return 0u;
        uint32_t type = memory.Load8(header + 3) & 63u;  // slw: 32-63 give 0
        if (type >= 32)
            return 0u;
        uint32_t data = memory.Load32(header + 12);
        if (data == 0)
            return 0u;
        // An object has a list of what hangs on it (8 bytes each)
        int32_t count = int32_t(uint32_t(int32_t(int16_t(memory.Load16(data + 322)))) >> 3);
        uint32_t entries = data + uint32_t(int32_t(int16_t(memory.Load16(data + 324))));
        if (count > 0x10000)
            return std::nullopt;  // a negative s16 count: the original walks far
        for (int32_t i = 0; i < count; i++)
        {
            uint32_t entry = entries + uint32_t(i) * 8;
            // 2: an effect. Is it this one? Then take it out
            if (memory.Load32(entry + 4) == effect && memory.Load8(entry) == 2)
            {
                memory.Store32(entry + 4, objects::kNone);
                break;
            }
        }
        return data;
    }
}

// Lets go of the object an effect is attached to: the object's list of things that hang on it forgets the effect.
//   In:  r3 effect
//   Out: r3 = the object's address, 0, or as it came when there is no such effect
// (name unconfirmed)
H3_REPLACE_STORES(82234B98, effect_detach_from_object, {
    h3::native::cseries::StoreOverlay memory(stores);
    return EffectDetach(memory, ctx, ctx.r3.u32);
})

namespace
{
    // Notes that an effect shall end. The original calls a function for this (effect_mark_stopping), which leaves
    // some registers on the stack; so do we
    std::optional<uint32_t> EffectMarkStopping(h3::native::cseries::StoreOverlay& memory, const PPCContext& ctx, uint32_t sp,
        uint32_t lr, uint64_t r30, uint64_t r31, uint32_t effect, uint32_t detach)
    {
        constexpr uint32_t kTlsEffects = 136;
        constexpr uint32_t kTlsEffectLinks = 4;
        constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        h3::native::cseries::StoreRegister(memory, sp - 24, r30);
        h3::native::cseries::StoreRegister(memory, sp - 16, r31);
        memory.Store32(sp - 112, sp);
        // Find the effect; when it is gone already there is nothing to stop
        uint32_t tls = memory.Load32(ctx.r13.u32);
        uint32_t element = h3::native::cseries::DatumTryAndGet(memory.Load32(tls + kTlsEffects), effect);
        if (element == 0)
            return effect;
        // Its definition, from the table of all files that are loaded
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((memory.Load32(element + 8) << 3) & 0x0007FFF8) + 4);
        uint32_t result = effect;
        // Let go of the object
        if ((detach & 0xFF) != 0)
        {
            std::optional<uint32_t> detached = EffectDetach(memory, ctx, effect);
            if (!detached)
                return std::nullopt;
            result = *detached;
        }
        // Tell its sound to stop
        uint32_t link = memory.Load32(element + 12);
        if (link != 0xFFFFFFFF)
        {
            uint32_t entry = memory.Load32(memory.Load32(tls + kTlsEffectLinks) + 68) + (link & 0xFFFF) * 28;
            memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) | 2));
            memory.Store32(element + 12, 0xFFFFFFFF);
        }
        // 32: it comes to its end
        memory.Store32(element + 4, memory.Load32(element + 4) | 32);
        // How long may it still take? Without an object there is another number
        uint32_t source = memory.Load32(element + 48) == 0xFFFFFFFF ? definition + 16 : definition + 88;
        memory.Store32(element + 128, objects::FloatRegisterBits(memory.Load32(source)));
        return result;
    }
}

// Tells an effect to come to its end: no new particles, and its sound stops.
//   In:  r3 effect; r4 1 when it also has to let go of its object
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(820F8140, effect_mark_stopping, {
    h3::native::cseries::StoreOverlay memory(stores);
    return EffectMarkStopping(memory, ctx, ctx.r1.u32, uint32_t(ctx.lr), ctx.r30.u64, ctx.r31.u64, ctx.r3.u32, ctx.r4.u32);
})

// Stops all effects and sounds that something has.
//   In:  r3 owner {+56 and +64 sounds, +72 to +80 effects}; r5 1 the sounds, too
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82249EE0, effect_links_stop, {
    constexpr uint32_t kTlsEffectLinks = 4;
    h3::native::cseries::StoreOverlay memory(stores);
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    // What the original function leaves on the stack
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    if ((ctx.r5.u32 & 0xFF) != 0)
    {
        // The caller wants its sounds stopped too: there are two places for one
        for (uint32_t offset : { 56u, 64u })
        {
            // Tell the sound to stop, and forget it
            uint32_t link = memory.Load32(owner + offset);
            if (link == 0xFFFFFFFF)
                continue;
            uint32_t entry = (link & 0xFFFF) * 28 + memory.Load32(memory.Load32(tls + kTlsEffectLinks) + 68);
            memory.Store16(entry + 4, uint16_t(memory.Load16(entry + 4) | 2));
            memory.Store32(owner + offset, 0xFFFFFFFF);
            memory.Store32(owner + offset + 4, 0xFFFFFFFF);
        }
    }
    // Up to three effects can hang on it. These are the places in the original that each call comes back to, because
    // it leaves them on the stack
    const uint32_t returns[] = { 0x82249F94, 0x82249FAC, 0x82249FC4 };
    uint32_t result = 0;
    for (uint32_t i = 0; i < 3; i++)
    {
        // The same for the effects
        uint32_t effect = memory.Load32(owner + 72 + 4 * i);
        result = effect;
        if (effect == 0xFFFFFFFF)
            continue;
        // Tell it to stop, and forget about it here
        std::optional<uint32_t> marked =
            EffectMarkStopping(memory, ctx, frame, returns[i], 0xFFFFFFFFFFFFFFFFull, ctx.r3.u64, effect, 1);
        if (!marked)
            return std::nullopt;
        result = *marked;
        memory.Store32(owner + 72 + 4 * i, 0xFFFFFFFF);
    }
    return result;
})

#endif

// Hides an effect that nobody can see. One that isn't looping is stopped then: it would be over before anybody
// comes.
//   In:  r3 effect
//   Out: r3 = 1 when it was stopped, else 0
// (name unconfirmed)
H3_REPLACE_STORES(82239350, effect_hidden_update, {
    h3::native::cseries::StoreOverlay memory(stores);
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kTlsEffects = 136;
    uint32_t handle = ctx.r3.u32, frame = h3::native::cseries::PushFrame(memory, ctx, 32, 96);
    uint32_t effect = memory.Load32(objects::TlsSlot(ctx, kTlsEffects) + 68) + (handle & 0xFFFF) * 156;
    uint32_t definition = objects::RawTagAddress(memory.Load32(effect + 8)), flags = memory.Load32(effect + 4);
    uint32_t globals = objects::TlsSlot(ctx, 184);
    bool hidden = true;
    // One in the player's own view (their gun's fire)
    if ((flags & 0x10000) != 0)
        hidden = memory.Load8(objects::TlsSlot(ctx, 284) + 3) == 0;
    // Always seen: in a scene that is played (a cinematic), or when the definition says so
    else if ((globals != 0 && memory.Load8(globals + 5) != 0) || (memory.Load32(definition) & 0x20) != 0)
        hidden = false;
    // Else: is its room seen by somebody? One bit for each room; >> 5 picks the word (32 bits in each), & 31 the bit
    else if (memory.Load8(effect + 32) != 255)
    {
        uint32_t cluster = memory.Load8(effect + 33), sets = (memory.Load32(definition) & 0x200) != 0 ? 15886 : 16014;
        uint32_t word = uint32_t(int32_t(int8_t(memory.Load8(effect + 32))) * 8) + (cluster >> 5) + sets;
        hidden = (memory.Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + word * 4) & (1u << (cluster & 31))) == 0;
    }
    // No change
    if (hidden == ((flags & 4) != 0))
        return 0;
    flags = hidden ? flags | 4 : flags & ~4u;
    memory.Store32(effect + 4, flags);
    // Seen again, or it is looping: it goes on when somebody comes
    if (!hidden || (flags & 0x201) != 0)
        return 0;
    if (!EffectMarkStopping(memory, ctx, frame, 0x8223950C, ctx.r30.u64, ctx.r31.u64, handle, 1))
        return std::nullopt;
    return 1;
})
