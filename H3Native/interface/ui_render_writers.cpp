// Preparing records for drawing, mostly for the menus: usual values, sizes, places, and the angle of view.
//
// These versions keep what they want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::cseries::StoreOverlay;
    using objects::Single;
    using objects::SingleBits;

    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kDegreesToRadians = 0x82024FD4;  // pi / 180: from degrees to radians
    constexpr uint32_t kMaximumAngle = 0x82058614;  // 179.9
    constexpr uint32_t kDefaultPointer = 0x820009C0;  // an empty text
    constexpr uint32_t kDefaultTag = 0x77616364;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    double Real(const StoreOverlay& memory, uint32_t address) { return double(memory.LoadFloat(address)); }

    // The usual values for drawing something: white, fully visible, not moved, normal size. "wordFirst" says in
    // which order the last ones are stored
    void DrawStateDefaults(StoreOverlay& memory, uint32_t state, bool wordFirst)
    {
        uint32_t one = objects::Load32(kRealOne), zero = objects::Load32(kRealZero);
        // The color: white, and solid
        for (uint32_t o = 32; o <= 44; o += 4)
            memory.Store32(state + o, one);
        // What is drawn isn't moved or turned; its size is 1
        const uint32_t offsets[] = { 48, 52, 56, 60, 64, 68, 72, 76, 80, 84, 88, 92, 96, 100 };
        for (uint32_t o : offsets)
            memory.Store32(state + o, (o == 60 || o == 64 || o == 84) ? one : zero);
        // The functions that use this don't all write in the same order
        if (wordFirst)
            memory.Store32(state + 108, 0);
        memory.Store16(state + 104, 0);
        memory.Store16(state + 106, 0);
        if (!wordFirst)
            memory.Store32(state + 108, 0);
    }
}

// Fills in the usual values for drawing something: white, not moved, not turned, size 1.
//   In:  r4 record (112 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8248B028, draw_state_initialize, {
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, ctx.r4.u32, false);
    return ctx.r3.u32;
})

// Fills in the usual values for drawing something, and what is to be drawn as one word.
//   In:  r3 element of the menu {+288}; r4 record (112 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E5638, draw_state_initialize_from_word, {
    uint32_t source = ctx.r3.u32, state = ctx.r4.u32;
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, state, true);
    // The original sets the color twice
    uint32_t one = objects::Load32(kRealOne);
    for (uint32_t o = 32; o <= 44; o += 4)
        memory.Store32(state + o, one);
    memory.Store32(state + 108, memory.Load32(source + 288));
    return source;
})

// Fills in the usual values for drawing something, and two short numbers of what is to be drawn.
//   In:  r3 element of the menu {+276, +278}; r4 record (112 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E6908, draw_state_initialize_from_pair, {
    uint32_t source = ctx.r3.u32, state = ctx.r4.u32;
    StoreOverlay memory(stores);
    DrawStateDefaults(memory, state, false);
    memory.Store16(state + 104, memory.Load16(source + 276));
    memory.Store16(state + 106, memory.Load16(source + 278));
    return source;
})

// Fills in the usual values of a record for drawing: everything 0, but white and with size 1.
//   In:  r3 record (112 bytes)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E4C10, draw_record_initialize, {
    uint32_t record = ctx.r3.u32;
    uint32_t one = objects::Load32(kRealOne), zero = objects::Load32(kRealOne + 800);
    // First all to 0...
    for (uint32_t o = 4; o <= 16; o += 4)
        stores.Store32(record + o, 0);
    stores.Store64(record + 24, 0);
    for (uint32_t o = 32; o <= 72; o += 4)
        stores.Store32(record + o, 0);
    // "zero" and "one" are 0 and 1 as floats; the other places hold whole numbers
    stores.Store32(record + 76, zero);
    stores.Store32(record + 80, zero);
    stores.Store32(record + 84, one);
    for (uint32_t o = 88; o <= 100; o += 4)
        stores.Store32(record + o, 0);
    // ... then the color, and the size
    stores.Store32(record + 32, one);
    stores.Store16(record + 104, 0);
    stores.Store32(record + 36, one);
    stores.Store16(record + 106, 0);
    stores.Store32(record + 40, one);
    stores.Store32(record + 108, 0);
    stores.Store32(record + 44, one);
    // These are 1 as well
    stores.Store32(record + 64, one);
    stores.Store32(record + 60, one);
    stores.Store32(record + 100, zero);
    stores.Store32(record + 96, zero);
    return record;
})

// Clears a record of 104 bytes: everything 0, and NONE for two handles.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(824E18B8, record_104_clear, {
    uint32_t record = ctx.r3.u32;
    uint32_t zero = objects::Load32(kRealZero);
    // Everything is 0...
    for (uint32_t o = 0; o <= 28; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 28, zero);
    // ... but the links are "none"
    stores.Store32(record + 48, 0xFFFFFFFF);
    stores.Store32(record + 24, zero);
    stores.Store32(record + 20, zero);
    stores.Store32(record + 16, zero);
    // The second half in the same way
    for (uint32_t o = 52; o <= 96; o += 4)
        stores.Store32(record + o, 0);
    stores.Store32(record + 100, 0xFFFFFFFF);
    // The original sets these twice
    const uint32_t again[] = { 52, 56, 64, 68, 76, 80, 88, 92 };
    for (uint32_t o : again)
        stores.Store32(record + o, 0);
    return record;
})

namespace
{
    // Fills in a small record. (The code of record_44_initialize.) The original leaves a word on the stack on the
    // way; so do we
    uint32_t Record44Initialize(StoreOverlay& memory, uint32_t record, uint32_t sp)
    {
        memory.Store32(record + 0, 0);
        // The original first makes the values on its stack, and then copies them. We leave the same on the stack
        memory.Store32(sp - 12, kDefaultPointer);
        // Mostly 0; the stack gets its copies in between, in the order of the original
        memory.Store32(record + 4, 0);
        memory.Store16(record + 8, 0);
        memory.Store16(record + 10, 0);
        memory.Store16(sp - 32, 0);
        memory.Store32(record + 12, 0);
        memory.Store16(sp - 30, 0);
        memory.Store32(record + 16, 0);
        memory.Store16(sp - 28, 0);
        memory.Store32(record + 20, 0);
        memory.Store16(sp - 26, 0);
        memory.Store32(record + 24, 0);
        // A definition's reference is four words: its kind ('bmp3', a bitmap), an empty name, 0, and
        // NONE
        memory.Store32(sp - 16, kDefaultTag);
        memory.Store32(sp - 8, 0);
        memory.Store32(sp - 4, 0xFFFFFFFF);
        // Copy that from the stack into the record
        uint32_t high = memory.Load32(sp - 32), low = memory.Load32(sp - 28);
        uint32_t a = memory.Load32(sp - 16), b = memory.Load32(sp - 12), c = memory.Load32(sp - 8);
        memory.Store32(record + 28, 0);
        uint32_t d = memory.Load32(sp - 4);
        memory.Store32(record + 32, 0);
        memory.Store32(record + 36, 0);
        memory.Store32(record + 40, 0);
        // Copy them
        memory.Store32(record + 12, high);
        memory.Store32(record + 16, low);
        memory.Store32(record + 20, high);
        memory.Store32(record + 24, low);
        memory.Store32(record + 28, a);
        memory.Store32(record + 32, b);
        memory.Store32(record + 36, c);
        memory.Store32(record + 40, d);
        return record;
    }
}

// Fills a record of 44 bytes with its usual values: mostly 0.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8248E160, record_44_initialize, {
    StoreOverlay memory(stores);
    return Record44Initialize(memory, ctx.r3.u32, ctx.r1.u32);
})

// Fills in the usual values of a larger record, which has one of 44 bytes in it.
//   In:  r3 record
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8248E0A8, record_60_initialize, {
    StoreOverlay memory(stores);
    uint32_t record = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 128, inner = record + 16;
    // What the original function leaves on the stack
    h3::native::cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // The first four words
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(record + 4 * i, 0);
    // The smaller record that is inside this one
    Record44Initialize(memory, inner, frame);
    // And what comes after it, with one more empty reference to a bitmap ('bmp3')
    memory.Store32(frame + 88, 0);
    memory.Store32(inner + 44, 0);
    memory.Store32(inner + 48, 0);
    memory.Store32(inner + 52, 0);
    memory.Store32(inner + 56, 0);
    memory.Store16(inner + 76, 0);
    // The empty reference: its kind ("bmp3"), its name, and "none" for the definition itself
    memory.Store32(frame + 84, kDefaultPointer);
    memory.Store32(frame + 80, 0x626D7033);
    memory.Store16(inner + 78, 0);
    memory.Store16(inner + 80, 0);
    memory.Store16(inner + 82, 0);
    memory.Store32(frame + 92, 0xFFFFFFFF);
    // 0x626D7033 is "bmp3": the kind of the record
    uint32_t words[4];
    // The four words that every such record begins with
    for (uint32_t i = 0; i < 4; i++)
        words[i] = memory.Load32(frame + 80 + 4 * i);
    memory.Store32(inner + 84, 0);
    memory.Store32(inner + 88, 0);
    // No picture yet
    memory.Store32(inner + 56, 0xFFFFFFFF);
    memory.Store32(inner + 72, 0xFFFFFFFF);
    for (uint32_t i = 0; i < 4; i++)
        memory.Store32(record + 4 * i, words[i]);
    return record;
})

// Gives the size of an element of the menu, made larger or smaller by its scale.
//   In:  r3 element {+112 four numbers, +272 scale for each}; r4 where to put it
//   Out: r3 = where it was put
// (name unconfirmed)
H3_REPLACE_STORES(824E5F40, ui_record_get_scaled_bounds, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t record = ctx.r3.u32, out = ctx.r4.u32;
    StoreOverlay memory(stores);
    double values[4];
    for (uint32_t i = 0; i < 4; i++)
    {
        memory.Store32(out + 4 * i, memory.Load32(record + 112 + 4 * i));
        values[i] = Real(memory, out + 4 * i);
    }
    // The last value is read again after the third product is stored.
    for (uint32_t i = 0; i < 4; i++)
    {
        double scale = Real(memory, record + 272 + 4 * i);
        double value = i == 3 ? Real(memory, out + 12) : values[i];
        // Two times "not a number": let the original function handle it
        if (std::isnan(scale) && std::isnan(value))
            return std::nullopt;
        memory.Store32(out + 4 * i, SingleBits(Single(scale * value)));
    }
    return out;
})

// Works out where on a picture a place is that is given as -1 to 1 (left to right, bottom to top).
//   In:  r3 {+4 x, +8 y, +12 to +24 four numbers to copy}; r4 record {+52 to +64 the picture's borders; the rest is
//        filled in}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8249D718, rectangle_from_center_extents, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t source = ctx.r3.u32, out = ctx.r4.u32;
    double sy = Real(source + 8), sx = Real(source + 4);
    double y0 = Real(out + 60), y1 = Real(out + 64), x0 = Real(out + 52), x1 = Real(out + 56);
    // With "not a number" ours could be another kind of it: let the original function handle it
    int nans = 0;
    // One of them may be "not a number"; with two of them it isn't certain which one comes out
    for (double v : { sy, sx, y0, y1, x0, x1 })
    {
        if (std::isnan(v))
            nans++;
        else if (!std::isfinite(v))
            return std::nullopt;
    }
    if (nans > 1)
        return std::nullopt;
    // These four numbers are copied just as they are
    uint32_t c24 = objects::Load32(source + 24), c20 = objects::Load32(source + 20);
    uint32_t c16 = objects::Load32(source + 16), c12 = objects::Load32(source + 12);
    double one = Real(kRealOne), half = Real(kRealHalf);
    uint32_t zero = SingleBits(Real(kRealZero));
    // From "-1 to 1" to "0 to 1": plus 1, and half of that...
    double fy = Single(sy + one), fx = Single(sx + one);
    stores.Store32(out + 8, zero);
    stores.Store32(out + 28, zero);
    stores.Store32(out + 32, zero);
    stores.Store32(out + 36, zero);
    stores.Store32(out + 40, zero);
    // How far apart are the borders?
    double dy = Single(y1 - y0);
    fy = Single(fy * half);
    stores.Store32(out + 16, objects::FloatRegisterBits(c24));
    fx = Single(fx * half);
    stores.Store32(out + 12, objects::FloatRegisterBits(c20));
    double dx = Single(x1 - x0);
    stores.Store32(out + 24, objects::FloatRegisterBits(c16));
    stores.Store32(out + 20, objects::FloatRegisterBits(c12));
    // ... then to a place between the two borders: from the first one on, that part of the way
    stores.Store32(out + 4, SingleBits(Single(fy * dy + y0)));
    stores.Store32(out + 0, SingleBits(Single(fx * dx + x0)));
    return source;
})

// Prepares numbers for blurring a picture: where to look, and how much each place counts. The graphics chip can mix
// two neighboring points in one step if it is asked for a place between them, so ten points need only five steps.
//   In:  r3 how much each of ten points counts; r4 where to put five places {x, y, how much, 0}; r6 1 sideways, 0 up
//        and down; f1 the other coordinate
//   Out: r3 = behind the last of the ten numbers
// (name unconfirmed)
H3_REPLACE_STORES(824562C0, gradient_table_build, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    uint32_t pairs = ctx.r3.u32, out = ctx.r4.u32, sp = ctx.r1.u32;
    bool flag = uint8_t(ctx.r6.u32) != 0;
    double f1 = ctx.f1.f64;
    StoreOverlay memory(stores);
    // Five steps, each of them for two points
    double zero = Real(kRealZero), four = Real(kRealFour), half = Real(kRealHalf);
    uint32_t zeroBits = SingleBits(zero);
    for (int32_t i = 0; i < 10; i += 2, pairs += 8, out += 16)
    {
        double a = Real(memory, pairs + 0), b = Real(memory, pairs + 4);
        if (std::isnan(a) && std::isnan(b))
            return std::nullopt;
        // How much do both count together?
        double s = Single(b + a);
        double v = half;
        if (s > zero)
        {
            // The more one counts, the nearer to it
            double q = Single(a / s);
            // The original leaves the number on the stack; so do we
            stores.Store64(sp - 16, uint64_t(int64_t(i)));
            double t = Single(Single(double(int64_t(i))) - four);
            v = Single(t - q);
        }
        memory.Store32(out + 0, SingleBits(flag ? v : f1));
        memory.Store32(out + 4, SingleBits(flag ? f1 : v));
        memory.Store32(out + 8, SingleBits(s));
        memory.Store32(out + 12, zeroBits);
    }
    return pairs;
})

// Sets a picture that is drawn to a texture: how wide its view is.
//   In:  f1 angle in degrees; kept within 1 to 179.9
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8244D370, texture_camera_set_field_of_view, {
    if (ppc::FlushModeOn())
        return std::nullopt;
    // Slot 164 keeps the camera for such pictures. +24 = 0: what was worked out from the old angle is no longer right
    uint32_t globals = objects::TlsSlot(ctx, 164);
    double degrees = ctx.f1.f64;
    double clamped = Real(kRealOne);
    stores.Store32(globals + 24, 0);
    // Not less than 1 degree, and not more than 179.9
    if (degrees > clamped)
    {
        clamped = Real(kMaximumAngle);
        if (degrees < clamped)
            clamped = degrees;
    }
    // Degrees times pi / 180
    stores.Store32(globals + 88, SingleBits(Single(clamped * Real(kDegreesToRadians))));
    return ctx.r3.u32;
})
