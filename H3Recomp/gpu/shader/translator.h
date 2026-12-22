// In short: shaders are little programs that run on the graphics chip. This turns the console's into ones that a PC
// graphics card understands.

#pragma once

#include "gpu/shader/ucode.h"

#include <cstdint>
#include <string>
#include <vector>

namespace h3::gpu::shader
{
    // Translates Xenos shader microcode into Vulkan GLSL 4.50, laid out for
    // SDL_GPU's SPIR-V binding model:
    //
    //   vertex:   set 0 = sampled textures (bindings 0..), then the vertex
    //                     memory storage buffer
    //             set 1 = uniform buffers: 0 float constants, 1 system
    //   fragment: set 2 = sampled textures
    //             set 3 = uniform buffers: 0 float constants, 1 system
    //
    // Vertex fetch reads raw guest memory (uploaded unchanged) from the
    // storage buffer; the system constants say where each vertex fetch
    // constant's data starts, how long it is and how to byte-swap it.
    //
    // System constant block (std140), shared by both stages:
    //   uvec4 bools[2];          bool constants, 256 bits
    //   uvec4 loops[8];          loop constants 0-31
    //   uvec4 vfetch[96];        x = first dword in the storage buffer,
    //                            y = dword count, z = endian mode
    //   vec4  ndc_scale;         xyz: gl_Position.xyz = pos.xyz * scale
    //   vec4  ndc_offset;        xyz:                   + pos.w * offset
    //   uint  ps_param_gen;      register for pixel parameters, >= 64 = none
    //   uint  flags;             bit 0: rectangle list (see kVertexMain),
    //                            bit 1: round depth to 24-bit float,
    //                            bits 2-4: PA_CL_VTE_CNTL XY/Z divided by W,
    //                            W not reciprocal,
    //                            bit 9: snap screen-space corners to guest
    //                            pixels (render scale above 1),
    //                            bit 10: tessellated triangle patches,
    //                            bit 11: decode gamma textures by squaring
    //                            (H3_APPROX_GAMMA) instead of the exact curve,
    //                            bits 12-15: clamp color output i to 0..1
    //                            (fixed-point targets kept as host floats)
    //   uint  rect_indices;      rectangle lists: dword offset of the guest
    //                            vertex indices (3 per rectangle, host-endian)
    //                            in the vertex memory buffer
    //   uint  tess_segments;     tessellated triangle patches (flags bit 10):
    //                            segments per patch edge of the host grid
    //   uint  tess_patch_base;   added to the patch index (VGT_INDX_OFFSET)
    //   float depth_bias_slope;  pixel shaders: polygon offset slope factor
    //                            (times the depth's largest screen-space
    //                            derivative, added to the written depth)
    //   uvec4 tfetch[32];        per texture fetch constant: x = swizzle,
    //                            y = sign modes, z = exp adjust, w bits
    //                            0-7 = apply them (textures decoded from
    //                            memory; 2: signed components are 16-bit),
    //                            w bits 8-15 = host texels per guest texel
    //                            (0 = 1; resolves at a render scale),
    //                            w bit 16 (resolves) = filtered linearly,
    //                            w bits 28-31 = clamp-to-border flags
    //                            (g_borderClamp, kBorderGlsl)
    //   vec4  color_exp_bias;    pixel shaders: color output i *= [i]
    //   float alpha_ref;         alpha test reference (flags bits 5-8:
    //                            function, enable)
    //   float pixel_scale_x, _y; host texels per guest pixel (render
    //                            targets are in sample space: 2 at 4x);
    //                            pixel parameters are the guest pixel's
    //                            integer position (D3D9 pixel centers),
    //                            once per pixel as the console shades
    //   float render_scale;      the renderer's render scale: pixel
    //                            positions step by 1/render_scale
    //   float target_width, _height; host render target size (flags bit 9:
    //                            snap screen-space corners to guest pixels)
    //   vec4  ucp[6];            user clip planes in guest clip space
    //                            (flags bits 16-21: plane i enabled)
    struct TextureBinding
    {
        uint32_t fetchConstant;
        ucode::TextureDimension dimension;
        uint32_t binding;
        // A 3D-or-stacked fetch's second binding: a 2D array for stacked
        // textures (the first is a 3D texture; the renderer binds one and the
        // shader picks by tfetch.w's layer count).
        bool array = false;
        // Some fetch through this constant forces linear filtering (the
        // instruction's mag or min filter is linear, not "use the fetch
        // constant"): the renderer's sampler follows it.
        bool forceLinear = false;
    };

    // What a translated shader uses, for binding it: textures and their
    // fetch constants, vertex fetches, constants, exports.
    struct ShaderInfo
    {
        bool isVertex = false;
        uint32_t registerCount = 64;
        std::vector<uint32_t> vertexFetchConstants;  // used vfetch constant indices
        std::vector<TextureBinding> textures;
        uint32_t storageBufferBinding = 0;  // vertex shaders: after the textures
        uint32_t colorTargetMask = 0;       // pixel shaders: color exports written
        bool writesDepth = false;
        bool writesPosition = false;  // vertex shaders: exports a position
        bool usesMemExport = false;   // vertex shaders: memory exports (eA/eM#; run as compute, see Translate)
        // Float constants feeding eA: candidates for the memexport stream
        // constant (which says where the shader writes).
        std::vector<uint32_t> memExportStreamConstants;
        bool usesKill = false;
        uint32_t debugVariants = 0;   // pixel shaders: H3_DEBUG_PS expressions (see Translate)
        uint32_t interpolatorMask = 0;  // vertex shaders: interpolators written
        // Float constants read: one past the highest c[] index used directly,
        // or all of them when indexed by an address register. The renderer
        // copies and uploads only these.
        uint32_t floatConstantCount = 0;
        // Draw shaders without relative constant addressing read their float
        // constants compacted: XE_C(k) is float constant compactConstants[k]
        // (the renderer gathers just those per draw; a pixel shader reading
        // c0-c7 and c255 used to take a 256-constant snapshot). Empty: the
        // full layout (XE_C(i) is constant i).
        std::vector<uint32_t> compactConstants;
    };

    // Translate's output: the GLSL and its ShaderInfo, or the error.
    struct TranslationResult
    {
        bool ok = false;
        std::string glsl;
        std::string error;
        ShaderInfo info;
    };
    // GLSL for the Xenos piecewise-linear gamma curve of 8_8_8_8_GAMMA
    // (texture sign mode "gamma", gamma render targets), as Xenia's
    // xenos.cc PWLGammaToLinear / LinearToPWLGamma: four linear pieces each
    // way, with the truncations the hardware (and D3D) apply.
    //   float xe_pwl_gamma_to_linear(float gamma);
    //   float xe_linear_to_pwl_gamma(float linear);
    //   vec3 versions of both.
    // Translated shaders include it; the renderer's copy shaders too.
    extern const char* const kPwlGammaGlsl;


    // dwords are host-endian (swap guest memory first). compute (vertex
    // shaders): emit a compute shader running the vertex shader once per
    // invocation with its memory exports stored to a buffer (the memexport
    // variant; layout and uniforms in translator.cpp, kMemExportFunctions).
    TranslationResult Translate(bool isVertex, const uint32_t* dwords, uint32_t dwordCount, bool compute = false);

    // Whether draws' shaders read their float constants from a storage
    // buffer (the default; see the XE_C declaration in translator.cpp) or
    // from a uniform block the renderer pushes per draw (the renderer
    // clears it for H3_UNIFORM_CONSTANTS=1, before translating anything).
    extern bool g_storageConstants;

    // Whether 1D/2D texture fetches emulate clamp-to-border (fetch clamp
    // mode 6; SDL GPU has no border address mode, so the sampler clamps to
    // the edge and xe_border fades to the border color). Off by default: it
    // changes every pixel shader's GLSL, so every shader cache name and the
    // pipeline manifest with them (a full recompile on the next play). The
    // renderer sets it for H3_BORDER_CLAMP=1, before translating anything.
    extern bool g_borderClamp;

    // Whether getWeights applies the instruction's texel offset (on by
    // default; the renderer clears it for H3_NO_WEIGHTS_OFFSET=1, to compare
    // with the old half-texel-off weights).
    extern bool g_weightsOffset;
    // Hand-filtered taps (getWeights) snapped to guest texels on scaled
    // resolves; false with H3_NO_SNAP_WEIGHTED_TAPS=1 (to compare).
    extern bool g_snapWeightedTaps;
    // Linear fetches from downsized resolves (bloom, blurs) filtered in guest
    // texels at a render scale; false with H3_NO_GUEST_BILINEAR=1 (to compare).
    extern bool g_guestBilinear;
    // Pixel positions (vPos) at a render scale on host texel centers; false
    // with H3_NO_CENTERED_POSITIONS=1: plain 1/scale steps (to compare).
    extern bool g_centeredPositions;
    // Control flow as structured GLSL where the shader allows it (see
    // StructuredRegion in translator.cpp); false with
    // H3_NO_STRUCTURED_SHADERS=1: always the state machine (to compare).
    extern bool g_structuredControlFlow;
    // Explicit-LOD texture fetches (SetTextureLod, LOD 0) sampled at their
    // LOD; H3_NO_REGISTER_LOD=1: derivatives, as before.
    extern bool g_registerLod;

    // Microcode disassembly, for debugging the translator.
    std::string Disassemble(bool isVertex, const uint32_t* dwords, uint32_t dwordCount);
}
