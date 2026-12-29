// What the definition of a shader says: whether it is drawn see-through, and which constants its vertex shader has.
//
// These functions read the definitions ("tags") from the copy that this project has unpacked into C++ structures, so
// their fields have names. All shader definitions ('rmsh', 'rmw ', ...) begin with the same part, 'rm  '. When our copy
// can't answer (something is missing), they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "replace.h"
#include "tags/tag_cache.h"
#include "types/variables_drawing.h"

namespace
{
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    constexpr uint32_t kRenderMethodGroup = 0x726D2020;  // 'rm  '
    constexpr uint32_t kNone = 0xFFFFFFFF;
}

// Whether a shader mixes its colours with what is already on the screen (glass, for example).
//   In:  r3 the shader's definition, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82163490, render_method_is_blended, {
    uint32_t method = ctx.r3.u32;
    if (method == kNone)
        return 0u;
    const auto* part = h3::native::tags::TagPartBySlot<host::render_method_struct_definition>(method & 0xFFFF, kRenderMethodGroup);
    if (!part)
        return std::nullopt;
    const auto& postprocess = part->postprocess;
    // Can't be right: let the original function handle it
    if (postprocess.storedCount <= 0 || postprocess.count <= 0)
        return std::nullopt;
    // Mode 0 covers what is behind
    return postprocess[0].blend_mode != 0 ? 1u : 0u;
})

#endif

#ifdef H3_HAVE_TAG_LAYOUTS
// Vertex shader constants of a render method definition's shared vertex shaders ('glvs'): for a vertex type, entry
// point 0's default compiled shader, whose Constants block (+40) is returned.
namespace
{
    constexpr uint32_t kCompiledVertexShaderBytes = 80;
    constexpr uint32_t kCompiledVertexShaderConstants = 40;
    constexpr uint32_t kTagReferenceDatum = 12;

    // Where the settings of a vertex shader are, for a way of drawing and a kind of vertex; 0 when there is none. No
    // value when our copy can't say
    std::optional<uint32_t> VertexShaderConstants(uint32_t reference, uint32_t vertexType)
    {
        // From the reference to the definition of this kind of shader...
        uint32_t datum = h3::GuestRef<uint32_t>(reference + kTagReferenceDatum);
        if (datum == kNone)
            return std::nullopt;
        const auto* definition = h3::native::tags::TagBySlotOf<host::render_method_definition_tag>(datum & 0xFFFF);
        if (!definition)
            return std::nullopt;
        // ... from there to the file with its vertex shaders...
        uint32_t shared = definition->render_method_definition.shared_vertex_shaders.datum;
        if (shared == kNone)
            return std::nullopt;
        const auto* shaders = h3::native::tags::TagBySlotOf<host::global_vertex_shader_tag>(shared & 0xFFFF);
        if (!shaders)
            return std::nullopt;
        // ... and in that to the one for this kind of vertex
        const auto& types = shaders->global_vertex_shader.vertex_types;
        int32_t type = int32_t(vertexType);
        if (type < 0 || type >= types.count)
            return std::nullopt;
        const auto& entryPoints = types[type].entry_point_dependency;
        if (entryPoints.count <= 0)
            return std::nullopt;
        // Its first entry point says which compiled shader it is
        uint32_t index = uint32_t(entryPoints[0].default_compiled_shader_index);
        uint32_t shader = shaders->global_vertex_shader.compiled_shaders.address + index * kCompiledVertexShaderBytes;
        return shader ? shader + kCompiledVertexShaderConstants : 0u;
    }

    // The same for one of the renderers' static states: +0 the guest address of the render method definition
    // reference, +44 the vertex type.
    std::optional<uint32_t> StaticStateVertexShaderConstants(uint32_t state)
    {
        constexpr uint32_t kReference = 0, kVertexType = 44;
        return VertexShaderConstants(h3::GuestRef<uint32_t>(state + kReference), h3::GuestRef<uint32_t>(state + kVertexType));
    }
}

// Gives which constants the vertex shader of a render state uses. See VertexShaderConstants above.
//   In:  r3 state {+0 address of the shader definition's reference, +80 kind of vertex}
//   Out: r3 = the constants' address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824602B8, render_method_state_get_vertex_shader_constants, {
    constexpr uint32_t kReference = 0, kVertexType = 80;
    return VertexShaderConstants(h3::GuestRef<uint32_t>(ctx.r3.u32 + kReference), h3::GuestRef<uint32_t>(ctx.r3.u32 + kVertexType));
})

// The same for a fixed state, which the particle code uses.
//   In:  nothing
//   Out: r3 = the constants' address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824624E8, particle_render_state_get_vertex_shader_constants, {
    return StaticStateVertexShaderConstants(kTrailInputs);
})

// The same for a second one.
//   In:  nothing
//   Out: r3 = the constants' address, or 0
// (name unconfirmed)
H3_REPLACE_INT(82463F88, second_render_state_get_vertex_shader_constants, {
    return StaticStateVertexShaderConstants(kLightVolumeConstants);
})

// The same for a third one.
//   In:  nothing
//   Out: r3 = the constants' address, or 0
// (name unconfirmed)
H3_REPLACE_INT(824654C0, third_render_state_get_vertex_shader_constants, {
    return StaticStateVertexShaderConstants(kBeamDrawInputs);
})
#endif
