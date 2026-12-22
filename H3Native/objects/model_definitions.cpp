// Questions about models: which part has a certain name, how large is an object, which bones and which version of each part
// does it show.
//
// A model has "regions" (head, left arm...). Each region has "permutations": versions of it, such as whole or damaged, or
// different kinds of armour. A "variant" is a named choice of them ("elite, minor").
//
// Some of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it. model_find_node, for the bones, is in
// object_definitions.cpp.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include <cstring>

#include "objects/object_access.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Finds a region of a model by its name.
//   In:  r3 model, or NONE; r4 name (a string id)
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82262F60, model_find_region, {
    uint32_t model = ctx.r3.u32;
    // Without a model or a name there is nothing to find
    if (model == kNone || ctx.r4.u32 == 0)
        return kNone;
    // The model's definition, from our copy
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& regions = tag->model.runtime_regions;
    if (regions.storedCount <= 0)
        return kNone;
    // Our copy doesn't have all of them: let the original function handle it
    if (regions.storedCount > regions.count)
        return std::nullopt;
    // Look for the name, one region after the other
    for (int32_t i = 0; i < regions.count; i++)
        if (regions[i].name == ctx.r4.u32)
            return uint32_t(i);
    return kNone;
})

// Finds which region of a model belongs to a region of its physics model.
//   In:  r3 model; r4 region of the physics model
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82263810, model_find_region_by_physics_region, {
    uint32_t model = ctx.r3.u32;
    // The original would read something senseless here: let it do that itself
    if (model == kNone)
        return std::nullopt;
    // The model's definition, from our copy
    const host::model_tag* tag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& regions = tag->model.runtime_regions;
    if (regions.storedCount <= 0)
        return kNone;
    // Our copy doesn't have all of them: let the original function handle it
    if (regions.storedCount > regions.count)
        return std::nullopt;
    // Each region says which one of the physics model belongs to it: look for the right one
    int32_t physicsRegion = int32_t(ctx.r4.u32);
    for (int32_t i = 0; i < regions.count; i++)
        if (int32_t(regions[i].physics_region_index) == physicsRegion)
            return uint32_t(i);
    return kNone;
})

namespace
{
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    // Read-only data: the smallest bounding radius (compared against, and the value used below it).
    constexpr uint32_t kMinimumRadiusThreshold = 0x8202490C;  // 0.0001
    constexpr uint32_t kMinimumRadius = 0x820221FC;  // 1.0

    float GuestFloat(uint32_t address)
    {
        uint32_t bits = h3::native::objects::Load32(address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
}

// Whether an object's model has points at which the light in the air is measured.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822B7B28, object_has_volume_samples, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    uint32_t definition = h3::native::objects::ObjectDefinition(ctx, object);
    const auto* part = h3::native::tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    // From the object's definition to its model, and from there to the model for drawing
    uint32_t model = part->model.datum;
    if (model == kNone)
        return 0u;
    // The model's definition
    const host::model_tag* modelTag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!modelTag)
        return std::nullopt;
    uint32_t renderModel = modelTag->model.render_model.datum;
    if (renderModel == kNone)
        return 0u;
    // And the definition of what is drawn
    const auto* render = h3::native::tags::TagBySlotOf<host::render_model_tag>(renderModel & 0xFFFF);
    if (!render)
        return std::nullopt;
    // Does it have at least one volume sample?
    return render->render_model.volume_samples.storedCount > 0 ? 1u : 0u;
})

// Gives how large objects of a kind are: the radius of a ball that they fit into.
//   In:  r3 definition
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(822721B8, object_definition_get_bounding_radius, {
    const auto* part = h3::native::tags::TagPartBySlot<host::object_struct_definition>(ctx.r3.u32 & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    float radius = part->bounding_radius;
    uint32_t model = part->model.datum;
    if (model != kNone)
    {
        const host::model_tag* modelTag = h3::native::tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
        if (!modelTag)
            return std::nullopt;
        // The model can say it, too: take the larger one
        const auto& data = modelTag->model.model_object_data;
        if (data.storedCount > 0 && data.address != 0)
        {
            if (data.count <= 0)
                return std::nullopt;
            float dataRadius = data[0].radius;
            if (!(radius > dataRadius))
                radius = dataRadius;
        }
    }
    // Almost 0 can't be right: take 1 then
    if (!(radius < GuestFloat(kMinimumRadiusThreshold)))
        return radius;
    return GuestFloat(kMinimumRadius);
})

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::Run;

    // Object data fields: node matrices (s16 offset from the data) and their size in bytes (s16; 52 bytes a node).
    constexpr uint32_t kObjectNodeDataSize = 314;
    constexpr uint32_t kObjectNodeMatrices = 316;

    // H3_CHECK_NATIVE watches output bytes only at plausible addresses.
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    // Whether byte ranges [a, a + an) and [b, b + bn) overlap.
    bool Overlap(uint32_t a, uint32_t an, uint32_t b, uint32_t bn)
    {
        return a < b + bn && b < a + an;
    }
}

// Gives what to draw for an object, and where its bones are.
//   In:  r3 object; r4 1 for the full model, else a simpler one if there is any; r5 where to put the model; r6 where
//        to put the bones' address; r7 where to put how many
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_STORES(8215ABE8, object_get_render_model_and_nodes, {
    uint32_t object = ctx.r3.u32, outDatum = ctx.r5.u32, outNodes = ctx.r6.u32, outCount = ctx.r7.u32;
    if (run == Run::Check)
        for (uint32_t out : { outDatum, outNodes, outCount })
            if (out >= kLowestGuestAddress)
                stores.Watch(out, 4);
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t modelDatum = objects::Load32(objects::RawTagAddress(objects::Load32(data)) + 64);
    // It has no model
    if (modelDatum == kNone)
    {
        stores.Store32(outDatum, kNone);
        return object;
    }
    uint32_t model = objects::RawTagAddress(modelDatum);
    uint32_t nodes = data + uint32_t(int32_t(objects::LoadS16(data + kObjectNodeMatrices)));
    uint32_t size = uint32_t(int32_t(objects::LoadS16(data + kObjectNodeDataSize)));
    // Bytes divided by 52, the size of a bone's matrix. The compiler has made a multiplication of it, which is
    // faster
    uint32_t count = uint32_t((uint64_t(size) * 0x4EC4EC4Fu) >> 32) >> 4;
    stores.Store32(outNodes, nodes);
    stores.Store32(outCount, count);
    // The simpler one has a single bone
    uint32_t datum = objects::Load32(model + 96);
    if (int8_t(uint8_t(ctx.r4.u32)) != 1 && datum != kNone)
        stores.Store32(outCount, 1);
    else
        datum = objects::Load32(model + 12);
    // None, or it has nothing to draw
    if (datum == kNone || int32_t(objects::Load32(objects::RawTagAddress(datum) + 104)) <= 0)
        stores.Store32(outDatum, kNone);
    else
        stores.Store32(outDatum, datum);
    return model;
})

// Gives which version of each part an object shows, for its variant.
//   In:  r3 object {+186 variant, -1 for none}; r5 where to put them: 2 bytes for each region, from +30 on
//   Out: r3 = 0, or something else the original left there
// (name unconfirmed)
H3_REPLACE_STORES(822FFCE0, object_get_variant_permutations, {
    uint32_t object = ctx.r3.u32, out = ctx.r5.u32 + 30;
    uint32_t data = objects::ObjectData(ctx, object);
    int32_t variant = objects::LoadS8(data + 186);
    uint32_t definition = objects::RawTagAddress(objects::Load32(data));
    uint32_t model = objects::RawTagAddress(objects::Load32(definition + 64));
    // None: 0 for all, the first version
    if (variant == -1)
    {
        if (run == Run::Check)
            stores.Watch(out, 32);
        for (uint32_t i = 0; i < 32; i += 4)
            stores.Store32(out + i, 0);
        return out;
    }
    // 56 bytes for each variant
    uint32_t element = objects::Load32(model + 104) + uint32_t(variant) * 56;
    int32_t count = int32_t(objects::Load32(model + 160));
    if (count <= 0)
        return object;
    if (count > 64)
        return std::nullopt;  // reads past the variant's 16 region indexes into its other fields
    if (run == Run::Check)
        stores.Watch(out, uint32_t(count) * 2);
    for (int32_t i = 0; i < count; i++)
    {
        // Does the variant say something about this region?
        int32_t region = objects::LoadS8(element + 4 + uint32_t(i));
        uint16_t value = 0;
        if (region != -1)
            value = objects::Load16(objects::Load32(element + 24) + uint32_t(region) * 24 + 20);
        stores.Store16(out + uint32_t(i) * 2, value);
    }
    return 0u;
})

// Gives which piece to draw for each region of a model, by the version that is wanted.
//   In:  r3 model for drawing; r4 how many regions; r5 the version of each (a byte each); r6 where to put the
//        version; r9 where to put the piece, 255 for none; r10 a byte to set to 0
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_STORES(822FFEC8, render_model_get_region_permutations, {
    uint32_t tag = objects::RawTagAddress(ctx.r3.u32);
    int32_t count = int32_t(ctx.r4.u32);
    uint32_t source = ctx.r5.u32, outIndex = ctx.r6.u32, outValue = ctx.r9.u32, outByte = ctx.r10.u32;
    uint32_t n = count > 0 ? uint32_t(count) : 0;
    if (n > 4096 || Overlap(source, n, outByte, 1) || Overlap(source, n, outIndex, n) || Overlap(source, n, outValue, n) ||
        Overlap(outByte, 1, outIndex, n) || Overlap(outByte, 1, outValue, n) || Overlap(outIndex, n, outValue, n))
        return std::nullopt;  // the original's store order would matter
    if (run == Run::Check)
    {
        stores.Watch(outByte, 1);
        if (n)
        {
            stores.Watch(outIndex, n);
            stores.Watch(outValue, n);
        }
    }
    stores.Store8(outByte, 0);
    uint32_t regions = objects::Load32(tag + 16);
    // Which regions have the version that is wanted? One bit each
    uint32_t mask = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t index = objects::Load8(source + i);  // a byte, so it's never -1
        if (int32_t(index) < int32_t(objects::Load32(regions + i * 16 + 4)))
            mask = (mask | objects::ShiftBit(i)) & 0xFFFF;
    }
    for (uint32_t i = 0; i < n; i++)
    {
        if ((objects::ShiftBit(i) & mask) != 0)
        {
            int32_t index = objects::LoadS8(source + i);
            // 16 bytes for each version; +4 is the first piece
            uint32_t entry = objects::Load32(regions + i * 16 + 8) + uint32_t(index) * 16;
            stores.Store8(outValue + i, uint8_t(objects::Load16(entry + 4)));
            stores.Store8(outIndex + i, objects::Load8(source + i));
        }
        else
            stores.Store8(outValue + i, 255);
    }
    return 1u;
})

#endif
