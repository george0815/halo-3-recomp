// Inputs of effects. In an effect's definition nearly everything can depend on something: the size of smoke on its age, its
// color on how fast it moves, and so on. These functions collect the inputs.
//
// So that nothing is worked out for nothing there are two sets of bits: which inputs the definition needs, and which are
// up to date. Each input comes from one of a few sources: the single particle, the emitter, the system, or the clock. When
// a source changes, the inputs that come from it are not up to date any more.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::FloatRegisterBits;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kGameTime = 188;   // TLS 188: +4 s16 ticks per second, +8 seconds per tick, +12 ticks
    constexpr uint32_t kElements = 528;   // TLS 528: a data array of 76-byte elements (+4 next, +8 key, +24 flags)
    constexpr uint32_t kKeyed = 516;      // TLS 516: a data array of 16-byte elements (u16 +12)
    constexpr uint32_t kDataOffset = 68;  // data array: the elements

    constexpr uint32_t kShortScale = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kByteScale = 0x82039294;  // 1 / 255
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0

    // Which inputs depend on what: when one of its sources changes, an effect has to work these out again. A bit for
    // each input
    constexpr uint32_t kShortsMask = 0x01EE84F1;
    constexpr uint32_t kRealsMask = 0x06006302;
    constexpr uint32_t kByteMask = 0x00010800;

    // A longer list can't be right: then the original function handles it
    constexpr uint32_t kMaxChain = 0x10000;

    double Real(const StoreOverlay& memory, uint32_t address)
    {
        uint32_t bits = memory.Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    }
}

namespace
{
    // Works out the inputs of an effect that are wanted (a bit in "mask" for each). (The code of
    // effect_parameters_refresh.) The original leaves some numbers on the stack on the way; so do we
    void ParametersRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t mask, uint32_t sp)
    {
        auto copyReal = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        // The original leaves its numbers on the stack; so do we
        auto spill = [&](int64_t value) {
            memory.Store32(sp - 16, uint32_t(uint64_t(value) >> 32));
            memory.Store32(sp - 12, uint32_t(uint64_t(value)));
            return Single(double(value));
        };
        // From the particle itself: age, size, and eight random numbers. They are kept as 0 to 65535, and have to be
        // 0 to 1
        if ((mask & kShortsMask) != 0)
        {
            uint32_t source = memory.Load32(block + 128);
            copyReal(block + 0, source + 16);
            copyReal(block + 40, source + 24);
            double scale = Real(memory, kShortScale);
            const uint32_t to[] = { 16, 20, 24, 28, 84, 88, 92, 96 };
            for (uint32_t i = 0; i < 8; i++)
            {
                double value = spill(int64_t(memory.Load16(source + 28 + 2 * i)));
                memory.Store32(block + to[i], SingleBits(Single(value * scale)));
            }
        }
        // From the whole system
        if ((mask & kRealsMask) != 0)
        {
            uint32_t source = memory.Load32(block + 116);
            copyReal(block + 4, source + 4);
            copyReal(block + 32, source + 48);
            copyReal(block + 36, source + 52);
            copyReal(block + 100, source + 56);
            copyReal(block + 104, source + 60);
        }
        // From the place where they appear. 0 to 255 becomes 0 to 1
        if ((mask & kByteMask) != 0)
        {
            uint32_t source = memory.Load32(block + 124);
            copyReal(block + 44, source + 76);
            double value = spill(int64_t(memory.Load8(source + 2)));
            memory.Store32(block + 64, SingleBits(Single(value * Real(memory, kByteScale))));
        }
        // From the clock: the part of the present second that is over
        if ((mask & 0x1000) != 0)
        {
            uint32_t time = objects::TlsSlot(ctx, kGameTime);
            int32_t ticksPerSecond = int16_t(memory.Load16(time + 4));
            double secondsPerTick = Real(memory, time + 8);
            int32_t ticks = int32_t(memory.Load32(time + 12));
            // Dividing by 0 would crash; the console's processor gives 0
            int32_t quotient = (ticksPerSecond == 0 || (ticks == INT32_MIN && ticksPerSecond == -1)) ? 0 : ticks / ticksPerSecond;
            int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(ticksPerSecond));
            double value = spill(int64_t(remainder));
            memory.Store32(block + 48, SingleBits(Single(value * secondsPerTick)));
        }
        if ((mask & 0x2000) != 0)
            copyReal(block + 52, memory.Load32(block + 116) + 36);
        if ((mask & 0x4000) != 0)
            copyReal(block + 56, memory.Load32(block + 116) + 40);
        // These aren't used by this kind of effect
        uint32_t zero = FloatRegisterBits(memory.Load32(kRealZero));
        if ((mask & 0x8000) != 0)
            memory.Store32(block + 60, zero);
        if ((mask & 0x40000) != 0)
            memory.Store32(block + 72, zero);
        if ((mask & 0x80000) != 0)
            memory.Store32(block + 72, zero);
    }
}

// Brings some inputs of a contrail, a beam or the like up to date.
//   In:  r3 inputs {+108 which are needed, +112 which are up to date, +116 to +128 the sources}; r4 which ones, one
//        bit each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82142CD8, effect_parameters_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    ParametersRefresh(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
    return ctx.r3.u32;
})

namespace
{
    // Notes for each effect in a list whether something still goes on in it. (The code of
    // effect_chain_update_active.) False for a list that is too long
    bool ChainUpdateActive(StoreOverlay& memory, const PPCContext& ctx, uint32_t owner)
    {
        uint32_t handle = memory.Load32(owner + 12);
        bool any = false;
        uint32_t tls = memory.Load32(ctx.r13.u32);
        for (uint32_t step = 0; handle != 0xFFFFFFFF; step++)
        {
            if (step >= kMaxChain)
                return false;
            uint32_t elements = memory.Load32(memory.Load32(tls + kElements) + kDataOffset);
            // Has it any particles now?
            uint32_t keyed = memory.Load32(memory.Load32(tls + kKeyed) + kDataOffset);
            uint32_t element = (handle & 0xFFFF) * 76 + elements;
            uint32_t key = memory.Load32(element + 8);
            bool active = memory.Load16(((key << 4) & 0x000FFFF0) + keyed + 12) != 0;
            uint32_t flags = memory.Load32(element + 24);
            memory.Store32(element + 24, active ? (flags | 1) : (flags & 0xFFFFFFFE));
            any = any || (memory.Load32(element + 24) & 1) != 0;
            handle = memory.Load32(element + 4);
        }
        // And the owner: has any of them?
        uint32_t flags = memory.Load32(owner + 16);
        memory.Store32(owner + 16, any ? (flags | 1) : (flags & 0xFFFFFFFE));
        return true;
    }
}

// Notes which emitters at a place still have particles, and whether any has.
//   In:  r3 place {+12 first emitter, +16 flags}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822B5130, effect_chain_update_active, {
    StoreOverlay memory(stores);
    if (!ChainUpdateActive(memory, ctx, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

namespace
{
    constexpr uint32_t kChains = 496;  // TLS 496: a data array of 96-byte elements (+4 next, +16 flags)

    // Sets a source of an effect's inputs, then works out again those inputs that depend on it and that are
    // wanted. +108 says which are wanted, +112 which are up to date
    void SetSourceAndRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t sp, uint32_t group)
    {
        // What came from the old source isn't up to date any more
        uint32_t valid = memory.Load32(block + 112) & ~group;
        // Of these, only work out what is needed
        uint32_t dirty = memory.Load32(block + 108) & ~valid & group;
        memory.Store32(block + 112, valid);
        if (dirty == 0)
            return;
        ParametersRefresh(memory, ctx, block, dirty, sp - 96);
        memory.Store32(block + 112, memory.Load32(block + 112) | dirty);
    }

    // Sets the source that is a byte. The original calls a function for this, which leaves some registers on the
    // stack; so do we
    uint32_t SetByteSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp, uint32_t lr)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        if (source == memory.Load32(block + 124))
            return block;
        memory.Store32(block + 124, source);
        SetSourceAndRefresh(memory, ctx, block, sp, kByteMask);
        return block;
    }

    // The same for the source that is a 16-bit number
    uint32_t SetShortSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp, uint32_t lr)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        memory.Store32(block + 128, source);
        SetSourceAndRefresh(memory, ctx, block, sp, kShortsMask);
        return block;
    }
}

// Changes the place an effect's inputs come from.
//   In:  r3 inputs; r4 place
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82143438, effect_parameters_set_byte_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetByteSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

// Changes the single particle an effect's inputs come from.
//   In:  r3 inputs; r4 particle
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822B3738, effect_parameters_set_short_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetShortSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

namespace
{
    constexpr uint32_t kTagTable = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kMaxMaskEntries = 0x10000;

    // Which inputs an effect needs at all: its definition says so, as a whole and for each of its steps. No value
    // when there is no definition, or when it can't be right
    std::optional<uint32_t> DefinitionMask(const StoreOverlay& memory, uint32_t block)
    {
        uint32_t entry = memory.Load32(block + 120);
        if (entry == 0)
            return 0u;
        uint32_t tag = memory.Load32(entry + 16);
        if (tag == 0xFFFFFFFF)
            return std::nullopt;
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4);
        // What the way it is drawn needs, and what each of its parts needs
        uint32_t mask = memory.Load32(definition + 368);
        int32_t count = int32_t(memory.Load32(entry + 76));
        if (count > int32_t(kMaxMaskEntries))
            return std::nullopt;
        uint32_t at = memory.Load32(entry + 80) + 712;
        for (int32_t i = 0; i < count; i++, at += 752)
            mask |= memory.Load32(at);
        return mask;
    }
}

namespace
{
    // Sets the source that is a real number. The original calls a function for this, which leaves some registers on
    // the stack; so do we. No value: let the original function handle it
    std::optional<uint32_t> SetRealSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp,
        uint32_t lr)
    {
        constexpr uint32_t kKeepValid = 0xF9FF9CFD;
        constexpr uint32_t kDirtyGroup = 0x06107302;
        // What the original function leaves on the stack
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        if (source == memory.Load32(block + 116))
            return block;
        // What the old definition needed isn't needed any more
        std::optional<uint32_t> old = DefinitionMask(memory, block);
        if (!old)
            return std::nullopt;
        uint32_t valid = memory.Load32(block + 112) & kKeepValid;
        memory.Store32(block + 116, source);
        memory.Store32(block + 108, memory.Load32(block + 108) & ~*old);
        // Find the new definition
        uint32_t tag = memory.Load32(source + 12);
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4);
        uint32_t entries = memory.Load32(memory.Load32(definition + 48) + uint32_t(memory.Load8(source + 16)) * 68 + 60);
        memory.Store32(block + 112, valid);
        memory.Store32(block + 120, entries + uint32_t(memory.Load16(source + 10)) * 92);
        std::optional<uint32_t> mask = DefinitionMask(memory, block);
        if (!mask)
            return std::nullopt;
        // What the new one needs. Of these, work out what isn't up to date
        uint32_t wanted = *mask | memory.Load32(block + 108);
        uint32_t dirty = wanted & ~valid & kDirtyGroup;
        memory.Store32(block + 108, wanted);
        if (dirty == 0)
            return *mask;
        ParametersRefresh(memory, ctx, block, dirty, sp - 96);
        memory.Store32(block + 112, memory.Load32(block + 112) | dirty);
        return block;
    }
}

// Changes the system an effect's inputs come from. The definition changes too, and so does which ones are needed.
//   In:  r3 inputs; r4 system
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(82142B98, effect_parameters_set_real_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetRealSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

// Notes for a particle system whether it still has particles; without any it can be deleted.
//   In:  r3 system {+24 first place, +28 flags}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822B4C38, effect_chains_update_flags, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 32 + 8 * i, uint32_t(saved[i]->u64 >> 32));
        memory.Store32(sp - 28 + 8 * i, saved[i]->u32);
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 112, sp);
    uint32_t result = owner;
    bool any = false;
    uint32_t handle = memory.Load32(owner + 24);
    // Go through all its places; they form a list
    for (uint32_t step = 0; handle != 0xFFFFFFFF; step++)
    {
        if (step >= kMaxChain)
            return std::nullopt;
        uint32_t tls = memory.Load32(ctx.r13.u32);
        uint32_t element = (handle & 0xFFFF) * 96 + memory.Load32(memory.Load32(tls + kChains) + kDataOffset);
        if (!ChainUpdateActive(memory, ctx, element))
            return std::nullopt;
        any = any || (memory.Load32(element + 16) & 1) != 0;
        result = element;
        handle = memory.Load32(element + 4);
    }
    // 4 and 8: it has some; 16: this was looked at
    uint16_t flags = memory.Load16(owner + 28);
    memory.Store16(owner + 28, any ? uint16_t(flags | 4) : uint16_t(flags & 0xFFFB));
    flags = memory.Load16(owner + 28);
    memory.Store16(owner + 28, any ? uint16_t(flags | 8) : uint16_t(flags & 0xFFF7));
    memory.Store16(owner + 28, uint16_t(memory.Load16(owner + 28) | 16));
    return result;
})

namespace
{
    // Works out an effect's inputs. (The code of effect_inputs_refresh.) The original leaves some numbers on the
    // stack on the way; so do we
    std::optional<uint32_t> InputsRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t state, uint32_t wanted)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        // The original leaves its numbers on the stack; so do we
        auto spill = [&](int64_t value) {
            memory.Store32(sp - 16, uint32_t(uint64_t(value) >> 32));
            memory.Store32(sp - 12, uint32_t(value));
            return Single(double(value));
        };
        auto copy = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        uint32_t done = memory.Load32(state + 80);
        // What is needed, asked for, and not up to date yet
        uint32_t needed = memory.Load32(state + 84) & ~done & wanted;
        if (needed == 0)
        {
            memory.Store32(state + 80, done | needed);
            return state;
        }
        // From the piece itself: age and four random numbers
        if ((needed & 0x3D) != 0)
        {
            uint32_t source = memory.Load32(state + 12);
            copy(state + 16, source + 12);
            for (uint32_t i = 0; i < 4; i++)
                memory.Store32(state + 24 + 4 * i, SingleBits(spill(int64_t(memory.Load16(source + 20 + 2 * i)))));
        }
        // From its place
        if ((needed & 0x600) != 0)
        {
            uint32_t source = memory.Load32(state + 8);
            copy(state + 52, source + 32);
            copy(state + 56, source + 36);
        }
        // How fast it moves. By Pythagoras
        if ((needed & 0x800) != 0)
        {
            uint32_t source = memory.Load32(state + 4);
            double y = double(memory.LoadFloat(source + 76)), x = double(memory.LoadFloat(source + 72)), z = double(memory.LoadFloat(source + 80));
            double squared = Single(y * y);
            squared = Single(x * x + squared);
            squared = Single(z * z + squared);
            double length = Single(std::sqrt(squared));
            if (std::isnan(length))
                return std::nullopt;
            // Keep it for those who ask later
            memory.Store32(state + 60, SingleBits(length));
        }
        // From the whole system
        if ((needed & 0x7080) != 0)
        {
            uint32_t source = memory.Load32(state + 0);
            copy(state + 44, source + 32);
            memory.Store32(state + 64, SingleBits(spill(int64_t(int32_t(memory.Load32(source + 44))))));
            copy(state + 68, source + 36);
            copy(state + 72, source + 40);
        }
        if ((needed & 0x40) == 0)
        {
            memory.Store32(state + 80, done | needed);
            return state;
        }
        // From the clock: the part of the present second that is over
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t perSecond = int16_t(memory.Load16(time + 4));
        double seconds = double(memory.LoadFloat(time + 8));
        int32_t ticks = int32_t(memory.Load32(time + 12));
        memory.Store32(state + 80, done | needed);
        // Ticks divided by ticks per second; what is left over is in the present second. The original divides like
        // this, too
        int32_t quotient = (perSecond == 0 || (ticks == INT32_MIN && perSecond == -1)) ? 0 : ticks / perSecond;
        int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(perSecond));
        // From ticks to seconds
        double value = Single(spill(int64_t(remainder)) * seconds);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(state + 40, SingleBits(value));
        return state;
    }
}

// Brings those inputs of a particle that are asked for up to date.
//   In:  r3 inputs {+0 to +12 the sources, +80 which are up to date, +84 which are needed}; r4 which ones, one bit
//        each
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822B42B0, effect_inputs_refresh, {
    StoreOverlay memory(stores);
    return InputsRefresh(memory, ctx, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
})

// Changes the system a particle's inputs come from. The definition changes too, and so does which ones are needed.
//   In:  r3 inputs; r4 system, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(822B4450, effect_inputs_source_set, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32, old = memory.Load32(state);
    if (source == old)
        return state;
    bool valid = true;
    // What the parts of a system's definition need
    auto wanted = [&](uint32_t from) {
        uint32_t bits = 0;
        if (from == 0)
            return bits;
        // Its definition has a list of parts, 620 bytes each; +580 says in bits what a part needs
        uint32_t definition = h3::native::objects::RawTagAddress(memory.Load32(from + 16));
        int32_t count = int32_t(memory.Load32(definition));
        valid &= count < 0x1000;
        for (int32_t i = 0; i < count && valid; i++)
            bits |= memory.Load32(memory.Load32(definition + 4) + uint32_t(i) * 620 + 580);
        return bits;
    };
    // Take away what the old one needed, and what came from it isn't up to date any more
    uint32_t kept = memory.Load32(state + 84) & ~wanted(old), done = memory.Load32(state + 80) & ~0x7080u;
    memory.Store32(state, source);
    memory.Store32(state + 84, kept);
    memory.Store32(state + 80, done);
    memory.Store32(state + 84, kept | wanted(source));
    if (!valid)
        return std::nullopt;
    return InputsRefresh(memory, ctx, ctx.r1.u32, state, 0xF0C0);
})

// Works out two inputs of a particle, for where they are needed on their own.
//   In:  r3 particle; r5 and r6 which ones; r7 and r8 where to put them
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(822B3A00, effect_parameters_evaluate_two, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kWantedMask = 0x000EF803;
    constexpr uint32_t kDefaultWanted = 0x828C43AC;  // what is evaluated when nobody says
    constexpr uint32_t kTls428 = 428, kTls396 = 396, kTls340 = 340;
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 288, block = frame + 80;
    uint32_t a = ctx.r5.u32 & 0xFF, b = ctx.r6.u32 & 0xFF, outA = ctx.r7.u32, outB = ctx.r8.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 7; i++)
    {
        // What the original function leaves on the stack
        memory.Store32(sp - 64 + 8 * i, uint32_t(saved[i]->u64 >> 32));
        memory.Store32(sp - 60 + 8 * i, uint32_t(saved[i]->u64));
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // slw: the shift's low 6 bits, 32 or more giving 0.
    // Are these inputs that a particle has?
    uint32_t bitA = (a & 63) < 32 ? 1u << (a & 63) : 0u, bitB = (b & 63) < 32 ? 1u << (b & 63) : 0u;
    if (((bitA | bitB) & kWantedMask) == 0)
        return owner;
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    auto element = [&](uint32_t slot, uint32_t handle, uint32_t size) {
        return memory.Load32(memory.Load32(tlsBase + slot) + kDataOffset) + (handle & 0xFFFF) * size;
    };
    // A new record on the stack, without anything in it
    memory.Store32(block + 80, FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store32(block + 108, memory.Load32(kDefaultWanted));
    memory.Store32(block + 112, 0x00100000);
    for (uint32_t o = 116; o <= 128; o += 4)
        memory.Store32(block + o, 0);
    // From the particle to its emitter, its place and its system
    uint32_t first = element(kTls428, memory.Load32(owner + 8), 144);
    uint32_t second = element(kTls396, memory.Load32(first + 20), 96);
    uint32_t third = element(kTls340, memory.Load32(second + 20), 88);
    // Fill in the inputs that each of them can tell
    if (!SetRealSource(memory, ctx, block, third, frame, 0x822B3AE8))
        return std::nullopt;
    SetByteSource(memory, ctx, block, second, frame, 0x822B3AF4);
    uint32_t result = SetShortSource(memory, ctx, block, owner, frame, 0x822B3B00);
    // Hand the wanted ones out
    if ((bitA & kWantedMask) != 0)
        memory.Store32(outA, FloatRegisterBits(memory.Load32(block + a * 4)));
    if ((bitB & kWantedMask) != 0)
        memory.Store32(outB, FloatRegisterBits(memory.Load32(block + b * 4)));
    return result;
})
