// GPU state setters: one small function per hardware setting (docs/ROADMAP.md 6.4).
//
// The Xbox 360's Direct3D keeps a copy of the GPU's registers in its device structure. Each function here changes one
// field of one register in that copy and marks the register "dirty" (a bit in the masks at +16,
// +24 or +32), so that it is sent to the GPU before the next draw. The register names in the comments are the
// hardware's own (Xenos, the GPU); they were recognised from the offsets and the bit positions.
//
// Natives: each H3_REPLACE_* below replaces the recompiled function at its address, checked against it by replaying
// recorded calls (H3Native/README.md explains how to read them). Names are ours, not the original symbols ("name
// unconfirmed"). Each stores in the original's order (missed_stores.h).
#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;

    // Marks registers as changed (one bit each in the mask at +16), so they are sent before the next draw.
    void Dirty(uint32_t device, uint64_t bits) { Store64(device + 16, Load64(device + 16) | bits); }

    // For settings that only make sense with a render target or depth buffer (`enabled` holds its address):
    // keeps the wanted value at `kept`, and puts it, or 0 without one, into its bits of the register at `offset`.
    uint32_t SetEnabledField(uint32_t device, uint32_t enabled, uint32_t kept, uint32_t value, uint32_t offset, int sh, int mb, int me,
                             uint64_t bits, uint64_t more = 0)
    {
        // Remember the wanted value in any case
        uint32_t on = Load32(device + enabled);
        Store32(device + kept, value);
        // But without the target the hardware gets 0
        if (on == 0)
            value = 0;
        Store32(device + offset, Insert(Load32(device + offset), value, sh, mb, me));
        Dirty(device, bits);
        if (more)
            Dirty(device, more);
        return device;
    }

    // The console keeps a copy of all settings of the graphics chip. This puts a value into some bits of one of
    // them (see Insert in native_helpers.h), and notes that it has changed. "more" notes the same for a second
    // one that depends on it
    uint32_t SetField(uint32_t device, uint32_t offset, uint32_t value, int sh, int mb, int me, uint64_t bits, uint64_t more = 0)
    {
        Store32(device + offset, Insert(Load32(device + offset), value, sh, mb, me));
        Dirty(device, bits);
        if (more)
            Dirty(device, more);
        return device;
    }

    // Stores one byte of a register copy and marks the register changed.
    uint32_t SetByte(uint32_t device, uint32_t offset, uint32_t value, uint64_t bits)
    {
        Store8(device + offset, value);
        Dirty(device, bits);
        return device;
    }

    // The blend register's low half has the colour's settings, its high half the alpha's. This copies the colour's
    // to the alpha's. Factor 16 ("source alpha saturate") becomes 1 there, which is what it means for alpha.
    uint32_t SameForAlpha(uint32_t settings)
    {
        uint32_t low = settings & 0xFFFF;
        // Move the lower half up by 16. The bits that say "16" (4112 is bits 4 and 12) end up one place where they
        // mean 1...
        uint32_t high = (((low & 4112) | ((low << 4) & 0xFFFFFFF0)) << 12) & 0xFFFF0000;
        // ... and the places where they were are cleared
        high &= ~0x00100000u;
        high &= ~0x10000000u;
        return high | low;
    }

    // Writes the same blend settings for all four render targets.
    void SetBlendRegisters(uint32_t device, uint32_t word)
    {
        Store32(device + 10552, word);
        Store32(device + 10584, word);
        Store32(device + 10588, word);
        Store32(device + 10592, word);
        uint64_t dirty = Load64(device + 16);
        for (uint64_t bit : { 1024ull, 4ull, 2ull, 1ull })
        {
            dirty |= bit;
            Store64(device + 16, dirty);
        }
    }

    // Changes one of the kept blend settings (+11840). While blending is on (+11844 bit 31) the registers follow;
    // bit 30 says alpha has its own settings.
    uint32_t SetBlendField(uint32_t device, uint32_t value, int sh, int mb, int me)
    {
        uint32_t settings = Insert(Load32(device + 11840), value, sh, mb, me), flags = Load32(device + 11844);
        Store32(device + 11840, settings);
        if ((flags & 0x80000000) == 0)
            return device;
        uint32_t word = Load32(device + 11840);
        SetBlendRegisters(device, (flags & 0x40000000) ? word : SameForAlpha(word));
        return device;
    }

    // Marks something as changed in the mask at `address`, so it is sent to the GPU again.
    void OrDirty(uint32_t address, uint64_t bit) { Store64(address, Load64(address) | bit); }

    // Switches one render target between two versions of its format: the plain one and the one that blends with
    // 16 bits per colour (hardware formats 2 and 10, 3 and 12; others don't have a pair). `slot` holds the render
    // target, `store` the wanted setting, `reg` its RB_COLOR_INFO. The target's own copy (+28) changes too.
    uint32_t SetHighPrecisionBlend(uint32_t device, uint32_t value, uint32_t slot, uint32_t store, uint32_t reg, uint64_t bit)
    {
        // Remember the wanted setting; without a render target that is all
        uint32_t texture = Load32(device + slot);
        Store32(device + store, value);
        if (texture == 0)
            return device;
        // Bits 16 to 19 are the format. Only these four have a pair
        uint32_t word = Load32(texture + 28), kind = (word >> 16) & 0xF;
        if (kind != 2 && kind != 3 && kind != 10 && kind != 12)
            return device;
        // Bit 3 of the format tells which of the pair it is. Is it right already?
        if ((((word >> 19) & 1) ^ value) == 0)
            return device;
        word = Load32(texture + 28);
        kind = (word >> 16) & 0xF;
        // From 2 to 10 and 3 to 12, or back. `mask` is all ones for one way and 0 for the other, so there is no "if"
        uint32_t mask = value - 1;
        uint32_t field = ((((kind >> 1) - 3) & mask) | (((kind + 3) << 1) & ~mask)) << 16 & 0x000F0000;
        // Change the format in the target's own copy and in the register
        Store32(texture + 28, (word & Mask(16, 11)) | field);
        Store32(device + reg, (Load32(device + reg) & Mask(16, 11)) | field);
        OrDirty(device + 16, bit);
        return device;
    }

    // Sets a texture slot's min or mag filter in its fetch constant (24 bytes a slot; +12 and +16 are the words
    // here). Bit 2 of the value means anisotropic: it has its own flag in +16, and while either filter has it the
    // slot's anisotropy level comes from the table at 0x82001820. The first parameters say where the bits go.
    uint32_t SetFilter(uint32_t device, uint32_t index, uint32_t value, int flagBit, int flagShift, int maskShift,
        int sh, int mb1, int me1, int mb2, int me2)
    {
        constexpr uint32_t kTable = 0x82001820;  // a table with a word for each kind of filter
        // The "changed" bit of this slot
        uint64_t dirty = ppc::Srd(1ull << 63, uint64_t(index + 32) & 0xFFFFFFFFull);
        // Two words of the slot, and whether this filter is anisotropic (value 4)
        uint32_t bytes = device + index, entry = device + (index + 48) * 24, quarter = value >> 2;
        uint32_t lookup = Load32(kTable + uint32_t(Load8(bytes + 11916)) * 4);
        uint32_t second = Load32(entry + 16);
        // Is the other filter anisotropic?
        uint32_t flag = (second >> flagBit) & 1;
        uint32_t first = Load32(entry + 12);
        second = Insert(second, quarter, flagShift, 31 - flagShift, 31 - flagShift);
        // The level counts if either of them is; otherwise it is 0
        uint32_t picked = lookup & ~((flag | quarter) - 1);
        Store32(entry + 16, second);
        // Put the filter and the level into their places
        uint32_t bits = ((picked << maskShift) | quarter) | value;
        first = Insert(first, bits, sh, mb1, me1);
        first = Insert(first, bits, sh, mb2, me2);
        Store32(entry + 12, first);
        // The last part works out the smallest size of the texture that may be used, from the first word again
        uint32_t mixed = Insert(first, first, 31, 13, 31);
        mixed = Insert(mixed, first, 31, 1, 11);
        uint32_t low = ppc::Rotl32(mixed, 13) & 0xFFF, size = Load8(bytes + 11994), sizeMask = (size >> 2) - 1;
        uint32_t result = (low & sizeMask) + (size & ~sizeMask);
        Store32(entry + 16, Insert(result, second, 0, 0, 29));
        OrDirty(device + 24, dirty);
        return device;
    }
}

// Turns the stencil test on or off (RB_DEPTHCONTROL bit 0).
// Without a depth buffer the hardware gets "off", and the wanted value is kept for when there is one.
//   In:  r3 device; r4 0 or 1
// (name unconfirmed)
H3_REPLACE_INT(82168A20, device_set_stencil_enable, {
    return SetEnabledField(ctx.r3.u32, 12448, 11872, ctx.r4.u32, 10548, 0, 31, 31, 0x800ull, 0x20000ull);
})

// Turns the depth test on or off (RB_DEPTHCONTROL bit 1); kept the same way as the stencil test.
//   In:  r3 device; r4 0 or 1
// (name unconfirmed)
H3_REPLACE_INT(821689E8, device_set_depth_test_enable, {
    return SetEnabledField(ctx.r3.u32, 12448, 11868, ctx.r4.u32, 10548, 1, 30, 30, 0x800ull, 0x20000ull);
})

// Whether drawing changes the depth buffer (RB_DEPTHCONTROL bit 2). In: r3 device; r4 0 or 1.
// (name unconfirmed)
H3_REPLACE_INT(8216F878, device_set_depth_write_enable, { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 2, 29, 29, 0x800ull); })

// How a pixel's depth is compared: less, equal, always... (RB_DEPTHCONTROL bits 4-6). In: r3 device; r4 0 to 7.
// (name unconfirmed)
H3_REPLACE_INT(8216F898, device_set_depth_function, { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 4, 25, 27, 0x800ull, 0x20000ull); })

// How the stencil value is compared (RB_DEPTHCONTROL bits 8-10). In: r3 device; r4 0 to 7.
// (name unconfirmed)
H3_REPLACE_INT(8216FA20, device_set_stencil_function, { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 8, 21, 23, 0x800ull); })

// What happens to the stencil value when the stencil test fails (RB_DEPTHCONTROL bits 11-13).
// (name unconfirmed)
H3_REPLACE_INT(8216FAA0, device_set_stencil_fail_operation, { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 11, 18, 20, 0x800ull, 0x20000ull); })

// What happens to the stencil value when both tests pass (RB_DEPTHCONTROL bits 14-16).
// (name unconfirmed)
H3_REPLACE_INT(8216FA80, device_set_stencil_pass_operation, { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 14, 15, 17, 0x800ull); })

// What happens to the stencil value when only the depth test fails (RB_DEPTHCONTROL bits 17-19).
// (name unconfirmed)
H3_REPLACE_INT(8216FA58, device_set_stencil_depth_fail_operation,
    { return SetField(ctx.r3.u32, 10548, ctx.r4.u32, 17, 12, 14, 0x800ull, 0x20000ull); })

// The value the stencil test compares with (RB_STENCILREFMASK, lowest byte). In: r3 device; r4 0 to 255.
// (name unconfirmed)
H3_REPLACE_INT(8216FA40, device_set_stencil_reference, { return SetByte(ctx.r3.u32, 10499, ctx.r4.u32, 0x10000000ull); })

// Which stencil bits the test looks at (RB_STENCILREFMASK, second byte).
// (name unconfirmed)
H3_REPLACE_INT(8216FAC8, device_set_stencil_read_mask, { return SetByte(ctx.r3.u32, 10498, ctx.r4.u32, 0x10000000ull); })

// Which stencil bits drawing may change (RB_STENCILREFMASK, third byte).
// (name unconfirmed)
H3_REPLACE_INT(8216FAE0, device_set_stencil_write_mask, { return SetByte(ctx.r3.u32, 10497, ctx.r4.u32, 0x10000000ull); })

// Second byte of the register after RB_COLORCONTROL (+10560). It and the next three look like the Xbox 360's
// "hi-stencil" (a coarse, fast stencil test), but that isn't confirmed.
// (name unconfirmed)
H3_REPLACE_INT(8217ECE0, device_set_hi_stencil_reference, { return SetByte(ctx.r3.u32, 10562, ctx.r4.u32, 0x100ull); })

// Bit 2 of the same register (+10560). In: r3 device; r4 0 or 1.
// (name unconfirmed)
H3_REPLACE_INT(8216ED90, device_set_hi_stencil_bit_2, { return SetField(ctx.r3.u32, 10560, ctx.r4.u32, 2, 29, 29, 0x100ull); })

// Bit 3 of the same register (+10560). In: r3 device; r4 0 or 1.
// (name unconfirmed)
H3_REPLACE_INT(8216FAF8, device_set_hi_stencil_bit_3, { return SetField(ctx.r3.u32, 10560, ctx.r4.u32, 3, 28, 28, 0x100ull); })

// Bit 5 of the same register (+10560). In: r3 device; r4 0 or 1.
// (name unconfirmed)
H3_REPLACE_INT(8217ECF8, device_set_hi_stencil_bit_5, { return SetField(ctx.r3.u32, 10560, ctx.r4.u32, 5, 26, 26, 0x100ull); })

// Turns blending (mixing what is drawn with what is already there) on or off.
// Off is written as "1 times the new colour plus 0 times the old". The wanted setting is kept in +11840.
//   In:  r3 device; r4 0 or 1
// (name unconfirmed)
H3_REPLACE_INT(82168B98, device_set_blend_enable, {
    uint32_t device = ctx.r3.u32, on = ctx.r4.u32;
    // Bit 31 remembers whether it is on
    uint32_t flags = Insert(Load32(device + 11844), on, 31, 0, 0);
    Store32(device + 11844, flags);
    uint32_t word = Load32(device + 11840);
    // Alpha has no settings of its own: copy the colour's
    if ((flags & 0x40000000) == 0)
        word = SameForAlpha(word);
    // Off: 1 times the new, 0 times the old, for both
    if (on == 0)
        word = 0x10001;
    SetBlendRegisters(device, word);
    return device;
})

// What the new colour is multiplied by when blending (RB_BLENDCONTROL bits 0-4). See SetBlendField above.
// (name unconfirmed)
H3_REPLACE_INT(82168C98, device_set_source_blend, { return SetBlendField(ctx.r3.u32, ctx.r4.u32, 0, 27, 31); })

// How the new and the old colour are combined: add, subtract, smallest... (RB_BLENDCONTROL bits 5-7).
// (name unconfirmed)
H3_REPLACE_INT(82168C18, device_set_blend_operation, { return SetBlendField(ctx.r3.u32, ctx.r4.u32, 5, 24, 26); })

// What the old colour is multiplied by when blending (RB_BLENDCONTROL bits 8-12).
// (name unconfirmed)
H3_REPLACE_INT(82168D18, device_set_destination_blend, { return SetBlendField(ctx.r3.u32, ctx.r4.u32, 8, 19, 23); })

// Whether alpha is blended by its own settings, or by the same ones as the colour.
//   In:  r3 device; r4 0 (same as the colour) or 1
// (name unconfirmed)
H3_REPLACE_INT(82177190, device_set_separate_alpha_blend, {
    uint32_t device = ctx.r3.u32, on = ctx.r4.u32;
    // Bit 30 remembers this
    uint32_t flags = Insert(Load32(device + 11844), on, 30, 1, 1);
    Store32(device + 11844, flags);
    uint32_t word = Load32(device + 11840);
    if (on == 0)
        word = SameForAlpha(word);
    // Blending is off
    if ((flags >> 31) == 0)
        word = 0x10001;
    SetBlendRegisters(device, word);
    return device;
})

// Writes one render target's whole blend register (RB_BLENDCONTROL0 to 3).
//   In:  r3 device; r4 which render target; r5 the register's value
// (name unconfirmed)
H3_REPLACE_INT(8216F0A8, device_set_blend_control, {
    uint32_t device = ctx.r3.u32, sampler = ctx.r4.u32;
    // The first register stands alone; the other three follow each other 8 words later
    uint32_t n = sampler != 0 ? sampler + 7 : 0;
    Store32(device + (n + 2638) * 4, ctx.r5.u32);
    // Which "changed" bit is it? The number has the mask's number in its upper half and the bit in its lower byte
    uint32_t position = n + 131381;
    uint32_t word = device + uint32_t((int32_t(position) >> 16) * 8);
    Store64(word, ppc::Srd(1ull << 63, position & 0xFF) | Load64(word));
    Store64(device + 16, Load64(device + 16) | 0x20000ull);
    return device;
})

// The fixed colour blending can use (RB_BLEND_RED, _GREEN, _BLUE and _ALPHA).
//   In:  r3 device; r4 the colour as alpha, red, green, blue, 8 bits each; stored as 0 to 1
// (name unconfirmed)
H3_REPLACE_INT(8216F008, device_set_blend_color, {
    uint32_t device = ctx.r3.u32, color = ctx.r4.u32;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        double scale = Real(0x82000AF4);  // 0.003921569
        // Take one of the four bytes out, and make it 0 to 1
        auto channel = [&](uint32_t shift) { return Single(Single(double((color >> shift) & 0xFF)) * scale); };
        StoreFloat(device + 10468, channel(8));
        StoreFloat(device + 10464, channel(16));
        StoreFloat(device + 10472, channel(0));
        StoreFloat(device + 10476, channel(24));
    }
    // 15 << 33 is four bits: one for each of the four registers
    Store64(device + 16, Load64(device + 16) | (15ull << 33));
    return device;
})

// Keeps how sharp textures shall be that are seen from the side (bits 23 to 29 of +11844). It changes no register: see
// textures_set_sharpness, which does.
// (name unconfirmed)
H3_REPLACE_INT(82146A98, device_save_texture_sharpness, {
    uint32_t device = ctx.r3.u32;
    Store32(device + 11844, Insert(Load32(device + 11844), ctx.r4.u32, 23, 2, 8));
    return device;
})

// Whether render target 0 blends with 16 bits per colour or with its own, smaller format.
// Changes the format in RB_COLOR_INFO. See SetHighPrecisionBlend above.
// (name unconfirmed)
H3_REPLACE_INT(82167FB8, device_set_high_precision_blend_0, {
    return SetHighPrecisionBlend(ctx.r3.u32, ctx.r4.u32, 12432, 12020, 10372, 1ull << 56);
})

// The same for render target 1.
// (name unconfirmed)
H3_REPLACE_INT(82168060, device_set_high_precision_blend_1, {
    return SetHighPrecisionBlend(ctx.r3.u32, ctx.r4.u32, 12436, 12024, 10380, 1ull << 54);
})

// The same for render target 2.
// (name unconfirmed)
H3_REPLACE_INT(82168108, device_set_high_precision_blend_2, {
    return SetHighPrecisionBlend(ctx.r3.u32, ctx.r4.u32, 12440, 12028, 10384, 1ull << 53);
})

// The same for render target 3.
// (name unconfirmed)
H3_REPLACE_INT(821681B0, device_set_high_precision_blend_3, {
    return SetHighPrecisionBlend(ctx.r3.u32, ctx.r4.u32, 12444, 12032, 10388, 1ull << 52);
})

// Which of red, green, blue and alpha drawing may change in render target 0 (RB_COLOR_MASK bits 0-3).
// Nothing is written without that render target; the wanted value is kept for when there is one.
//   In:  r3 device; r4 one bit per channel
// (name unconfirmed)
H3_REPLACE_INT(8214CE18, device_set_color_write_mask_0, {
    uint32_t device = ctx.r3.u32, value = ctx.r4.u32;
    // Remember the wanted value in any case; without the target the hardware gets 0
    uint32_t enabled = Load32(device + 12432);
    Store32(device + 11852, value);
    if (enabled == 0)
        value = 0;
    Store32(device + 10460, Insert(value, Load32(device + 10460), 0, 0, 27));
    Dirty(device, 1ull << 37);
    return device;
})

// The same for render target 1 (RB_COLOR_MASK bits 4-7).
// (name unconfirmed)
H3_REPLACE_INT(8214CE50, device_set_color_write_mask_1, {
    return SetEnabledField(ctx.r3.u32, 12436, 11856, ctx.r4.u32, 10460, 4, 24, 27, 1ull << 37);
})

// The same for render target 2 (RB_COLOR_MASK bits 8-11).
// (name unconfirmed)
H3_REPLACE_INT(8214CE88, device_set_color_write_mask_2, {
    return SetEnabledField(ctx.r3.u32, 12440, 11860, ctx.r4.u32, 10460, 8, 20, 23, 1ull << 37);
})

// Turns the alpha test on or off: whether pixels are thrown away by their alpha (RB_COLORCONTROL bit 3).
// (name unconfirmed)
H3_REPLACE_INT(8216FE38, device_set_alpha_test_enable, { return SetField(ctx.r3.u32, 10556, ctx.r4.u32, 3, 28, 28, 0x200ull, 0x40000ull); })

// How the alpha test compares (RB_COLORCONTROL bits 0-2). In: r3 device; r4 0 to 7.
// (name unconfirmed)
H3_REPLACE_INT(8216FE60, device_set_alpha_function, {
    uint32_t device = ctx.r3.u32;
    Store32(device + 10556, Insert(ctx.r4.u32, Load32(device + 10556), 0, 0, 28));
    Dirty(device, 0x200ull);
    return device;
})

// The alpha value the test compares with (RB_ALPHA_REF). In: r3 device; r4 0 to 255, stored as 0 to 1.
// (name unconfirmed)
H3_REPLACE_INT(8216FE80, device_set_alpha_reference, {
    uint32_t device = ctx.r3.u32;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // From a whole number to a float, times 1/255
        double value = objects::Single(double(int64_t(uint64_t(ctx.r4.u32))));
        StoreFloat(device + 10500, objects::Single(value * double(objects::LoadFloat(0x82000AF4))));  // 0.003921569
    }
    Dirty(device, 0x08000000ull);
    return device;
})

// Pushes surfaces back by how steep they are, so that decals and shadows on them don't flicker.
// The registers are PA_SU_POLY_OFFSET_FRONT_SCALE and _BACK_SCALE, in sixteenths. Bits 11 and 12 of
// PA_SU_SC_MODE_CNTL switch the bias on when either it or the fixed one isn't 0.
//   In:  r3 device; r4 the bias, a float's bits
// (name unconfirmed)
H3_REPLACE_INT(82168A58, device_set_slope_scaled_depth_bias, {
    uint32_t device = ctx.r3.u32;
    // The original goes from the bits to the float by way of the stack
    Store32(ctx.r1.u32 + 28, ctx.r4.u32);
    ppc::FlushModeOff flushModeOff(ctx);
    double scaled = Single(Real(ctx.r1.u32 + 28) * Real(0x82000948)), zero = Real(0x82000AF8);  // 16.0; 0.0
    StoreFloat(device + 10832, scaled);
    StoreFloat(device + 10840, scaled);
    // Is either of the two not 0? First for the front of surfaces, then for their back
    uint32_t on = (scaled == zero && Real(device + 10836) == zero) ? 0u : 1u;
    uint32_t word = Insert(Load32(device + 10568), on, 11, 20, 20);
    Store32(device + 10568, word);
    on = (scaled == zero && Real(device + 10844) == zero) ? 0u : 1u;
    word = Insert(word, on, 12, 19, 19);
    Store32(device + 10568, word);
    // Mark all three registers as changed
    uint64_t dirty = Load64(device + 32) | (1ull << 45);
    Store64(device + 32, dirty);
    Store64(device + 32, dirty | (1ull << 43));
    OrDirty(device + 16, 64);
    return device;
})

// Pushes surfaces back by a fixed amount (PA_SU_POLY_OFFSET_FRONT_OFFSET and _BACK_OFFSET).
// Switched on and off like device_set_slope_scaled_depth_bias, its other half.
//   In:  r3 device; r4 the bias, a float's bits
// (name unconfirmed)
H3_REPLACE_INT(82168B00, device_set_depth_bias, {
    uint32_t device = ctx.r3.u32, bits = ctx.r4.u32;
    // The original goes from the bits to the float by way of the stack
    Store32(ctx.r1.u32 + 28, bits);
    double none = Real(0x82000AF8), value = double(objects::LoadFloat(ctx.r1.u32 + 28));  // 0.0
    double first = Real(device + 10832);
    Store32(device + 10836, bits);
    Store32(device + 10844, bits);
    // Is either of the two not 0? First for the front of surfaces, then for their back
    uint32_t a = (first == none && value == none) ? 0u : 1u;
    uint32_t word = Insert(Load32(device + 10568), a, 11, 20, 20);
    double second = Real(device + 10840);
    Store32(device + 10568, word);
    uint32_t b = (second == none && value == none) ? 0u : 1u;
    word = Insert(word, b, 12, 19, 19);
    Store32(device + 10568, word);
    // Mark all three registers as changed
    uint64_t mask = Load64(device + 32) | (1ull << 44);
    Store64(device + 32, mask);
    Store64(device + 32, mask | (1ull << 42));
    Store64(device + 16, Load64(device + 16) | 64);
    return device;
})

// Whether a special index starts a new strip of triangles (PA_SU_SC_MODE_CNTL bit 21).
// (name unconfirmed)
H3_REPLACE_INT(82176F58, device_set_primitive_restart_enable, { return SetField(ctx.r3.u32, 10568, ctx.r4.u32, 21, 10, 10, 0x40ull); })

// The index that starts a new strip (VGT_MULTI_PRIM_IB_RESET_INDX).
// (name unconfirmed)
H3_REPLACE_INT(82176F78, device_set_primitive_restart_index, {
    Store32(ctx.r3.u32 + 10456, ctx.r4.u32);
    Dirty(ctx.r3.u32, 1ull << 38);
    return ctx.r3.u32;
})

// How sharp textures stay when seen at a low angle, for one texture slot.
// Only written to the hardware while the slot uses an anisotropic filter; always kept for later.
//   In:  r3 device; r4 texture slot; r5 the level (looked up in the table at 0x82001820)
// (name unconfirmed)
H3_REPLACE_INT(821731C0, device_set_max_anisotropy, {
    uint32_t device = ctx.r3.u32, sampler = ctx.r4.u32, filter = ctx.r5.u32;
    // Flags 0x400 and 0x800: one of its two filters is anisotropic
    uint32_t entry = device + (sampler + 48) * 24, flags = Load32(entry + 16);
    if ((flags & 0x800) || (flags & 0x400))
    {
        uint32_t bits = Load32(0x82001820 + filter * 4);  // a table with a word for each kind of filter
        Store32(entry + 12, Insert(Load32(entry + 12), bits, 25, 4, 6));
        Store64(device + 24, ppc::Srd(1ull << 63, sampler + 32) | Load64(device + 24));
    }
    // Remember it for when that changes
    Store8(device + sampler + 11916, filter);
    return device;
})

// How a texture slot is filtered when the texture is shown smaller than it is. See SetFilter above.
//   In:  r3 device; r4 texture slot; r5 the filter: point, linear or (4) anisotropic
// (name unconfirmed)
H3_REPLACE_INT(8216DD98, device_set_min_filter, {
    return SetFilter(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 10, 11, 4, 21, 9, 10, 4, 6);
})

// The same for when the texture is shown larger than it is.
// (name unconfirmed)
H3_REPLACE_INT(8216DE58, device_set_mag_filter, {
    return SetFilter(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 11, 10, 6, 19, 11, 12, 4, 6);
})

// Sets how often the shaders' loops run.
//   In:  r3 device; r4 first constant; r5 values, 16 bytes each {count, start, step}; r6 how many
// A count of 0 is left to the original, which would loop 2^32 times.
// (name unconfirmed)
H3_REPLACE_INT(82179550, device_set_loop_constants, {
    uint32_t device = ctx.r3.u32, colors = ctx.r5.u32, count = ctx.r6.u32;
    if (count == 0)
        return std::nullopt;
    uint32_t out = device + (ctx.r4.u32 + 2552) * 4;
    // Each is three bytes in one word: the lowest byte of each of the three numbers
    for (; count != 0; --count, colors += 16, out += 4)
        Store32(out, Load8(colors + 11) << 16 | Load8(colors + 7) << 8 | Load8(colors + 3));
    Store64(device + 32, Load64(device + 32) | (1ull << 56));
    return device;
})

// Sets the yes / no values that switch parts of the shaders on and off.
//   In:  r3 device; r4 first constant; r5 values, one word each; r6 how many (0 is left to the original)
// (name unconfirmed)
H3_REPLACE_INT(82167F00, device_set_bool_constants, {
    uint32_t device = ctx.r3.u32, bit = ctx.r4.u32, words = ctx.r5.u32, count = ctx.r6.u32;
    if (count == 0)
        return std::nullopt;
    for (; count != 0; --count, words += 4, ++bit)
    {
        // One bit each, 32 to a word: clear it, then put in the new one
        uint32_t value = Load32(words) & 1, shift = bit & 31, address = device + ((bit >> 5) + 2532) * 4;
        Store32(address, (Load32(address) & ~(1u << shift)) | (value << shift));
    }
    Store64(device + 32, Load64(device + 32) | (1ull << 56));
    return device;
})

// Tells the graphics chip what the data of a corner of a triangle look like (the vertex declaration): stores it at +11812 and marks bit 19
// of the first mask.
//   In:  r3 device; r4 the declaration, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8214D2D0, device_set_vertex_declaration, {
    Store32(ctx.r3.u32 + 11812, ctx.r4.u32);
    Dirty(ctx.r3.u32, 0x80000ull);
    return ctx.r3.u32;
})
