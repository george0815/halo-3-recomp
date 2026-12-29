// Preparing records for drawing, mostly for the menus: usual values, sizes, places, and the angle of view.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(8248E160, record_44_initialize);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kFour = 0x8202A1A4;  // 4.0
    constexpr uint32_t kDegreesToRadians = 0x82024FD4;  // 0.017453292: pi / 180: from degrees to radians
    constexpr uint32_t kMaximumAngle = 0x82058614;  // 179.9

    constexpr uint32_t kEmptyText = 0x820009C0;
    // Kinds of definitions, as four letters: "wacd" (gui_widget_animation_collection_definition) and "bmp3" (gui_bitmap_widget_definition)
    constexpr uint32_t kAnimationList = 0x77616364, kMenuPicture = 0x626D7033;

    // The usual values for drawing something {+32 color, +48 to +100 how it is moved, turned and scaled, +104 and +106 which part, +108 what}: white
    // and solid, not moved or turned, size 1
    void DrawStateDefaults(uint32_t state)
    {
        for (uint32_t offset = 32; offset < 48; offset += 4)
            Store32(state + offset, Load32(kOne));
        for (uint32_t offset = 48; offset < 104; offset += 4)
            Store32(state + offset, Load32(offset == 60 || offset == 64 || offset == 84 ? kOne : kZero));
        Store32(state + 104, 0);
        Store32(state + 108, 0);
    }

    // A reference to a definition that isn't there: its kind, an empty name, 0, and NONE for the definition itself
    void EmptyReference(uint32_t reference, uint32_t kind)
    {
        Store32(reference, kind);
        Store32(reference + 4, kEmptyText);
        Store32(reference + 8, 0);
        Store32(reference + 12, kNone);
    }
}

// Fills in the usual values for drawing something: white, not moved, not turned, size 1.
//   In:  r4 record (112 bytes, see DrawStateDefaults)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8248B028, draw_state_initialize, {
    const uint32_t unused = ctx.r3.u32, state = ctx.r4.u32;
    DrawStateDefaults(state);
    return unused;
})

// Fills in the usual values for drawing something, and what is to be drawn as one word.
//   In:  r3 element of the menu {+288}; r4 record (112 bytes, see DrawStateDefaults)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E5638, draw_state_initialize_from_word, {
    const uint32_t element = ctx.r3.u32, state = ctx.r4.u32;
    DrawStateDefaults(state);
    Store32(state + 108, Load32(element + 288));
    return element;
})

// Fills in the usual values for drawing something, and two short numbers of what is to be drawn.
//   In:  r3 element of the menu {+276, +278}; r4 record (112 bytes, see DrawStateDefaults)
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E6908, draw_state_initialize_from_pair, {
    const uint32_t element = ctx.r3.u32, state = ctx.r4.u32;
    DrawStateDefaults(state);
    Store16(state + 104, Load16(element + 276));
    Store16(state + 106, Load16(element + 278));
    return element;
})

// Fills in the usual values of a record for drawing: everything 0, but white and with size 1.
//   In:  r3 record (112 bytes, see DrawStateDefaults) {+4 four words, +24 a number with 64 bits}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E4C10, draw_record_initialize, {
    const uint32_t state = ctx.r3.u32;
    FillWords(state + 4, 0, 4);
    Store64(state + 24, 0);
    DrawStateDefaults(state);
    return state;
})

// Clears a record of 104 bytes: everything 0, and NONE for two handles.
//   In:  r3 record {+48 and +100 the handles}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(824E18B8, record_104_clear, {
    const uint32_t record = ctx.r3.u32;
    // (+32 to +44 stay as they are)
    FillWords(record, 0, 8);
    Store32(record + 48, kNone);
    FillWords(record + 52, 0, 12);
    Store32(record + 100, kNone);
    return record;
})

// Fills a record of 44 bytes with its usual values: mostly 0.
//   In:  r3 record {+0 seven words, +28 a reference to a list of animations}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8248E160, record_44_initialize, {
    const uint32_t record = ctx.r3.u32;
    // Zeros for two of the words, and the reference, are first made on the stack
    const uint32_t zeros = ctx.r1.u32 - 32, reference = ctx.r1.u32 - 16;
    Store64(zeros, 0);
    EmptyReference(reference, kAnimationList);
    FillWords(record, 0, 7);
    Copy(record + 28, reference, 16);
    return record;
})

// Fills in the usual values of a larger record, which has one of 44 bytes in it.
//   In:  r3 record {+0 a reference to a picture of the menu, +16 the smaller record, +60 to +107 its own values, +72 and +88 handles}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8248E0A8, record_60_initialize, {
    const uint32_t record = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    FillWords(record, 0, 4);
    Call(ctx, base, record_44_initialize, record + 16);
    FillWords(record + 60, 0, 3);
    // No picture yet
    Store32(record + 72, kNone);
    Store32(record + 88, kNone);
    FillWords(record + 92, 0, 4);
    // The reference is first made on the stack
    const uint32_t reference = frame.Address(0);
    EmptyReference(reference, kMenuPicture);
    Copy(record, reference, 16);
    return record;
})

// Gives the size of an element of the menu, made larger or smaller by its scale.
//   In:  r3 element {+112 four numbers, +272 scale for each}; r4 where to put them
//   Out: r3 = where they were put
// (name unconfirmed)
H3_REPLACE_INT(824E5F40, ui_record_get_scaled_bounds, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t element = ctx.r3.u32, out = ctx.r4.u32;
    Copy(out, element + 112, 16);
    for (uint32_t i = 0; i < 16; i += 4)
        StoreFloat(out + i, Single(Real(element + 272 + i) * Real(out + i)));
    return out;
})

// Works out where on a picture a place is that is given as -1 to 1 (left to right, bottom to top).
//   In:  r3 {+4 x, +8 y, +12 to +24 four numbers to copy}; r4 record {+52 left, +56 right, +60 and +64 the borders for y; the rest is filled
//          in}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8249D718, rectangle_from_center_extents, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t place = ctx.r3.u32, out = ctx.r4.u32;
    const double left = Real(out + 52), right = Real(out + 56), bottom = Real(out + 60), top = Real(out + 64);
    // From "-1 to 1" to "0 to 1": plus 1, and half of that
    const double x = Single(Single(Real(place + 4) + Real(kOne)) * Real(kHalf)), y = Single(Single(Real(place + 8) + Real(kOne)) * Real(kHalf));
    // These four are copied in the opposite order
    const double copied[] = {Real(place + 20), Real(place + 24), Real(place + 12), Real(place + 16)};
    for (uint32_t i = 0; i < 4; i++)
        StoreFloat(out + 12 + i * 4, copied[i]);
    for (uint32_t offset : {8u, 28u, 32u, 36u, 40u})
        StoreFloat(out + offset, Real(kZero));
    // Then to a place between the two borders: from the first one on, that part of the way
    StoreFloat(out + 4, Single(y * Single(top - bottom) + bottom));
    StoreFloat(out, Single(x * Single(right - left) + left));
    return place;
})

// Prepares numbers for blurring a picture: where to look, and how much each place counts. The graphics chip can mix two neighboring points in one
// step if it is asked for a place between them, so ten points need only five steps.
//   In:  r3 how much each of the ten points counts; r4 where to put five times {x, y, how much, 0}; f1 the coordinate that stays the same; r6
//          1 for a step to the side, 0 for one up or down
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824562C0, gradient_table_build, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t counts = ctx.r3.u32, out = ctx.r4.u32, isSideways = ctx.r6.u32;
    constexpr uint32_t kPoints = 10;
    const double stays = ctx.f1.f64;
    for (uint32_t i = 0; i < kPoints; i += 2)
    {
        // How much do both count together? The more one of them counts, the nearer to it. The points lie from -4 to 5
        const uint32_t pair = counts + i * 4, step = out + i * 8;
        const double first = Real(pair), together = Single(Real(pair + 4) + first);
        double place = Real(kHalf);
        if (together > Real(kZero))
        {
            // The number goes over the stack
            Store64(ctx.r1.u32 - 16, i);
            place = Single(Single(double(i) - Real(kFour)) - Single(first / together));
        }
        StoreFloat(step, True(isSideways) ? place : stays);
        StoreFloat(step + 4, True(isSideways) ? stays : place);
        StoreFloat(step + 8, together);
        StoreFloat(step + 12, Real(kZero));
    }
    return counts + kPoints * 4;
})

// Sets how wide the view of the camera is that draws a picture into a texture.
//   In:  f1 angle in degrees; kept within 1 to 179.9
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8244D370, texture_camera_set_field_of_view, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t unused = ctx.r3.u32;
    // +24 = 0: what was worked out from the old angle is no longer right
    const uint32_t camera = TlsSlot(ctx, tls::kTextureCamera);
    Store32(camera + 24, 0);
    const double degrees = ctx.f1.f64 > Real(kOne) ? (ctx.f1.f64 < Real(kMaximumAngle) ? ctx.f1.f64 : Real(kMaximumAngle)) : Real(kOne);
    StoreFloat(camera + 88, Single(degrees * Real(kDegreesToRadians)));
    return unused;
})
