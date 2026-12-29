// Questions about models: which part has a certain name, how large is an object, which bones and which version of each part
// does it show.
//
// A model has "regions" (head, left arm...). Each region has "permutations": versions of it, such as whole or damaged, or
// different kinds of armor. A "variant" is a named choice of them ("elite, minor").
//
// Some of these functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures.
// When our copy can't answer, they let the original function handle it. model_find_node, for the bones, is in
// object_definitions.cpp.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "objects/object_access.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <cstdint>
#include <cstring>
#include <optional>

H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadS8;
    using h3::native::objects::ShiftBit;
    namespace ppc = cseries::ppc;
    namespace host = h3::native::tags::host;
    using h3::native::Call;
}

// Finds a region of a model by its name.
//   In:  r3 model, or NONE; r4 name (a string id)
//   Out: r3 = its number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82262F60, model_find_region, {
    const uint32_t model = ctx.r3.u32;
    // Without a model or a name there is nothing to find
    if (model == kNone || ctx.r4.u32 == 0)
        return kNone;
    // The model's definition, from our copy
    const host::model_tag* tag = tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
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
    const uint32_t model = ctx.r3.u32;
    // The original would read something senseless here: let it do that itself
    if (model == kNone)
        return std::nullopt;
    // The model's definition, from our copy
    const host::model_tag* tag = tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& regions = tag->model.runtime_regions;
    if (regions.storedCount <= 0)
        return kNone;
    // Our copy doesn't have all of them: let the original function handle it
    if (regions.storedCount > regions.count)
        return std::nullopt;
    // Each region says which one of the physics model belongs to it: look for the right one
    const int32_t physicsRegion = int32_t(ctx.r4.u32);
    for (int32_t i = 0; i < regions.count; i++)
        if (int32_t(regions[i].physics_region_index) == physicsRegion)
            return uint32_t(i);
    return kNone;
})

namespace
{
    constexpr uint32_t kObjectGroup = 0x6F626A65;  // 'obje'
    // Read-only data: the smallest bounding radius (compared against, and the value used below it).

    float GuestFloat(uint32_t address)
    {
        uint32_t bits = Load32(address);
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
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return std::nullopt;
    const uint32_t definition = objects::ObjectDefinition(ctx, object);
    const auto* part = tags::TagPartBySlot<host::object_struct_definition>(definition & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    // From the object's definition to its model, and from there to the model for drawing
    const uint32_t model = part->model.datum;
    if (model == kNone)
        return 0u;
    // The model's definition
    const host::model_tag* modelTag = tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
    if (!modelTag)
        return std::nullopt;
    const uint32_t renderModel = modelTag->model.render_model.datum;
    if (renderModel == kNone)
        return 0u;
    // And the definition of what is drawn
    const auto* render = tags::TagBySlotOf<host::render_model_tag>(renderModel & 0xFFFF);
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
    ppc::FlushModeOff flushModeOff(ctx);
    const auto* part = tags::TagPartBySlot<host::object_struct_definition>(ctx.r3.u32 & 0xFFFF, kObjectGroup);
    if (!part)
        return std::nullopt;
    float radius = part->bounding_radius;
    const uint32_t model = part->model.datum;
    if (model != kNone)
    {
        const host::model_tag* modelTag = tags::TagBySlotOf<host::model_tag>(model & 0xFFFF);
        if (!modelTag)
            return std::nullopt;
        // The model can say it, too: take the larger one
        const auto& data = modelTag->model.model_object_data;
        if (data.storedCount > 0 && data.address != 0)
        {
            if (data.count <= 0)
                return std::nullopt;
            const float dataRadius = data[0].radius;
            if (!(radius > dataRadius))
                radius = dataRadius;
        }
    }
    // Almost 0 can't be right: take 1 then
    if (!(radius < GuestFloat(kAlmostNothing)))
        return radius;
    return GuestFloat(kOne);
})

// Gives what to draw for an object, and where its bones are.
//   In:  r3 object {+314 how many bytes the matrices of its bones have, +316 where in the object they begin}; r4 1 for the full model, else a
//          simpler one if there is any; r5 where to put the model for drawing, or NONE; r6 where to put where the bones are; r7 where to put how many
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8215ABE8, object_get_render_model_and_nodes, {
    const uint32_t object = ctx.r3.u32, isFull = ctx.r4.u32, modelOut = ctx.r5.u32, bonesOut = ctx.r6.u32, countOut = ctx.r7.u32;
    constexpr uint32_t kBoneBytes = 52;
    const uint32_t data = Data(ctx, object), modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
    {
        Store32(modelOut, kNone);
        return object;
    }
    const uint32_t model = TagData(modelTag), bones = data + SignedShort(data + 316), count = SignedShort(data + 314) / kBoneBytes;
    uint32_t drawn = Load32(model + 96);
    Store32(bonesOut, bones);
    Store32(countOut, count);
    // The simpler one has a single bone
    if ((isFull & 0xFF) != 1 && drawn != kNone)
        Store32(countOut, 1);
    else
        drawn = Load32(model + 12);
    // Is there one, and has it anything to draw {+104 how many pieces}?
    const bool hasPieces = drawn != kNone && int32_t(Load32(TagData(drawn) + 104)) > 0;
    Store32(modelOut, hasPieces ? drawn : kNone);
    return model;
})

// Gives which version of each part an object shows, for its variant.
//   In:  r3 object {+186 variant, -1 for none}; r5 where to put them: 2 bytes for each region, from +30 on
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822FFCE0, object_get_variant_permutations, {
    const uint32_t object = ctx.r3.u32, out = ctx.r5.u32;
    const uint32_t data = Data(ctx, object), variant = Signed8(Load8(data + 186)), versions = out + 30;
    const uint32_t model = TagData(Load32(TagData(Load32(data)) + 64));
    // None: the first version of all of them
    if (variant == kNone)
        return Call(ctx, base, memory_fill, versions, 0u, 32u);
    if (int32_t(Load32(model + 160)) <= 0)
        return object;
    // A variant has 56 bytes {+4 for each region of the model which of its own regions that is, or -1, +24 its regions}
    const uint32_t entry = Load32(model + 104) + variant * 56;
    for (uint32_t region = 0; int32_t(region) < int32_t(Load32(model + 160)); region++)
    {
        const uint32_t own = Signed8(Load8(entry + 4 + region));
        Store16(versions + region * 2, own != kNone ? Load16(Load32(entry + 24) + own * 24 + 20) : 0);
    }
    return 0u;
})

// Gives which piece to draw for each region of a model, by the version that is wanted.
//   In:  r3 model for drawing; r4 how many regions; r5 the version of each (a byte each); r6 where to put the version; r9 where to put the
//          piece, 255 for none; r10 a byte that is set to 0
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(822FFEC8, render_model_get_region_permutations, {
    const uint32_t model = ctx.r3.u32, count = ctx.r4.u32, wanted = ctx.r5.u32, versionsOut = ctx.r6.u32, piecesOut = ctx.r9.u32,
                   byteOut = ctx.r10.u32;
    const uint32_t definition = TagData(model);
    Store8(byteOut, 0);
    // A region has 16 bytes {+4 how many versions, +8 those}
    const auto Region = [&](uint32_t i) { return Load32(definition + 16) + i * 16; };
    // Which regions have the version that is wanted? One bit each, but only for the first 16
    uint32_t has = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
        if (int32_t(Load8(wanted + i)) < int32_t(Load32(Region(i) + 4)))
            has = (has | ShiftBit(i)) & 0xFFFF;
    for (uint32_t i = 0; int32_t(i) < int32_t(count); i++)
    {
        if ((ShiftBit(i) & has) == 0)
        {
            Store8(piecesOut + i, 255);
            continue;
        }
        // A version has 16 bytes {+4 the first piece}
        const uint32_t version = Load32(Region(i) + 8) + Signed8(Load8(wanted + i)) * 16;
        Store8(piecesOut + i, Load16(version + 4));
        Store8(versionsOut + i, Load8(wanted + i));
    }
    return 1u;
})

#endif
