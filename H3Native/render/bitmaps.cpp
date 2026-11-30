// Bitmap ('bitm') sequence and sprite lookups, decompiled to read the host
// tag cache (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism).
//
// Sequence and frame indexes wrap around (C remainder, as the original's
// divw: a negative index stays negative).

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

// bitmap_get_sequence_bitmap_index(r3 bitmap datum, s16 sequence, s16
// frame) -> the bitmap index of that frame of the sequence: its first
// bitmap plus the frame for a sequence of bitmaps, else the frame's
// sprite's bitmap; the frame itself where that's NONE or there are no
// sprites; NONE for a NONE bitmap, 0 if there are no sequences.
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
    int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sequence = sequences[sequenceIndex];
    int32_t frame = int16_t(ctx.r5.u32);
    int32_t result;
    int32_t bitmapCount = sequence.bitmap_count;
    if (bitmapCount > 0)
        result = frame % bitmapCount + int32_t(sequence.first_bitmap_index);
    else
    {
        if (sequence.sprites.storedCount == 0)
            return uint32_t(frame);
        if (frame < 0 || frame >= sequence.sprites.count)
            return std::nullopt;
        result = sequence.sprites[frame].bitmap_index;
    }
    return uint32_t(result != -1 ? result : frame);
})

// bitmap_get_sequence_sprite_bounds(r3 bitmap datum, s16 sequence, s16
// frame) -> guest address of that frame's sprite's bounds (left, right,
// top, bottom), or 0 for a NONE bitmap or no sequences or sprites.
H3_REPLACE_INT(822A5EB8, bitmap_get_sequence_sprite_bounds, {
    uint32_t bitmap = ctx.r3.u32;
    if (bitmap == kNone)
        return 0u;
    const host::bitmap_tag* tag = h3::native::tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& sequences = tag->bitmap.sequences;
    if (sequences.storedCount <= 0)
        return 0u;
    int32_t sequenceIndex = int32_t(int16_t(ctx.r4.u32)) % sequences.storedCount;
    if (sequenceIndex < 0 || sequenceIndex >= sequences.count)
        return std::nullopt;
    const auto& sprites = sequences[sequenceIndex].sprites;
    if (sprites.storedCount == 0)
        return 0u;
    int32_t frame = int32_t(int16_t(ctx.r5.u32)) % sprites.storedCount;
    return sprites.address + uint32_t(frame) * kSpriteBytes + kSpriteBounds;  // address only, unchecked like the original
})

// bitmap_get_sequence_image(r3 bitmap datum, s16 sequence, s16 frame) ->
// guest address of the bitmap (image) that frame of the sequence shows
// (bitmap_get_sequence_bitmap_index), or 0 when that index is NONE or
// outside the bitmap's Bitmaps block (name unconfirmed).
H3_REPLACE_INT(822A6000, bitmap_get_sequence_image, {
    constexpr uint32_t kImageBytes = 48;
    uint32_t bitmap = ctx.r3.u32;
    int32_t index = int32_t(h3::native::Call(ctx, base, sub_822A5F40, bitmap, ctx.r4.u32, ctx.r5.u32));
    if (index == -1 || index < 0)
        return 0u;
    const host::bitmap_tag* tag = h3::native::tags::TagBySlotOf<host::bitmap_tag>(bitmap & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& images = tag->bitmap.bitmaps;
    if (index >= images.storedCount)
        return 0u;
    return images.address + uint32_t(index) * kImageBytes;
})

// bitmap_get_image_aspect_scale(r3 bitmap datum, r4 image index, r5 out
// two reals) -> r3: both 1 (lis -32254 = 0x82020000 + 9500 = 0x8202251C,
// - 800 = 0x820221FC), then for an image of the tag's +96 block (+100
// elements, 48 bytes: s16 width +4, height +6) the wider side over the
// narrower (C division, as divw) in the second real (width over height)
// or the first (height over width); unchanged for a square image or a 0
// side (name unconfirmed).
H3_REPLACE_STORES(8245BFB0, bitmap_get_image_aspect_scale, {
    constexpr uint32_t kRealOne = 0x820221FC;
    uint32_t datum = ctx.r3.u32, out = ctx.r5.u32;
    int32_t index = int32_t(ctx.r4.u32);
    namespace objects = h3::native::objects;
    if (run == h3::native::Run::Check)
        stores.Watch(out, 8);
    uint32_t one = objects::Load32(kRealOne);
    stores.Store32(out, one);
    stores.Store32(out + 4, one);
    if (datum == kNone)
        return datum;
    uint32_t tag = objects::RawTagAddress(datum);
    if (index < 0 || index >= int32_t(objects::Load32(tag + 96)))
        return datum;
    uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
    int32_t height = objects::LoadS16(image + 6);
    int32_t width = objects::LoadS16(image + 4);
    if (height != 0 && width > height)
        stores.StoreFloat(out + 4, float(width / height));
    else if (width != 0 && height > width)
        stores.StoreFloat(out, float(height / width));
    return datum;
})

// bitmap_get_sprite_bounds(r3 bitmap datum, r4 sequence, r5 sprite, r6
// out 10 words) -> 0 for NONE (out = -1, -1, 1, 1, 0, 1, 0, 1, 1, 1), else
// 1: out = datum, bitmap index, its width / height (s16 +4 / +6 of the
// 48-byte +100 element), the sprite's bounds (+8: left, right, top,
// bottom; inset by s16 tag +6 pixels when that's set) or 0, 1, 0, 1, and
// the bounds' size in pixels. The bitmap is the sequence's first bitmap
// (clamped to the bitmap count) or, with sprites, the sprite's s16 +0;
// the sprite index isn't checked (name unconfirmed).
H3_REPLACE_STORES(8249D4B0, bitmap_get_sprite_bounds, {
    constexpr uint32_t kRealOne = 0x820221FC;   // lis -32254 = 0x82020000 + 8700
    constexpr uint32_t kRealZero = 0x8202251C;  // + 800
    uint32_t datum = ctx.r3.u32, sequenceIndex = ctx.r4.u32, spriteIndex = ctx.r5.u32, out = ctx.r6.u32;
    uint32_t zero = objects::FloatRegisterBits(objects::Load32(kRealZero));
    uint32_t one = objects::FloatRegisterBits(objects::Load32(kRealOne));
    if (run == h3::native::Run::Check && out >= 0x10000)
        stores.Watch(out, 40);
    const uint32_t defaults[10] = { kNone, kNone, 1, 1, zero, one, zero, one, one, one };
    for (uint32_t i = 0; i < 10; i++)
        stores.Store32(out + i * 4, defaults[i]);
    if (datum == kNone)
        return 0u;
    uint32_t bounds[4] = { zero, one, zero, one };
    int32_t index = 0, inset = 0;
    uint32_t tag = objects::RawTagAddress(datum);
    if (int32_t(sequenceIndex) < int32_t(objects::Load32(tag + 84)))
    {
        uint32_t sequence = objects::Load32(tag + 88) + (sequenceIndex << 6);
        int32_t first = objects::LoadS16(sequence + 32);
        int32_t last = int32_t(objects::Load32(tag + 96)) - 1;
        int32_t clamped = first > 0 ? first : 0;
        index = clamped >= last ? last : clamped;
        if (int32_t(objects::Load32(sequence + 52)) > 0)
        {
            uint32_t sprite = objects::Load32(sequence + 56) + (spriteIndex << 5);
            inset = objects::LoadS16(tag + 6);
            index = objects::LoadS16(sprite);
            for (uint32_t i = 0; i < 4; i++)
                bounds[i] = objects::Load32(sprite + kSpriteBounds + i * 4);
        }
    }
    stores.Store32(out + 4, uint32_t(index));
    stores.Store32(out, datum);
    uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
    int32_t width = objects::LoadS16(image + 4), height = objects::LoadS16(image + 6);
    stores.Store32(out + 8, uint32_t(width));
    stores.Store32(out + 12, uint32_t(height));
    auto real = [](uint32_t bits) {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    };
    double left = real(bounds[0]), right = real(bounds[1]), top = real(bounds[2]), bottom = real(bounds[3]);
    if (inset != 0)
    {
        double pixels = objects::Single(double(inset));
        double u = objects::Single(pixels / objects::Single(double(width)));
        double v = objects::Single(pixels / objects::Single(double(height)));
        left = objects::Single(left + u);
        right = objects::Single(right - u);
        top = objects::Single(top + v);
        bottom = objects::Single(bottom - v);
        bounds[0] = objects::SingleBits(left);
        bounds[1] = objects::SingleBits(right);
        bounds[2] = objects::SingleBits(top);
        bounds[3] = objects::SingleBits(bottom);
    }
    double across = objects::Single(right - left), down = objects::Single(bottom - top);
    for (uint32_t i = 0; i < 4; i++)
        stores.Store32(out + 16 + i * 4, bounds[i]);
    stores.Store32(out + 32, objects::SingleBits(objects::Single(across * objects::Single(double(width)))));
    stores.Store32(out + 36, objects::SingleBits(objects::Single(down * objects::Single(double(height)))));
    return 1u;
})

namespace
{
    // The per-thread texture resource table (0x8274B898 + 8 points at the
    // resource globals, +0x2B074 an array of tables by registered thread):
    // +4 64-bit entries, +12 resource words, +20 resource indexes, all by
    // the low 16 bits of a resource handle (sub_8215FE58's and
    // sub_821677A0's walk).
    uint32_t TextureResourceTable(const PPCContext& ctx)
    {
        constexpr uint32_t kResourceGlobals = 0x8274B8A0;  // lis -32139 = 0x82750000 - 18280, + 8
        constexpr uint32_t kThreadTables = 0x2B074;          // lis 2, ori 45172
        uint32_t tables = objects::Load32(objects::Load32(kResourceGlobals) + kThreadTables);
        return objects::Load32(tables + objects::TlsSlot(ctx, 116) * 4);  // TLS 116: registered thread index
    }

    // sub_8215FE58(r3 handle address): the resource word for the handle
    // (+0), 0 for NONE or a handle without one.
    uint32_t TextureResource(const PPCContext& ctx, uint32_t handleAddress)
    {
        uint32_t handle = objects::Load32(handleAddress);
        if (handle == kNone)
            return 0;
        uint32_t table = TextureResourceTable(ctx);
        uint32_t slot = (handle & 0xFFFF) * 4;
        if (objects::Load32(objects::Load32(table + 20) + slot) == kNone)
            return 0;
        return objects::Load32(objects::Load32(table + 12) + slot);
    }

    // sub_821677A0's body: records its stores (r6's only when outImage
    // isn't 0) and returns its r3.
    uint32_t BitmapImageTexture(const PPCContext& ctx, h3::native::GuestStores& stores, uint32_t datum, int32_t index,
        uint32_t outTexture, uint32_t outImage, uint32_t outHandle)
    {
        uint32_t tag = objects::RawTagAddress(datum);
        uint32_t image = objects::Load32(tag + 100) + uint32_t(index) * 48;
        uint32_t handleAddress;
        bool interleaved = (objects::Load8(image + 9) & 0x40) != 0;
        if (interleaved)
        {
            int32_t texture = objects::LoadS8(image + 22);
            if (texture < 0 || texture >= int32_t(objects::Load32(tag + 152)))
                return 0;
            handleAddress = objects::Load32(tag + 156) + uint32_t(texture) * 8;
        }
        else
        {
            if (index < 0 || index >= int32_t(objects::Load32(tag + 140)))
                return 0;
            handleAddress = objects::Load32(tag + 144) + uint32_t(index) * 8;
        }
        uint32_t resource = TextureResource(ctx, handleAddress);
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

// bitmap_get_image_texture(r3 bitmap datum, r4 image index, r5 out
// texture, r6 out image, r7 out 64-bit handle entry or null) -> bool: the
// image (48 bytes, tag +100) is interleaved (+9 bit 6: its s8 +22 indexes
// the +152 block (8 bytes, +156), +23 x 52 bytes into that texture) or
// not (the image index into the +140 block, +144); the block element's
// handle (+0) picks the per-thread resource entry, stored in r7 first
// (even when it's missing); false without a resource (name unconfirmed:
// the hardware texture of a bitmap image).
H3_REPLACE_STORES(821677A0, bitmap_get_image_texture, {
    uint32_t outTexture = ctx.r5.u32, outImage = ctx.r6.u32, outHandle = ctx.r7.u32;
    WatchOutput(stores, run, outTexture, 4);
    WatchOutput(stores, run, outImage, 4);
    if (outHandle != 0)
        WatchOutput(stores, run, outHandle, 8);
    if (outImage == 0)
        return std::nullopt;  // the original stores through it unchecked
    return BitmapImageTexture(ctx, stores, ctx.r3.u32, int32_t(ctx.r4.u32), outTexture, outImage, outHandle);
})

// bitmap_reference_get_image_texture(r3 out, r4 struct, r5 index) -> r3:
// out = NONE, then sub_821677A0 (image 0, no handle) on the bitmap datum
// at the struct's +4 array (20 bytes each, +16), its image into the
// original's own stack (name unconfirmed).
H3_REPLACE_STORES(82185FF0, bitmap_reference_get_image_texture, {
    uint32_t out = ctx.r3.u32;
    WatchOutput(stores, run, out, 4);
    stores.Store32(out, kNone);
    uint32_t datum = objects::Load32(objects::Load32(ctx.r4.u32 + 4) + ctx.r5.u32 * 20 + 16);
    BitmapImageTexture(ctx, stores, datum, 0, out, 0, 0);
    return out;
})

#endif
