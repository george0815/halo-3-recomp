// Questions about pictures ("bitmaps"): which picture belongs to a frame of an animation, where in a large picture is a
// small one, how large is it, and which texture of the GPU holds it.
//
// A bitmap's definition can hold many pictures. A "sequence" is a list of them that belong together; its frames are whole
// pictures, or "sprites": rectangles in one large picture. The rectangles are given from 0 to 1 (left, right, top, bottom).
// A sequence's number and a frame's number may be too large: they then begin again at 0 (the remainder of a division).
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

PPC_EXTERN_FUNC(sub_822A5F40);  // bitmap_get_sequence_bitmap_index (below)

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kSpriteBytes = 0x20;
    constexpr uint32_t kSpriteBounds = 0x08;  // left, right, top, bottom
}

// Gives which picture of a bitmap belongs to a frame of a sequence.
//   In:  r3 bitmap, or NONE; r4 sequence; r5 frame
//   Out: r3 = the picture's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(822A5F40, bitmap_get_sequence_bitmap_index, {
    uint32_t bitmap = ctx.r3.u32;
    if (bitmap == kNone)
        return kNone;
    const host::bitmap_tag* tag = h3::native::tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& sequences = tag->bitmap.sequences;
    if (sequences.storedCount <= 0)
        return 0u;
    // Too large: begin again at 0
    int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sequence = sequences[sequenceIndex];
    int32_t frame = int16_t(ctx.r5.u32);
    int32_t result;
    int32_t bitmapCount = sequence.bitmap_count;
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
    uint32_t bitmap = ctx.r3.u32;
    if (bitmap == kNone)
        return 0u;
    const host::bitmap_tag* tag = h3::native::tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // A sequence is an animation: a row of pictures (sprites)
    const auto& sequences = tag->bitmap.sequences;
    if (sequences.storedCount <= 0)
        return 0u;
    // Past the last sequence it begins with the first one again
    int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sprites = sequences[sequenceIndex].sprites;
    if (sprites.storedCount == 0)
        return 0u;
    // Too large: begin again at 0
    int32_t frame = int32_t(int16_t(ctx.r5.u32)) % sprites.storedCount;
    return sprites.address + uint32_t(frame) * kSpriteBytes + kSpriteBounds;  // address only, unchecked like the original
})

// Gives the picture that belongs to a frame of a sequence: its size, its format and so on.
//   In:  r3 bitmap; r4 sequence; r5 frame
//   Out: r3 = address, or 0
// (name unconfirmed)
H3_REPLACE_INT(822A6000, bitmap_get_sequence_image, {
    constexpr uint32_t kImageBytes = 48;
    uint32_t bitmap = ctx.r3.u32;
    // Which picture is it? The sequence and the sprite say so
    int32_t index = int32_t(h3::native::Call(ctx, base, sub_822A5F40, bitmap, ctx.r4.u32, ctx.r5.u32));
    if (index == -1 || index < 0)
        return 0u;
    const host::bitmap_tag* tag = h3::native::tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& images = tag->bitmap.bitmaps;
    if (index >= images.storedCount)
        return 0u;
    // 48 bytes each
    return images.address + uint32_t(index) * kImageBytes;
})

// Gives how much wider than high a picture is, or how much higher than wide.
//   In:  r3 bitmap, or NONE; r4 picture; r5 where to put the two factors
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8245BFB0, bitmap_get_image_aspect_scale, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    uint32_t datum = ctx.r3.u32, out = ctx.r5.u32;
    int32_t index = int32_t(ctx.r4.u32);
    namespace objects = h3::native::objects;
    if (run == h3::native::Run::Check)
        stores.Watch(out, 8);
    uint32_t one = objects::Load32(kRealOne);
    // Begin with 1 for both
    stores.Store32(out, one);
    stores.Store32(out + 4, one);
    // No picture, or a number that isn't in the list: leave it at that
    if (datum == kNone)
        return datum;
    uint32_t tag = objects::RawTagAddress(datum);
    if (index < 0 || index >= int32_t(objects::Load32(tag + 96)))
        return datum;
    // Each picture has 48 bytes, with its width and height
    uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
    int32_t height = objects::LoadS16(image + 6);
    int32_t width = objects::LoadS16(image + 4);
    // These are whole numbers, so 3:2 gives 1; as in the original
    if (height != 0 && width > height)
        stores.StoreFloat(out + 4, float(width / height));
    else if (width != 0 && height > width)
        stores.StoreFloat(out, float(height / width));
    return datum;
})

// Gathers all that is needed to draw a small picture: which large one it is in, where, and how large it is.
//   In:  r3 bitmap, or NONE; r4 sequence; r5 which one; r6 where to put it (10 words: bitmap, picture, width, height,
//        the rectangle, the small picture's width and height)
//   Out: r3 = 1, or 0 for no bitmap
// (name unconfirmed)
H3_REPLACE_STORES(8249D4B0, bitmap_get_sprite_bounds, {
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    uint32_t datum = ctx.r3.u32, sequenceIndex = ctx.r4.u32, spriteIndex = ctx.r5.u32, out = ctx.r6.u32;
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 40);
    // For no bitmap: a whole picture of 1 by 1
    const uint32_t defaults[10] = { kNone, kNone, 1, 1, zero, one, zero, one, one, one };
    for (uint32_t i = 0; i < 10; i++)
        stores.Store32(out + i * 4, defaults[i]);
    if (datum == kNone)
        return 0u;
    uint32_t bounds[4] = { zero, one, zero, one };
    int32_t index = 0, inset = 0;
    uint32_t tag = objects::RawTagAddress(datum);
    // There is such a sequence
    if (int32_t(sequenceIndex) < int32_t(objects::Load32(tag + 84)))
    {
        uint32_t sequence = objects::Load32(tag + 88) + (sequenceIndex << 6);
        int32_t first = objects::LoadS16(sequence + 32);
        int32_t last = int32_t(objects::Load32(tag + 96)) - 1;
        int32_t clamped = first > 0 ? first : 0;
        index = clamped >= last ? last : clamped;
        // It has rectangles
        if (int32_t(objects::Load32(sequence + 52)) > 0)
        {
            // The sprite (32 bytes) says which picture, and which rectangle in it
            uint32_t sprite = objects::Load32(sequence + 56) + (spriteIndex << 5);
            inset = objects::LoadS16(tag + 6);
            index = objects::LoadS16(sprite);
            for (uint32_t i = 0; i < 4; i++)
                bounds[i] = objects::Load32(sprite + kSpriteBounds + i * 4);
        }
    }
    stores.Store32(out + 4, uint32_t(index));
    stores.Store32(out, datum);
    // The picture says how large it is
    uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
    int32_t width = objects::LoadS16(image + 4), height = objects::LoadS16(image + 6);
    stores.Store32(out + 8, uint32_t(width));
    stores.Store32(out + 12, uint32_t(height));
    // The bits of a number, as a number
    auto real = [](uint32_t bits) {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    };
    double left = real(bounds[0]), right = real(bounds[1]), top = real(bounds[2]), bottom = real(bounds[3]);
    // There is a border around each small picture: leave it out. It is given in pixels
    if (inset != 0)
    {
        // From pixels to a part of the picture, 0 to 1, across and down
        double pixels = objects::Single(double(inset));
        double u = objects::Single(pixels / objects::Single(double(width)));
        double v = objects::Single(pixels / objects::Single(double(height)));
        // Make the rectangle smaller on all four sides
        left = objects::Single(left + u);
        right = objects::Single(right - u);
        top = objects::Single(top + v);
        bottom = objects::Single(bottom - v);
        bounds[0] = objects::SingleBits(left);
        bounds[1] = objects::SingleBits(right);
        bounds[2] = objects::SingleBits(top);
        bounds[3] = objects::SingleBits(bottom);
    }
    // From 0-to-1 to pixels
    double across = objects::Single(right - left), down = objects::Single(bottom - top);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + 16 + i * 4, bounds[i]);
    stores.Store32(out + 32, objects::SingleBits(objects::Single(across * objects::Single(double(width)))));
    stores.Store32(out + 36, objects::SingleBits(objects::Single(down * objects::Single(double(height)))));
    return 1u;
})

namespace
{
    // The per-thread texture resource table (0x8274B898 + 8 points at the resource globals, +0x2B074 an array of
    // tables by registered thread):
    // +4 64-bit entries, +12 resource words, +20 resource indexes, all by the low 16 bits of a resource handle
    // (sub_8215FE58's and sub_821677A0's walk).
    uint32_t TextureResourceTable(const PPCContext& ctx)
    {
        constexpr uint32_t kResourceGlobals = 0x8274B8A0;  // leads to what is known about the loaded file
        constexpr uint32_t kThreadTables = 0x2B074;
        // Each thread has a table of its own
        uint32_t tables = objects::Load32(objects::Load32(kResourceGlobals) + kThreadTables);
        return objects::Load32(tables + objects::TlsSlot(ctx, 116) * 4);  // TLS 116: registered thread index
    }

    // sub_8215FE58(r3 handle address): the resource word for the handle (+0), 0 for NONE or a handle without one.
    uint32_t TextureResource(const PPCContext& ctx, uint32_t handleAddress)
    {
        uint32_t handle = objects::Load32(handleAddress);
        if (handle == kNone)
            return 0;
        uint32_t table = TextureResourceTable(ctx);
        // The lower half of a handle is its place in the lists, 4 bytes each
        uint32_t slot = (handle & 0xFFFF) * 4;
        if (objects::Load32(objects::Load32(table + 20) + slot) == kNone)
            return 0;
        return objects::Load32(objects::Load32(table + 12) + slot);
    }

    // sub_821677A0's body: records its stores (r6's only when outImage isn't 0) and returns its r3.
    uint32_t BitmapImageTexture(const PPCContext& ctx, h3::native::GuestStores& stores, uint32_t datum, int32_t index,
        uint32_t outTexture, uint32_t outImage, uint32_t outHandle)
    {
        uint32_t tag = objects::RawTagAddress(datum);
        uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
        uint32_t handleAddress;
        // Two small pictures can share one texture
        bool interleaved = (objects::Load8(image + 9) & 0x40) != 0;
        if (interleaved)
        {
            int32_t texture = objects::LoadS8(image + 22);
            if (texture < 0 || texture >= int32_t(objects::Load32(tag + 152)))
                return 0;
            handleAddress = objects::Load32(tag + 156) + uint32_t(texture) * 8;
        }
        // The usual case: each picture has a texture of its own
        else
        {
            if (index < 0 || index >= int32_t(objects::Load32(tag + 140)))
                return 0;
            handleAddress = objects::Load32(tag + 144) + uint32_t(index) * 8;
        }
        // Is it loaded?
        uint32_t resource = TextureResource(ctx, handleAddress);
        // Give back the entry of the texture (8 bytes), if the caller wants it
        if (outHandle != 0)
        {
            uint32_t entries = objects::Load32(TextureResourceTable(ctx) + 4);
            uint32_t entry = entries + (objects::Load32(handleAddress) & 0xFFFF) * 8;
            stores.Store32(outHandle, objects::Load32(entry));
            stores.Store32(outHandle + 4, objects::Load32(entry + 4));
        }
        if (resource == 0)
            return 0;
        if (outImage != 0)
            stores.Store32(outImage, image);
        uint32_t texture = objects::Load32(resource + 4);
        // Which of the two? 52 bytes for each
        if (interleaved)
            texture += uint32_t(int32_t(objects::LoadS8(image + 23)) * 52);
        stores.Store32(outTexture, texture);
        return 1;
    }

    // Watches an output's bytes for the check (guest addresses only).
    void WatchOutput(h3::native::GuestStores& stores, h3::native::Run run, uint32_t address, uint32_t size)
    {
        if (run == h3::native::Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }
}

// Gives the GPU's texture that holds a picture.
//   In:  r3 bitmap; r4 picture; r5 where to put the texture; r6 where to put the picture's address; r7 where to put
//        its entry in the table of loaded things, or 0
//   Out: r3 = 1, or 0 when it isn't loaded
// (name unconfirmed)
H3_REPLACE_STORES(821677A0, bitmap_get_image_texture, {
    uint32_t outTexture = ctx.r5.u32, outImage = ctx.r6.u32, outHandle = ctx.r7.u32;
    // When we are being checked: compare these places, too
    WatchOutput(stores, run, outTexture, 4);
    WatchOutput(stores, run, outImage, 4);
    if (outHandle != 0)
        WatchOutput(stores, run, outHandle, 8);
    if (outImage == 0)
        return std::nullopt;  // the original stores through it unchecked
    // Other functions of this file need the same, so it is a helper
    return BitmapImageTexture(ctx, stores, ctx.r3.u32, int32_t(ctx.r4.u32), outTexture, outImage, outHandle);
})

// Gives the GPU's texture for a bitmap that a list names.
//   In:  r3 where to put it, NONE when it isn't loaded; r4 {+4 the list (20 bytes each, +16 bitmap)}; r5 which one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82185FF0, bitmap_reference_get_image_texture, {
    uint32_t out = ctx.r3.u32;
    WatchOutput(stores, run, out, 4);
    // Begin with "none"
    stores.Store32(out, kNone);
    uint32_t datum = objects::Load32(objects::Load32(ctx.r4.u32 + 4) + ctx.r5.u32 * 20 + 16);
    BitmapImageTexture(ctx, stores, datum, 0, out, 0, 0);
    return out;
})

#endif
