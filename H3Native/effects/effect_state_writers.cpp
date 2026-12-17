// Effect-state writers (docs/ROADMAP.md 6.4 simulation, effects;
// addresses 82142-822B5): a parameter block refreshed from its three
// sources by a dirty mask, and a chain of particle-system-like elements
// whose "active" bits are recomputed with the owner's summary bit, plus
// their callers (a source set then the groups it dirties refreshed; the
// chains of a list of owners updated; a stack parameter block filled from
// three sources through the source setters' bodies, SetRealSource /
// SetByteSource / SetShortSource, with their frames below the caller's),
// decompiled as H3_REPLACE_STORES (replace.h). 82142CD8 / 822B5130 are
// frameless (82142CD8 spills its int-to-real conversions at -16,
// recorded) and are inlined into their callers as the helpers ParametersRefresh / ChainUpdateActive; the
// callers' frames are recorded. 82142CD8 and the source setters decline
// in flush mode (ppc::FlushModeOn): it converts and scales (fcfid, frsp,
// fmuls); its real copies go through a float register
// (FloatRegisterBits). Reads that follow a store go
// through a StoreOverlay. Names are guesses ("name unconfirmed").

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

    // lis -32256 (0x82000000) + 2868 = 0x82000B34 (1 / 65535); lis -32252
    // (0x82040000) - 28012 = 0x82039294 (1 / 255); lis -32254 (0x82020000)
    // + 9500 = 0x8202251C (0.0).
    constexpr uint32_t kShortScale = 0x82000B34;
    constexpr uint32_t kByteScale = 0x82039294;
    constexpr uint32_t kRealZero = 0x8202251C;

    // 82142CD8's dirty-mask groups (lis | ori, computed): the +128 source's
    // reals and shorts, the +116 source's reals, the +124 source's real and
    // byte (rlwinm 15,20 then 20,15).
    constexpr uint32_t kShortsMask = 0x01EE84F1;
    constexpr uint32_t kRealsMask = 0x06006302;
    constexpr uint32_t kByteMask = 0x00010800;

    // 822B5130: a chain longer than this is stale (declined).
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
    // 82142CD8 effect_parameters_refresh(block, mask) at the stack pointer
    // sp (its int-to-real spills at sp - 16), through memory (the callers
    // store into the block first). Frameless; r3 / r4 kept.
    void ParametersRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t mask, uint32_t sp)
    {
        auto copyReal = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        auto spill = [&](int64_t value) {
            memory.Store32(sp - 16, uint32_t(uint64_t(value) >> 32));
            memory.Store32(sp - 12, uint32_t(uint64_t(value)));
            return Single(double(value));
        };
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
        if ((mask & kRealsMask) != 0)
        {
            uint32_t source = memory.Load32(block + 116);
            copyReal(block + 4, source + 4);
            copyReal(block + 32, source + 48);
            copyReal(block + 36, source + 52);
            copyReal(block + 100, source + 56);
            copyReal(block + 104, source + 60);
        }
        if ((mask & kByteMask) != 0)
        {
            uint32_t source = memory.Load32(block + 124);
            copyReal(block + 44, source + 76);
            double value = spill(int64_t(memory.Load8(source + 2)));
            memory.Store32(block + 64, SingleBits(Single(value * Real(memory, kByteScale))));
        }
        if ((mask & 0x1000) != 0)
        {
            uint32_t time = objects::TlsSlot(ctx, kGameTime);
            int32_t ticksPerSecond = int16_t(memory.Load16(time + 4));
            double secondsPerTick = Real(memory, time + 8);
            int32_t ticks = int32_t(memory.Load32(time + 12));
            int32_t quotient = (ticksPerSecond == 0 || (ticks == INT32_MIN && ticksPerSecond == -1)) ? 0 : ticks / ticksPerSecond;
            int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(ticksPerSecond));
            double value = spill(int64_t(remainder));
            memory.Store32(block + 48, SingleBits(Single(value * secondsPerTick)));
        }
        if ((mask & 0x2000) != 0)
            copyReal(block + 52, memory.Load32(block + 116) + 36);
        if ((mask & 0x4000) != 0)
            copyReal(block + 56, memory.Load32(block + 116) + 40);
        uint32_t zero = FloatRegisterBits(memory.Load32(kRealZero));
        if ((mask & 0x8000) != 0)
            memory.Store32(block + 60, zero);
        if ((mask & 0x40000) != 0)
            memory.Store32(block + 72, zero);
        if ((mask & 0x80000) != 0)
            memory.Store32(block + 72, zero);
    }
}

// effect_parameters_refresh(r3 block, r4 dirty mask) -> r3 as it came.
// Mask & 0x01EE84F1: from (+128): +0 = real +16, +40 = real +24, then
// u16 +28 .. +42 each x 1/65535 (std -16, fcfid, frsp, fmuls) to +16 /
// +20 / +24 / +28 / +84 / +88 / +92 / +96. & 0x06006302: from (+116): +4
// = +4, +32 / +36 / +100 / +104 = +48 / +52 / +56 / +60. & 0x00010800:
// from (+124): +44 = real +76, +64 = byte +2 x 1/255. Bit 0x1000: +48 =
// (game ticks % ticks per second, divw by 0 giving 0 as recompiled) x
// seconds per tick. 0x2000 / 0x4000: +52 / +56 = (+116) +36 / +40. 0x8000:
// +60 = 0.0; 0x40000 and 0x80000: +72 = 0.0 (name unconfirmed).
H3_REPLACE_STORES(82142CD8, effect_parameters_refresh, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    ParametersRefresh(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32);
    return ctx.r3.u32;
})

namespace
{
    // 822B5130 effect_chain_update_active(owner), through memory: false
    // (decline) for a chain past kMaxChain. Frameless and stack-free; r3 /
    // r4 kept.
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
            uint32_t keyed = memory.Load32(memory.Load32(tls + kKeyed) + kDataOffset);
            uint32_t element = (handle & 0xFFFF) * 76 + elements;
            uint32_t key = memory.Load32(element + 8);
            bool active = memory.Load16(((key << 4) & 0x000FFFF0) + keyed + 12) != 0;
            uint32_t flags = memory.Load32(element + 24);
            memory.Store32(element + 24, active ? (flags | 1) : (flags & 0xFFFFFFFE));
            any = any || (memory.Load32(element + 24) & 1) != 0;
            handle = memory.Load32(element + 4);
        }
        uint32_t flags = memory.Load32(owner + 16);
        memory.Store32(owner + 16, any ? (flags | 1) : (flags & 0xFFFFFFFE));
        return true;
    }
}

// effect_chain_update_active(r3 owner) -> r3 as it came: from the handle
// +12 through TLS 528 elements (76 bytes; next +4, NONE ends): each
// element's +24 bit 0 = the TLS 516 element (16 bytes, index (key +8 <<
// 4) & 0xFFFF0) has a nonzero u16 +12; the owner's +16 bit 0 = any
// element's bit (name unconfirmed).
H3_REPLACE_STORES(822B5130, effect_chain_update_active, {
    StoreOverlay memory(stores);
    if (!ChainUpdateActive(memory, ctx, ctx.r3.u32))
        return std::nullopt;
    return ctx.r3.u32;
})

namespace
{
    constexpr uint32_t kChains = 496;  // TLS 496: a data array of 96-byte elements (+4 next, +16 flags)

    // 82143438 / 822B3738: set a source of the block, then refresh the
    // groups the new source dirties that +108 wants and +112 lacks (the
    // caller recorded LR and the 96-byte frame below sp): +112 = its value
    // & ~group, the wanted bits (+108 & ~that) & group refreshed by
    // 82142CD8 (at the frame), then +112 |= them (re-read).
    void SetSourceAndRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t sp, uint32_t group)
    {
        uint32_t valid = memory.Load32(block + 112) & ~group;
        uint32_t dirty = memory.Load32(block + 108) & ~valid & group;
        memory.Store32(block + 112, valid);
        if (dirty == 0)
            return;
        ParametersRefresh(memory, ctx, block, dirty, sp - 96);
        memory.Store32(block + 112, memory.Load32(block + 112) | dirty);
    }

    // 82143438's body called with the stack pointer sp and return address
    // lr: LR at sp - 8, the back chain at sp - 96; returns r3 (the block).
    uint32_t SetByteSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp, uint32_t lr)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        if (source == memory.Load32(block + 124))
            return block;
        memory.Store32(block + 124, source);
        SetSourceAndRefresh(memory, ctx, block, sp, kByteMask);
        return block;
    }

    // 822B3738's body, as SetByteSource.
    uint32_t SetShortSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp, uint32_t lr)
    {
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        memory.Store32(block + 128, source);
        SetSourceAndRefresh(memory, ctx, block, sp, kShortsMask);
        return block;
    }
}

// effect_parameters_set_byte_source(r3 block, r4 source) -> r3 as it
// came: r4 == +124 -> nothing. Else +124 = r4, then the 0x00010800 group
// (rlwinm 0,21,19 and 0,16,14 clear it in +112; 15,20 and 20,15 keep it)
// refreshed as SetSourceAndRefresh (name unconfirmed).
H3_REPLACE_STORES(82143438, effect_parameters_set_byte_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetByteSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

// effect_parameters_set_short_source(r3 block, r4 source) -> r3 as it
// came: +128 = r4, then the 0x01EE84F1 group (lis -495 | 31502 =
// 0xFE117B0E clears it in +112; lis 494 | 34033 keeps it) refreshed as
// SetSourceAndRefresh (name unconfirmed).
H3_REPLACE_STORES(822B3738, effect_parameters_set_short_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetShortSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

namespace
{
    constexpr uint32_t kTagTable = 0x827CFF0C;  // lis -32131 - 244: 8-byte entries, the address at +4
    constexpr uint32_t kMaxMaskEntries = 0x10000;

    // 82142C68 (frameless, leaf): the block's +120 definition entry's mask:
    // the +16 tag's +368 word | each of the +76 (s32) 752-byte entries' +712
    // word (at +80); 0 when +120 is 0. nullopt when the tag is NONE (the
    // original reads address 368) or the count is stale.
    std::optional<uint32_t> DefinitionMask(const StoreOverlay& memory, uint32_t block)
    {
        uint32_t entry = memory.Load32(block + 120);
        if (entry == 0)
            return 0u;
        uint32_t tag = memory.Load32(entry + 16);
        if (tag == 0xFFFFFFFF)
            return std::nullopt;
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4);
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
    // 82142B98's body called with the stack pointer sp and return address
    // lr (LR at sp - 8, the back chain at sp - 96): r3, or nullopt to
    // decline (DefinitionMask's).
    std::optional<uint32_t> SetRealSource(StoreOverlay& memory, const PPCContext& ctx, uint32_t block, uint32_t source, uint32_t sp,
        uint32_t lr)
    {
        constexpr uint32_t kKeepValid = 0xF9FF9CFD;
        constexpr uint32_t kDirtyGroup = 0x06107302;
        memory.Store32(sp - 8, lr);
        memory.Store32(sp - 96, sp);
        if (source == memory.Load32(block + 116))
            return block;
        std::optional<uint32_t> old = DefinitionMask(memory, block);
        if (!old)
            return std::nullopt;
        uint32_t valid = memory.Load32(block + 112) & kKeepValid;
        memory.Store32(block + 116, source);
        memory.Store32(block + 108, memory.Load32(block + 108) & ~*old);
        uint32_t tag = memory.Load32(source + 12);
        uint32_t definition = memory.Load32(memory.Load32(kTagTable) + ((tag << 3) & 0x7FFF8) + 4);
        uint32_t entries = memory.Load32(memory.Load32(definition + 48) + uint32_t(memory.Load8(source + 16)) * 68 + 60);
        memory.Store32(block + 112, valid);
        memory.Store32(block + 120, entries + uint32_t(memory.Load16(source + 10)) * 92);
        std::optional<uint32_t> mask = DefinitionMask(memory, block);
        if (!mask)
            return std::nullopt;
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

// effect_parameters_set_real_source(r3 block, r4 source) -> r3 as it
// came, or the new mask: r4 == +116 -> nothing. Else (LR and the 96-byte
// frame recorded) old = 82142C68's mask (DefinitionMask, inlined); valid
// = +112 & ~0x06006302 (lis -1537 | 40189); +116 = r4, +108 &= ~old,
// +112 = valid, +120 = the source tag's (+12) +48 block (68 bytes, byte
// +16) +60 + 92 x u16 +10; new = DefinitionMask; wanted = new | +108,
// stored; dirty = wanted & ~valid & 0x06107302 (lis 1552 | 29442): none
// -> r3 = new; else 82142CD8 (ParametersRefresh at our frame), +112 |=
// dirty (re-read), r3 = the block (name unconfirmed).
H3_REPLACE_STORES(82142B98, effect_parameters_set_real_source, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    StoreOverlay memory(stores);
    return SetRealSource(memory, ctx, ctx.r3.u32, ctx.r4.u32, ctx.r1.u32, uint32_t(ctx.lr));
})

// effect_chains_update_flags(r3 owner) -> the last element updated, or
// r3 as it came: __savegprlr_29 and the 112-byte frame recorded. From
// the handle +24 through TLS 496 elements (96 bytes; next +4, NONE ends):
// 822B5130 on each (frameless); any = some element's +16 bit 0. u16 +28:
// bit 2 = any, then bit 3 = any (re-read), then bit 4 set (name
// unconfirmed).
H3_REPLACE_STORES(822B4C38, effect_chains_update_flags, {
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 3; i++)
    {
        memory.Store32(sp - 32 + 8 * i, uint32_t(saved[i]->u64 >> 32));
        memory.Store32(sp - 28 + 8 * i, saved[i]->u32);
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(sp - 112, sp);
    uint32_t result = owner;
    bool any = false;
    uint32_t handle = memory.Load32(owner + 24);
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
    uint16_t flags = memory.Load16(owner + 28);
    memory.Store16(owner + 28, any ? uint16_t(flags | 4) : uint16_t(flags & 0xFFFB));
    flags = memory.Load16(owner + 28);
    memory.Store16(owner + 28, any ? uint16_t(flags | 8) : uint16_t(flags & 0xFFF7));
    memory.Store16(owner + 28, uint16_t(memory.Load16(owner + 28) | 16));
    return result;
})

namespace
{
    // effect_inputs_refresh's body (822B42B0), called with the stack pointer
    // sp (frameless: conversions at -16).
    std::optional<uint32_t> InputsRefresh(StoreOverlay& memory, const PPCContext& ctx, uint32_t sp, uint32_t state, uint32_t wanted)
    {
        if (ppc::FlushModeOn())
            return std::nullopt;
        auto spill = [&](int64_t value) {
            memory.Store32(sp - 16, uint32_t(uint64_t(value) >> 32));
            memory.Store32(sp - 12, uint32_t(value));
            return Single(double(value));
        };
        auto copy = [&](uint32_t to, uint32_t from) { memory.Store32(to, FloatRegisterBits(memory.Load32(from))); };
        uint32_t done = memory.Load32(state + 80);
        uint32_t needed = memory.Load32(state + 84) & ~done & wanted;
        if (needed == 0)
        {
            memory.Store32(state + 80, done | needed);
            return state;
        }
        if ((needed & 0x3D) != 0)
        {
            uint32_t source = memory.Load32(state + 12);
            copy(state + 16, source + 12);
            for (uint32_t i = 0; i < 4; i++)
                memory.Store32(state + 24 + 4 * i, SingleBits(spill(int64_t(memory.Load16(source + 20 + 2 * i)))));
        }
        if ((needed & 0x600) != 0)
        {
            uint32_t source = memory.Load32(state + 8);
            copy(state + 52, source + 32);
            copy(state + 56, source + 36);
        }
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
            memory.Store32(state + 60, SingleBits(length));
        }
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
        uint32_t time = objects::TlsSlot(ctx, kGameTime);
        int32_t perSecond = int16_t(memory.Load16(time + 4));
        double seconds = double(memory.LoadFloat(time + 8));
        int32_t ticks = int32_t(memory.Load32(time + 12));
        memory.Store32(state + 80, done | needed);
        int32_t quotient = (perSecond == 0 || (ticks == INT32_MIN && perSecond == -1)) ? 0 : ticks / perSecond;
        int32_t remainder = int32_t(uint32_t(ticks) - uint32_t(quotient) * uint32_t(perSecond));
        double value = Single(spill(int64_t(remainder)) * seconds);
        if (std::isnan(value))
            return std::nullopt;
        memory.Store32(state + 40, SingleBits(value));
        return state;
    }
}

// effect_inputs_refresh(r3 state, r4 wanted mask) -> r3: needed = wanted &
// +84 & ~+80 (done). Groups, each from a source pointer in the state:
// 0x3D -> +16 = (+12)->+12, +24 .. +36 = its u16 +20 .. +26 as reals;
// 0x600 -> +52 / +56 = (+8)->+32 / +36; 0x800 -> +60 = |(+4)->+72 ..|
// (y^2, + x^2, + z^2, fsqrts); 0x7080 -> +44 = (+0)->+32, +64 = its s32
// +44 as a real, +68 / +72 = +36 / +40; 0x40 -> +80 = done | needed first,
// then +40 = (game ticks rem ticks per second, divw as recompiled: 0 for
// a zero divisor) x seconds per tick. Otherwise +80 = done | needed. The
// integer-to-real conversions std the 64-bit value at -16 (recorded);
// lfs / stfs copies keep their bits (FloatRegisterBits); a NaN length or
// product declines (name unconfirmed).
H3_REPLACE_STORES(822B42B0, effect_inputs_refresh, {
    StoreOverlay memory(stores);
    return InputsRefresh(memory, ctx, ctx.r1.u32, ctx.r3.u32, ctx.r4.u32);
})

// effect_inputs_source_set(r3 state, r4 source (0: none)) -> r3: a new
// source replaces +0: the input bits (+84) its old definition's parts (620
// bytes, +580) asked for go, the new one's join, +80 loses 0x7080 (done
// again), then effect_inputs_refresh(state, 0xF0C0), a tail call (name
// unconfirmed).
H3_REPLACE_STORES(822B4450, effect_inputs_source_set, {
    StoreOverlay memory(stores);
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32, old = memory.Load32(state);
    if (source == old)
        return state;
    bool valid = true;
    auto wanted = [&](uint32_t from) {
        uint32_t bits = 0;
        if (from == 0)
            return bits;
        uint32_t definition = h3::native::objects::RawTagAddress(memory.Load32(from + 16));
        int32_t count = int32_t(memory.Load32(definition));
        valid &= count < 0x1000;
        for (int32_t i = 0; i < count && valid; i++)
            bits |= memory.Load32(memory.Load32(definition + 4) + uint32_t(i) * 620 + 580);
        return bits;
    };
    uint32_t kept = memory.Load32(state + 84) & ~wanted(old), done = memory.Load32(state + 80) & ~0x7080u;
    memory.Store32(state, source);
    memory.Store32(state + 84, kept);
    memory.Store32(state + 80, done);
    memory.Store32(state + 84, kept | wanted(source));
    if (!valid)
        return std::nullopt;
    return InputsRefresh(memory, ctx, ctx.r1.u32, state, 0xF0C0);
})

// effect_parameters_evaluate_two(r3 owner, r5 index a, r6 index b, r7
// out a, r8 out b) -> r3: __savegprlr_25 (r25 .. r31 at -64 .. -16, LR at
// -8) and the 288-byte frame recorded. Bits 1 << a / 1 << b (slw: the
// shift's low 6 bits, 32 or more giving 0) both outside 0x000EF803 (lis
// 14 | 63491) -> r3 as it came. Else a parameter block at frame +80: +80
// = 0.0, +108 = the word at 0x828C43AC (lis -32116 + 17324), +112 =
// 0x00100000, +116 .. +128 = 0; the owner's +8 element of TLS 428 (144
// bytes) -> its +20 element of TLS 396 (96 bytes) -> that one's +20
// element of TLS 340 (88 bytes); then effect_parameters_set_real_source
// (block, the TLS 340 element) (LR 0x822B3AE8), set_byte_source(block,
// the TLS 396 element) (0x822B3AF4), set_short_source(block, owner)
// (0x822B3B00), each with its frame below ours; out a / out b = the
// block's real a / b (lfsx / stfs) when its bit is in the mask; r3 = the
// block (set_short_source's) (name unconfirmed).
H3_REPLACE_STORES(822B3A00, effect_parameters_evaluate_two, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    constexpr uint32_t kWantedMask = 0x000EF803;
    constexpr uint32_t kDefaultWanted = 0x828C43AC;
    constexpr uint32_t kTls428 = 428, kTls396 = 396, kTls340 = 340;
    uint32_t owner = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 288, block = frame + 80;
    uint32_t a = ctx.r5.u32 & 0xFF, b = ctx.r6.u32 & 0xFF, outA = ctx.r7.u32, outB = ctx.r8.u32;
    StoreOverlay memory(stores);
    const PPCRegister* saved[] = { &ctx.r25, &ctx.r26, &ctx.r27, &ctx.r28, &ctx.r29, &ctx.r30, &ctx.r31 };
    for (uint32_t i = 0; i < 7; i++)
    {
        memory.Store32(sp - 64 + 8 * i, uint32_t(saved[i]->u64 >> 32));
        memory.Store32(sp - 60 + 8 * i, uint32_t(saved[i]->u64));
    }
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // slw: the shift's low 6 bits, 32 or more giving 0.
    uint32_t bitA = (a & 63) < 32 ? 1u << (a & 63) : 0u, bitB = (b & 63) < 32 ? 1u << (b & 63) : 0u;
    if (((bitA | bitB) & kWantedMask) == 0)
        return owner;
    uint32_t tlsBase = memory.Load32(ctx.r13.u32);
    auto element = [&](uint32_t slot, uint32_t handle, uint32_t size) {
        return memory.Load32(memory.Load32(tlsBase + slot) + kDataOffset) + (handle & 0xFFFF) * size;
    };
    memory.Store32(block + 80, FloatRegisterBits(memory.Load32(kRealZero)));
    memory.Store32(block + 108, memory.Load32(kDefaultWanted));
    memory.Store32(block + 112, 0x00100000);
    for (uint32_t o = 116; o <= 128; o += 4)
        memory.Store32(block + o, 0);
    uint32_t first = element(kTls428, memory.Load32(owner + 8), 144);
    uint32_t second = element(kTls396, memory.Load32(first + 20), 96);
    uint32_t third = element(kTls340, memory.Load32(second + 20), 88);
    if (!SetRealSource(memory, ctx, block, third, frame, 0x822B3AE8))
        return std::nullopt;
    SetByteSource(memory, ctx, block, second, frame, 0x822B3AF4);
    uint32_t result = SetShortSource(memory, ctx, block, owner, frame, 0x822B3B00);
    if ((bitA & kWantedMask) != 0)
        memory.Store32(outA, FloatRegisterBits(memory.Load32(block + a * 4)));
    if ((bitB & kWantedMask) != 0)
        memory.Store32(outB, FloatRegisterBits(memory.Load32(block + b * 4)));
    return result;
})
