// Questions about pictures ("bitmaps"): which picture belongs to a frame of an animation, where in a large picture is a
// small one, how large is it, and which texture of the GPU holds it.
//
// A bitmap's definition can hold many pictures. A "sequence" is a list of them that belong together; its frames are whole
// pictures, or "sprites": rectangles in one large picture. The rectangles are given from 0 to 1 (left, right, top, bottom).
// A sequence's number and a frame's number may be too large: they then begin again at 0 (the remainder of a division).
//
// Some of these functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <optional>

H3_GAME_FUNCTION(8215FE58, resource_get_if_loaded);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(822A5F40, bitmap_get_sequence_bitmap_index);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    constexpr uint32_t kSpriteBytes = 0x20;
    constexpr uint32_t kSpriteBounds = 0x08;  // left, right, top, bottom
}

// Gives which picture of a bitmap belongs to a frame of a sequence.
//   In:  r3 bitmap, or NONE; r4 sequence; r5 frame
//   Out: r3 = the picture's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(822A5F40, bitmap_get_sequence_bitmap_index, {
    const uint32_t bitmap = ctx.r3.u32;
    if (bitmap == kNone)
        return kNone;
    const host::bitmap_tag* tag = tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& sequences = tag->bitmap.sequences;
    if (sequences.storedCount <= 0)
        return 0u;
    // Too large: begin again at 0
    const int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sequence = sequences[sequenceIndex];
    const int32_t frame = int16_t(ctx.r5.u32);
    int32_t result;
    const int32_t bitmapCount = sequence.bitmap_count;
    // Its frames are whole pictures
    if (bitmapCount > 0)
        result = frame % bitmapCount + int32_t(sequence.first_bitmap_index);
    else
    {
        if (sequence.sprites.storedCount == 0)
            return uint32_t(frame);
        if (frame < 0 || frame >= sequence.sprites.count)
            return std::nullopt;
        // They are rectangles: in which picture?
        result = sequence.sprites[frame].bitmap_index;
    }
    return uint32_t(result != -1 ? result : frame);
})

// Gives the rectangle of a frame of a sequence.
//   In:  r3 bitmap, or NONE; r4 sequence; r5 frame
//   Out: r3 = address of left, right, top, bottom; 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(822A5EB8, bitmap_get_sequence_sprite_bounds, {
    const uint32_t bitmap = ctx.r3.u32;
    if (bitmap == kNone)
        return 0u;
    const host::bitmap_tag* tag = tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // A sequence is an animation: a row of pictures (sprites)
    const auto& sequences = tag->bitmap.sequences;
    if (sequences.storedCount <= 0)
        return 0u;
    // Past the last sequence it begins with the first one again
    const int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sprites = sequences[sequenceIndex].sprites;
    if (sprites.storedCount == 0)
        return 0u;
    // Too large: begin again at 0
    const int32_t frame = int32_t(int16_t(ctx.r5.u32)) % sprites.storedCount;
    return sprites.address + uint32_t(frame) * kSpriteBytes + kSpriteBounds;  // address only, unchecked like the original
})

// Gives the picture that belongs to a frame of a sequence: its size, its format and so on.
//   In:  r3 bitmap; r4 sequence; r5 frame
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6000, bitmap_get_sequence_image, {
    constexpr uint32_t kImageBytes = 48;
    const uint32_t bitmap = ctx.r3.u32;
    // Which picture is it? The sequence and the sprite say so
    const int32_t index = int32_t(Call(ctx, base, bitmap_get_sequence_bitmap_index, bitmap, ctx.r4.u32, ctx.r5.u32));
    if (index == -1 || index < 0)
        return 0u;
    const host::bitmap_tag* tag = tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& images = tag->bitmap.bitmaps;
    if (index >= images.storedCount)
        return 0u;
    // 48 bytes each
    return images.address + uint32_t(index) * kImageBytes;
})

// Gives how many times a picture is wider than high, or higher than wide.
//   In:  r3 bitmap, or NONE; r4 picture; r5 where to put the two factors {+0 how many times higher, +4 how many times wider}; the other one is
//          1, or both if there is no such picture
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8245BFB0, bitmap_get_image_aspect_scale, {
    const uint32_t bitmap = ctx.r3.u32, picture = ctx.r4.u32, out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    StoreFloat(out, Real(kOne));
    StoreFloat(out + 4, Real(kOne));
    if (bitmap == kNone)
        return bitmap;
    const uint32_t definition = TagData(bitmap);
    if (int32_t(picture) < 0 || int32_t(picture) >= int32_t(Load32(definition + 96)))
        return bitmap;
    // A picture has 48 bytes {+4 width, +6 height}
    const uint32_t image = Load32(definition + 100) + picture * 48;
    const int32_t width = int16_t(Load16(image + 4)), height = int16_t(Load16(image + 6));
    // These are whole numbers, so 3 to 2 gives 1; as in the original
    if (height != 0 && width > height)
        StoreFloat(out + 4, width / height);
    else if (width != 0 && height > width)
        StoreFloat(out, height / width);
    return bitmap;
})

// Gathers all that is needed to draw a small picture: which large one it is in, where, and how large it is.
//   In:  r3 bitmap, or NONE; r4 sequence; r5 which of its small pictures; r6 where to put it {bitmap, picture, its width and height in pixels,
//          the rectangle in it (left, right, top, bottom from 0 to 1), the small picture's width and height in pixels}
//   Out: r3 = 1, or 0 for no bitmap
// (name unconfirmed)
H3_REPLACE_INT(8249D4B0, bitmap_get_sprite_bounds, {
    const uint32_t bitmap = ctx.r3.u32, sequenceNumber = ctx.r4.u32, which = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    // For no bitmap: a whole picture of 1 by 1
    Store32(out, kNone);
    Store32(out + 4, kNone);
    Store32(out + 8, 1);
    Store32(out + 12, 1);
    uint32_t place = out + 16;
    for (const double number : {zero, one, zero, one, one, one})
    {
        StoreFloat(place, number);
        place += 4;
    }
    if (bitmap == kNone)
        return 0u;
    double left = zero, right = one, top = zero, bottom = one;
    int32_t picture = 0, border = 0;
    const uint32_t definition = TagData(bitmap);
    if (int32_t(sequenceNumber) < int32_t(Load32(definition + 84)))
    {
        // A sequence has 64 bytes {+32 its first picture, +52 how many small ones, +56 those}. Stay within the pictures that there are
        const uint32_t sequence = Load32(definition + 88) + sequenceNumber * 64;
        const int32_t last = int32_t(Load32(definition + 96)) - 1;
        picture = std::min<int32_t>(std::max<int32_t>(int16_t(Load16(sequence + 32)), 0), last);
        if (int32_t(Load32(sequence + 52)) > 0)
        {
            // A small picture has 32 bytes {+0 in which large one, +8 its rectangle}
            const uint32_t small = Load32(sequence + 56) + which * kSpriteBytes, rectangle = small + kSpriteBounds;
            border = int16_t(Load16(definition + 6));
            picture = int16_t(Load16(small));
            left = Real(rectangle);
            right = Real(rectangle + 4);
            top = Real(rectangle + 8);
            bottom = Real(rectangle + 12);
        }
    }
    // The large picture says how large it is
    Store32(out, bitmap);
    Store32(out + 4, picture);
    const uint32_t image = Load32(definition + 100) + uint32_t(picture) * 48;
    const int32_t width = int16_t(Load16(image + 4)), height = int16_t(Load16(image + 6));
    Store32(out + 8, width);
    Store32(out + 12, height);
    if (border != 0)
    {
        // There is a border around each small picture: leave it out on all four sides. It is given in pixels, so divide by the size
        const double pixels = Single(double(border));
        const double across = Single(pixels / Single(double(width))), down = Single(pixels / Single(double(height)));
        left = Single(left + across);
        right = Single(right - across);
        top = Single(top + down);
        bottom = Single(bottom - down);
    }
    StoreFloat(out + 16, left);
    StoreFloat(out + 20, right);
    StoreFloat(out + 24, top);
    StoreFloat(out + 28, bottom);
    // From 0-to-1 to pixels
    StoreFloat(out + 32, Single(Single(right - left) * Single(double(width))));
    StoreFloat(out + 36, Single(Single(bottom - top) * Single(double(height))));
    return 1u;
})

namespace
{
    // The resources (corners of models, pictures) that are loaded now, as this thread sees them: {.., +4 their entries for the GPU, ..,
    // +12 what is known about each, .., +20 their numbers}
    uint32_t LoadedResources(const PPCContext& ctx)
    {
        constexpr uint32_t kOfEachThread = 0x2B074;
        return Load32(Load32(Load32(kDataLoader) + kOfEachThread) + TlsSlot(ctx, tls::kThreadIndex) * 4);
    }
}

// Gives the GPU's texture that holds a picture.
//   In:  r3 bitmap; r4 picture; r5 where to put the texture; r6 where to put the picture's address; r7 where to put its entry in the table of
//          loaded things, or 0
//   Out: r3 = 1, or 0 when it isn't loaded
// (name unconfirmed)
H3_REPLACE_INT(821677A0, bitmap_get_image_texture, {
    const uint32_t bitmap = ctx.r3.u32, picture = ctx.r4.u32, textureOut = ctx.r5.u32, imageOut = ctx.r6.u32, entryOut = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kSharesTexture = 0x40, kTextureBytes = 52;
    // A picture {+9 flags, +22 which shared texture, +23 which of the two in it}
    const uint32_t definition = TagData(bitmap), image = Load32(definition + 100) + picture * 48;
    const bool isShared = (Load8(image + 9) & kSharesTexture) != 0;
    // Two small pictures can share one texture {+152 how many, +156 those}. Else each has one of its own {+140 how many, +144 those}
    const uint32_t list = definition + (isShared ? 152 : 140), which = isShared ? Signed8(Load8(image + 22)) : picture;
    if (int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(list)))
        return 0u;
    // A place with the number of the resource, whose lower half is its place in the lists of the loaded ones
    const uint32_t name = Load32(list + 4) + which * 8, resource = Call(ctx, base, resource_get_if_loaded, name);
    if (entryOut != 0)
        Store64(entryOut, Load64(Load32(LoadedResources(ctx) + 4) + (Load32(name) & 0xFFFF) * 8));
    if (resource == 0)
        return 0u;
    Store32(imageOut, image);
    Store32(textureOut, Load32(resource + 4) + (isShared ? Signed8(Load8(image + 23)) * kTextureBytes : 0));
    return 1u;
})

// Gives the GPU's texture for a bitmap that a list names.
//   In:  r3 where to put it, NONE when it isn't loaded; r4 {+4 the list (20 bytes each, +16 the bitmap)}; r5 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82185FF0, bitmap_reference_get_image_texture, {
    const uint32_t out = ctx.r3.u32, owner = ctx.r4.u32, which = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Store32(out, kNone);
    const uint32_t bitmap = Load32(Load32(owner + 4) + which * 20 + 16);
    // Its first picture. The picture's address isn't wanted, but there must be a place for it
    Call(ctx, base, bitmap_get_image_texture, bitmap, 0u, out, frame.Address(0), 0u);
    return out;
})

#endif
