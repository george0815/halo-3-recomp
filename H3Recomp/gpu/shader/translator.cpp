// In short: Translates a program for the console's graphics chip into GLSL, a language for the PC's
// graphics cards.
//
// Xenos microcode -> GLSL. Instruction semantics follow the notes in Xenia's
// src/xenia/gpu/ucode.h (BSD license); see ucode.h here for the encodings.
//
// Shape of the output:
// - Temporary registers are a vec4 array (relative addressing needs it), all
//   zeroed first. Vertex shaders get the vertex index in r0.x; pixel shaders
//   get the interpolators in r0, r1, ...
// - Control flow becomes a state machine: one switch case per control flow
//   instruction, `pc` holding the next one. Exec clauses expand inline.
// - Multiplications follow the Direct3D 9 rule that 0 * anything (including
//   infinity and NaN) is +0, which games depend on.

#include "gpu/shader/translator.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cctype>
#include <set>
#include <unordered_map>

namespace h3::gpu::shader
{
    bool g_storageConstants = true;
    bool g_borderClamp = false;
    bool g_weightsOffset = true;
    bool g_snapWeightedTaps = true;
    bool g_guestBilinear = true;
    bool g_centeredPositions = true;
    bool g_structuredControlFlow = true;
    bool g_registerLod = true;

    using namespace ucode;

    namespace
    {
        constexpr uint32_t kMaxRegisters = 64;
        constexpr uint32_t kFloatConstantCount = 256;
        // Interpolator location of the pixel shader's constant base (after
        // the 16 guest interpolators, xe_out / xe_in).
        constexpr uint32_t kConstantBaseLocation = 16;
        // Resolved textures up to this guest width filter linear fetches in
        // guest texels at a render scale (xe_guest_bilinear): Halo's bloom
        // and blur targets (288x160 and smaller, a quarter of the screen
        // and less); the half-size and full-size ones keep host detail.
        constexpr float kGuestBilinearMaxWidth = 288.0f;

        const char kSwizzleChars[] = "xyzw";

        // printf-style formatting into a std::string.
        std::string Format(const char* format, ...)
        {
            char buffer[1024];
            va_list args;
            va_start(args, format);
            vsnprintf(buffer, sizeof(buffer), format, args);
            va_end(args);
            return buffer;
        }

        // Shared by both stages.
        const char* kPrelude = R"(
const float XE_FLT_MAX = 3.402823466e+38;

// Direct3D 9 ("legacy") multiplication: +-0 times anything is +0.
float xe_mul(float a, float b) { return (a == 0.0 || b == 0.0) ? 0.0 : a * b; }
vec4 xe_mul(vec4 a, vec4 b)
{
    bvec4 zero = bvec4(uvec4(equal(a, vec4(0.0))) | uvec4(equal(b, vec4(0.0))));
    return mix(a * b, vec4(0.0), zero);
}
float xe_dot4(vec4 a, vec4 b) { vec4 p = xe_mul(a, b); return ((p.x + p.y) + p.z) + p.w; }
float xe_dot3(vec4 a, vec4 b) { vec4 p = xe_mul(a, b); return (p.x + p.y) + p.z; }
vec4 xe_max(vec4 a, vec4 b) { return mix(b, a, greaterThanEqual(a, b)); }
vec4 xe_min(vec4 a, vec4 b) { return mix(b, a, lessThan(a, b)); }
// Infinity replaced by +-replacement (the "clamped" forms of rcp/rsq).
float xe_clamp_inf(float t, float replacement)
{
    return isinf(t) ? (t < 0.0 ? -replacement : replacement) : t;
}
int xe_address(float value) { return int(clamp(floor(value + 0.5), -256.0, 255.0)); }
int xe_address_floor(float value) { return int(clamp(floor(value), -256.0, 255.0)); }

// Rounds depth to the Xenos 24-bit float (20e4) depth format, as Xenia's
// Float32To20e4 / Float20e4To32 do. Passes that test against depth written
// by another pass (a depth prepass, then GREATER_EQUAL) need both to land on
// exactly the same value, which they do on the console through this format.
float xe_float24_round(float f)
{
    if (!(f > 0.0))
        return 0.0;
    uint u = floatBitsToUint(f);
    uint f24;
    if (u >= 0x3FFFFFF8u)
    {
        f24 = 0xFFFFFFu;
    }
    else
    {
        if (u < 0x38800000u)
            u = (0x800000u | (u & 0x7FFFFFu)) >> min(113u - (u >> 23), 24u);
        else
            u += 0xC8000000u;
        u += 3u + ((u >> 3) & 1u);
        f24 = (u >> 3) & 0xFFFFFFu;
    }
    if (f24 == 0u)
        return 0.0;
    uint mantissa = f24 & 0xFFFFFu;
    int exponent = int(f24 >> 20);
    if (exponent == 0)
    {
        int shift = 20 - findMSB(mantissa);
        exponent = 1 - shift;
        mantissa = (mantissa << uint(shift)) & 0xFFFFFu;
    }
    return uintBitsToFloat((uint(exponent + 112) << 23) | (mantissa << 3));
}

// Xenos endian swap of a vertex fetch word (modes as in gpu/xenos.h).
uint xe_swap(uint value, uint mode)
{
    if (mode == 1u)  // 8-in-16
        return ((value & 0x00FF00FFu) << 8) | ((value >> 8) & 0x00FF00FFu);
    if (mode == 2u)  // 8-in-32
        return (value << 24) | ((value & 0xFF00u) << 8) | ((value >> 8) & 0xFF00u) | (value >> 24);
    if (mode == 3u)  // 16-in-32
        return (value << 16) | (value >> 16);
    return value;
}
)";

        // The pixel position at a render scale (g_centeredPositions): steps
        // of 1/scale; on MSAA surfaces offset so position + 0.5 lands on host
        // texel centers, clamped to the whole pixel's start.
        const char* kPixelPositionGlsl = R"(
vec4 xe_pixel_position(vec2 fragCoord, vec2 pixelScale, float scale, bool front)
{
    vec2 position = floor(fragCoord * scale / pixelScale) / scale;
    // MSAA surfaces only (more host texels per guest pixel than the render
    // scale): 1x draws keep the plain steps (centering them there left a
    // speckled outline along silhouettes against the sky).
    if (pixelScale.y > scale)
    {
        vec2 pixel = floor(position);
        position = pixel + max(position - pixel + 0.5 / scale - 0.5, 0.0);
    }
    return vec4(position, front ? 0.0 : -0.0, 0.0);
}
)";

        // Guest-texel bilinear (g_guestBilinear), only in the shaders that
        // use it, so every other shader's GLSL (and cache name) stays as is.
        const char* kGuestBilinearGlsl = R"(
// Bilinear filtering in guest texels of a resolved texture at a render
// scale: the four guest texels around the coordinate, each read at its
// center (at scale 2 the host bilinear there averages the guest texel's
// 2x2 host block), blended by the guest weights. Blur kernels tap between
// guest texels to blend two at once (Halo's bloom: offsets -4.1, -2.3,
// -0.5, 1.3, 3.1); at scale 2 those taps land on single host texels, and
// a small highlight blurred into a grid of separate dots.
vec4 xe_guest_bilinear(sampler2D s, vec2 coords, float scale)
{
    vec2 guestSize = vec2(textureSize(s, 0)) / scale;
    vec2 p = coords * guestSize - 0.5;
    vec2 i = floor(p), f = p - i;
    vec4 a = textureLod(s, (i + vec2(0.5, 0.5)) / guestSize, 0.0);
    vec4 b = textureLod(s, (i + vec2(1.5, 0.5)) / guestSize, 0.0);
    vec4 c = textureLod(s, (i + vec2(0.5, 1.5)) / guestSize, 0.0);
    vec4 d = textureLod(s, (i + vec2(1.5, 1.5)) / guestSize, 0.0);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
)";

        // Clamp-to-border for 1D/2D fetches (g_borderClamp; only appended
        // then, so the default GLSL and its cache names don't change). The
        // renderer sets tfetch.w bit 28/29 for an x/y clamp mode of 6, bit 30
        // for a white border (else transparent black: Xenia's sampler border
        // colors; the two YCbCr blacks are rare and approximated as it), bit
        // 31 for a fetch constant that point filters. Bilinear filtering
        // blends border texels in over the half texel past an edge; point
        // filtering switches at the edge. Uses the base level's size, so at a
        // smaller mip the fade is narrower than the hardware's.
        const char* kBorderGlsl = R"(
vec4 xe_border(vec4 v, vec2 coords, vec2 size, bool linear, uint fetchConstant)
{
    uint w = xe_sys.tfetch[fetchConstant].w;
    if ((w & 0x30000000u) == 0u)
        return v;
    vec2 inside;
    if (linear && (w & 0x80000000u) == 0u)
        inside = clamp(min(coords, 1.0 - coords) * size + 0.5, 0.0, 1.0);
    else
        inside = step(0.0, coords) * (1.0 - step(1.0, coords));
    if ((w & 0x10000000u) == 0u)
        inside.x = 1.0;
    if ((w & 0x20000000u) == 0u)
        inside.y = 1.0;
    vec4 border = (w & 0x40000000u) != 0u ? vec4(1.0) : vec4(0.0);
    return mix(border, v, inside.x * inside.y);
}
)";

        // Vertex shader entry point. Normal draws run the guest shader once
        // for the vertex. Rectangle lists (flags bit 0) are drawn as six host
        // vertices per rectangle, non-indexed: corners 0-2 are the guest's
        // three vertices (guest indices at rect_indices in the vertex memory
        // buffer), and the second triangle uses the fourth corner, made from
        // the other three like Xenia's geometry shader: opposite the
        // right-angle corner, every output = a + b - corner.
        const char* kVertexMain = R"(
out float gl_ClipDistance[6];  // user clip planes (xe_write_vertex)

// Writes a finished vertex: interpolators, then the position through the
// viewport transform (system constants) into host clip space.
void xe_write_vertex(vec4 position, vec4 outputs[16])
{
    for (int i = 0; i < 16; i++)
        xe_out[i] = outputs[i];
#ifdef XE_STORAGE_CONSTANTS
    xe_ps_constant_base = xe_constants[gl_InstanceIndex].y;  // the draw's header (see EmitShader)
#endif
    // PA_CL_VTE_CNTL formats (Xenia's CompleteVertexOrTessEvalShaderInMain):
    // W may be 1/W, and XY and Z may already be divided by W.
    if ((xe_sys.flags & 16u) == 0u)
        position.w = 1.0 / position.w;
    if ((xe_sys.flags & 4u) != 0u)
        position.xy *= position.w;
    if ((xe_sys.flags & 8u) != 0u)
        position.z *= position.w;
    // User clip planes (PA_CL_CLIP_CNTL bits 0-5 in flags bits 16-21,
    // PA_CL_UCP_n): the guest's clip-space position against each enabled
    // plane, as Xenia does. Halo clips every dynamic light draw to the
    // light's bounds with all six.
    for (int i = 0; i < 6; i++)
        gl_ClipDistance[i] = (xe_sys.flags & (0x10000u << i)) != 0u ? dot(position, xe_sys.ucp[i]) : 1.0;
    gl_Position = vec4(position.xyz * xe_sys.ndc_scale.xyz + position.w * xe_sys.ndc_offset.xyz, position.w);
    // Point lists (SDL_GPU requires the output for them; other topologies
    // ignore it).
    gl_PointSize = xe_sys.point_size;
    // Flags bit 9 (screen-space draws at a render scale): move the corner
    // to the guest pixel boundary the console's coverage rule implies.
    // Host texels map to guest pixels in blocks of pixel_scale, offset by
    // half a block; an edge covers guest pixel k from k = ceil(edge) on.
    if ((xe_sys.flags & 512u) != 0u && gl_Position.w != 0.0)
    {
        vec2 size = vec2(xe_sys.target_width, xe_sys.target_height);
        vec2 block = vec2(xe_sys.pixel_scale_x, xe_sys.pixel_scale_y);
        vec2 ndc = gl_Position.xy / gl_Position.w;
        vec2 host = vec2(ndc.x + 1.0, 1.0 - ndc.y) * 0.5 * size;
        host = ceil(host / block - 0.5 - 1.0e-3) * block;
        ndc = vec2(host.x / size.x * 2.0 - 1.0, 1.0 - host.y / size.y * 2.0);
        gl_Position.xy = ndc * gl_Position.w;
    }
    // Flags bit 23 (other draws at a render scale): the same, but only for
    // a vertex within 1/1000 guest pixel of a guest pixel center, where the
    // console's coverage rule and the scaled host grid disagree.
    else if ((xe_sys.flags & 8388608u) != 0u && gl_Position.w != 0.0)
    {
        vec2 size = vec2(xe_sys.target_width, xe_sys.target_height);
        vec2 block = vec2(xe_sys.pixel_scale_x, xe_sys.pixel_scale_y);
        vec2 ndc = gl_Position.xy / gl_Position.w;
        vec2 guest = vec2(ndc.x + 1.0, 1.0 - ndc.y) * 0.5 * size / block;
        bvec2 center = lessThan(abs(fract(guest) - 0.5), vec2(1.0e-3));
        if (any(center))
        {
            guest = mix(guest, ceil(guest - 0.5 - 1.0e-3), vec2(center));
            vec2 host = guest * block;
            ndc = vec2(host.x / size.x * 2.0 - 1.0, 1.0 - host.y / size.y * 2.0);
            gl_Position.xy = ndc * gl_Position.w;
        }
    }
}

// The shader body is called from a single site: the optimizer inlines every
// call, and separate calls for the rectangle cases tripled the code (and
// the driver's pipeline compile time).
void main()
{
    bool rectList = (xe_sys.flags & 1u) != 0u;
    int rect = gl_VertexIndex / 6;
    int corner = gl_VertexIndex % 6;
    uint base = xe_sys.rect_indices + uint(rect) * 3u;
    // Rectangle corners 3-5 need all three given vertices.
    int count = (rectList && corner >= 3) ? 3 : 1;
    vec4 p[3];
    vec4 o[3][16];
    // Tessellated triangle patches (flags bit 10): no hardware tessellator,
    // so every patch is drawn as a uniform grid of tess_segments segments
    // per edge (3 * segments^2 host vertices). Grid point (a, b), a = row
    // 0..n from the first corner, b = 0..a, has barycentrics
    // ((n - a) / n, (a - b) / n, b / n) for the patch's corners 0, 1, 2;
    // row r holds 2r + 1 triangles, upward ones (r, j) (r+1, j) (r+1, j+1)
    // and downward ones (r, j) (r+1, j+1) (r, j+1), both wound like the
    // patch itself.
    bool tessellated = (xe_sys.flags & 1024u) != 0u;
    vec3 domain = vec3(0.0);
    int patchIndex = 0;
    if (tessellated)
    {
        int n = int(max(xe_sys.tess_segments, 1u));
        int perPatch = 3 * n * n;
        patchIndex = gl_VertexIndex / perPatch + int(xe_sys.tess_patch_base);
        int local = gl_VertexIndex % perPatch;
        int triangle = local / 3, point = local % 3;
        int row = int(sqrt(float(triangle)));
        // sqrt rounding: make row * row <= triangle < (row + 1)^2 exact.
        if (row * row > triangle) row--;
        if ((row + 1) * (row + 1) <= triangle) row++;
        int k = triangle - row * row, j = k >> 1;
        ivec2 grid;  // (a, b)
        if ((k & 1) == 0)
            grid = point == 0 ? ivec2(row, j) : (point == 1 ? ivec2(row + 1, j) : ivec2(row + 1, j + 1));
        else
            grid = point == 0 ? ivec2(row, j) : (point == 1 ? ivec2(row + 1, j + 1) : ivec2(row, j + 1));
        domain = vec3(float(n - grid.x), float(grid.x - grid.y), float(grid.y)) / float(n);
    }
    for (int i = 0; i < count; i++)
    {
        int index = tessellated ? patchIndex : (!rectList ? gl_VertexIndex : int(xe_memory[base + uint(count == 1 ? corner : i)]));
        xe_vertex_shader(index, domain, p[i], o[i]);
    }

    vec4 position = p[0];
    vec4 outputs[16] = o[0];
    if (count == 3)
    {
        // The right angle is opposite the longest edge.
        vec2 s0 = p[0].xy / p[0].w, s1 = p[1].xy / p[1].w, s2 = p[2].xy / p[2].w;
        float d01 = dot(s0 - s1, s0 - s1), d02 = dot(s0 - s2, s0 - s2), d12 = dot(s1 - s2, s1 - s2);
        int r = (d12 >= d01 && d12 >= d02) ? 0 : (d02 >= d01 ? 1 : 2);
        int a = r == 0 ? 1 : 0;
        int b = r == 2 ? 1 : 2;
        if (corner == 3)
        {
            position = p[a];
            outputs = o[a];
        }
        else if (corner == 4)
        {
            position = p[b];
            outputs = o[b];
        }
        else
        {
            position = p[a] + p[b] - p[r];
            for (int i = 0; i < 16; i++)
                outputs[i] = o[a][i] + o[b][i] - o[r][i];
        }
    }
    xe_write_vertex(position, outputs);
}
)";

        // Memory export (memexport) for the compute variant of a vertex
        // shader (Translate's compute flag). The guest writes eA (export 32:
        // the stream constant plus the element index in y's mantissa) and
        // eM0-4 (exports 33-37: consecutive elements); each alloc and the
        // end of the shader store what was written (Xenia's
        // ExportToMemory). Each stored dword is appended to xe_export as an
        // (address, value) record in this dispatch's region, which starts at
        // dword xe_export_record_base (dispatches of a batch share the
        // buffer, renderer/memexport.cpp): its dword 0 counts them
        // (atomically), records start at dword 2, at most
        // xe_export_capacity of them. Only
        // addresses inside xe_export_streams (x = guest byte address, y =
        // bytes) are recorded. The renderer applies the records to guest
        // memory once the GPU is done. Formats of 32 bits and more per
        // element only (8/16-bit elements would need read-modify-write; none
        // seen).
        const char* kMemExportFunctions = R"(
vec4 xe_eA = vec4(0.0);
vec4 xe_eM[5];
uint xe_eM_written = 0u;

// Records one dword of guest memory (byte address) if it's in a stream.
void xe_export_store(uint address, uint value)
{
    for (int i = 0; i < 4; i++)
    {
        uvec4 stream = xe_export_streams[i];
        if (address >= stream.x && address - stream.x < stream.y)
        {
            uint record = atomicAdd(xe_export[xe_export_record_base], 1u);
            if (record < xe_export_capacity)
            {
                xe_export[xe_export_record_base + 2u + record * 2u] = address;
                xe_export[xe_export_record_base + 3u + record * 2u] = value;
            }
            return;
        }
    }
}

// A float to a normalized/integer field of `bits` bits (low bits of the
// result), as the format's number type says (SurfaceNumberFormat: bit 0
// signed, bit 1 integer, 7 float).
uint xe_export_fixed(float v, uint bits, uint number)
{
    float maxValue = float((1u << (((number & 1u) != 0u) ? bits - 1u : bits)) - 1u);
    if (isnan(v))
        v = 0.0;
    if ((number & 2u) == 0u)  // normalized
        v *= maxValue;
    v = (number & 1u) != 0u ? clamp(v, -maxValue, maxValue) : clamp(v, 0.0, maxValue);
    int i = int(v < 0.0 ? v - 0.5 : v + 0.5);
    return uint(i) & ((1u << bits) - 1u);
}

// Endian swap of a 128-bit group (Endian128: 0 none, 1 8in16, 2 8in32,
// 3 16in32, 4 8in64, 5 8in128).
uvec4 xe_export_swap(uvec4 v, uint mode)
{
    if (mode <= 3u)
        return uvec4(xe_swap(v.x, mode), xe_swap(v.y, mode), xe_swap(v.z, mode), xe_swap(v.w, mode));
    v = uvec4(xe_swap(v.x, 2u), xe_swap(v.y, 2u), xe_swap(v.z, 2u), xe_swap(v.w, 2u));
    return mode == 4u ? v.yxwz : v.wzyx;
}

// Stores the eM# written since the last flush.
void xe_memexport_flush()
{
    if (xe_eM_written == 0u)
        return;
    uint written = xe_eM_written;
    xe_eM_written = 0u;
    uvec4 a = floatBitsToUint(xe_eA);
    if ((a.x >> 30) != 1u || (a.y >> 23) != 0x96u || (a.z >> 23) != 0x96u || (a.w >> 23) != 0x96u)
        return;
    uint base = a.x << 2;
    uint index0 = a.y & 0x7FFFFFu, count = a.w & 0x7FFFFFu;
    uint endian = a.z & 7u, format = (a.z >> 8) & 63u, number = (a.z >> 16) & 7u;
    bool swapRedBlue = (a.z & (1u << 19)) != 0u;
    for (uint i = 0u; i < 5u; i++)
    {
        if ((written & (1u << i)) == 0u || index0 + i >= count)
            continue;
        vec4 v = swapRedBlue ? xe_eM[i].zyxw : xe_eM[i];
        uvec4 packed = uvec4(0u);
        uint dwords = 1u;
        switch (format)
        {
        case 6u:   // k_8_8_8_8
            packed.x = xe_export_fixed(v.x, 8u, number) | (xe_export_fixed(v.y, 8u, number) << 8) |
                (xe_export_fixed(v.z, 8u, number) << 16) | (xe_export_fixed(v.w, 8u, number) << 24);
            break;
        case 7u:   // k_2_10_10_10
            packed.x = xe_export_fixed(v.x, 10u, number) | (xe_export_fixed(v.y, 10u, number) << 10) |
                (xe_export_fixed(v.z, 10u, number) << 20) | (xe_export_fixed(v.w, 2u, number) << 30);
            break;
        case 25u:  // k_16_16
            packed.x = xe_export_fixed(v.x, 16u, number) | (xe_export_fixed(v.y, 16u, number) << 16);
            break;
        case 26u:  // k_16_16_16_16
            packed.xy = uvec2(xe_export_fixed(v.x, 16u, number) | (xe_export_fixed(v.y, 16u, number) << 16),
                xe_export_fixed(v.z, 16u, number) | (xe_export_fixed(v.w, 16u, number) << 16));
            dwords = 2u;
            break;
        case 31u:  // k_16_16_FLOAT
            packed.x = packHalf2x16(v.xy);
            break;
        case 32u:  // k_16_16_16_16_FLOAT
            packed.xy = uvec2(packHalf2x16(v.xy), packHalf2x16(v.zw));
            dwords = 2u;
            break;
        case 36u:  // k_32_FLOAT
            packed.x = floatBitsToUint(v.x);
            break;
        case 37u:  // k_32_32_FLOAT
            packed.xy = floatBitsToUint(v.xy);
            dwords = 2u;
            break;
        case 38u:  // k_32_32_32_32_FLOAT
            packed = floatBitsToUint(v);
            dwords = 4u;
            break;
        default:
            return;  // unsupported element format
        }
        packed = xe_export_swap(packed, endian);
        uint address = base + (index0 + i) * dwords * 4u;
        for (uint d = 0u; d < dwords; d++)
            xe_export_store(address + d * 4u, packed[d]);
    }
}
)";

        // Compute entry point for the memexport variant: one invocation per
        // guest vertex (xe_export_vertex_count of them), indices from
        // xe_memory at xe_export_index_offset when xe_export_indexed, else
        // i + xe_export_index_base.
        const char* kComputeMain = R"(
layout(local_size_x = 64) in;
void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= xe_export_vertex_count)
        return;
    int index = xe_export_indexed != 0u ? int(xe_memory[xe_export_index_offset + i]) : int(i + xe_export_index_base);
    vec4 position;
    vec4 outputs[16];
    xe_vertex_shader(index, vec3(0.0), position, outputs);
    // Debugging (renderer's DebugVertexPositions): the vertex's position
    // and first interpolator instead of records, 8 dwords per vertex.
    if (xe_export_debug != 0u && i * 4u < xe_export_capacity)
        for (uint c = 0u; c < 4u; c++)
        {
            xe_export[2u + i * 8u + c] = floatBitsToUint(position[c]);
            xe_export[6u + i * 8u + c] = floatBitsToUint(outputs[0][c]);
        }
}
)";

        // One ALU source as GLSL: the register or constant expression, then the
        // modifiers and swizzle applied to it.
        struct SourceOperand
        {
            std::string base;  // the vec4 expression before swizzling
            bool negate = false;
            bool absolute = false;
            uint32_t swizzle = 0;
        };

        // Turns one shader's microcode into GLSL: reads the control flow, emits
        // the declarations the shader needs (ShaderInfo), then its instructions
        // as structured GLSL (ifs and loops where possible) in main().
        class Translator
        {
        public:
            // Translates one shader: microcode dwords (host-endian), vertex or pixel.
            Translator(bool isVertex, const uint32_t* dwords, uint32_t count, bool compute = false)
                : m_vertex(isVertex), m_compute(isVertex && compute), m_dwords(dwords), m_count(count)
            {
                m_info.isVertex = isVertex;
                // H3_DEBUG_PS=<hash prefix>@<case>=<GLSL vec4>[;...] (debugging):
                // in the pixel shader whose capture name (ps_<FNV-1a of the
                // big-endian microcode>) starts with the prefix, each entry
                // is a debug variant k (1-based, in order): with
                // xe_sys.debug_variant == k the expression is evaluated at
                // the start of control flow case <case> and written to color
                // 0 instead of the shader's own output. Variant 0 renders
                // normally. Deep captures (F10) replay each draw once per
                // variant (debug.cpp DumpAfterDraw) and save the values per
                // pixel.
                static const char* const debugSpec = std::getenv("H3_DEBUG_PS");
                if (!isVertex)
                    if (const char* spec = debugSpec)
                    {
                        // Only for looking for errors: is this one of the shaders that somebody wants
                        // to look into?
                        uint64_t hash = 0xCBF29CE484222325ull;
                        for (uint32_t i = 0; i < count; i++)
                            for (int b = 3; b >= 0; b--)
                                hash = (hash ^ ((dwords[i] >> (8 * b)) & 0xFF)) * 0x100000001B3ull;
                        char name[24];
                        snprintf(name, sizeof(name), "%016llx", (unsigned long long)hash);
                        std::string all(spec);
                        // Each entry says "shader@place=what to show instead"
                        for (size_t start = 0; start < all.size();)
                        {
                            size_t end = all.find(';', start);
                            if (end == std::string::npos)
                                end = all.size();
                            std::string text = all.substr(start, end - start);
                            start = end + 1;
                            size_t at = text.find('@');
                            size_t eq = at == std::string::npos ? at : text.find('=', at);
                            if (at == std::string::npos || eq == std::string::npos)
                                continue;
                            if (std::string(name).rfind(text.substr(0, at), 0) == 0)
                                m_debug.push_back({ int(strtol(text.c_str() + at + 1, nullptr, 10)), text.substr(eq + 1) });
                        }
                        m_info.debugVariants = uint32_t(m_debug.size());
                    }
            }

            // Decodes the control flow, emits the GLSL and returns it with the shader's metadata
            // (or an error).
            TranslationResult Run()
            {
                TranslationResult result;
                if (m_count < 3)
                {
                    result.error = "shader too small";
                    return result;
                }
                // First find out what is in the shader, then write each command as text, and put
                // everything around it
                ScanControlFlow();
                ScanFetches();
                EmitBody();
                if (!m_error.empty())
                {
                    result.error = m_error;
                    return result;
                }
                result.glsl = EmitShader();
                result.info = m_info;
                result.ok = true;
                return result;
            }

            // A readable listing of the control flow and instructions (h3shader).
            std::string Disassemble()
            {
                ScanControlFlow();
                std::string out;
                // The first part of a shader is a list: which commands to do, in which order
                for (uint32_t i = 0; i < m_cfCount; i++)
                {
                    const CfInstruction& cf = m_cf[i];
                    out += Format("%3u: cf op %2u", i, uint32_t(cf.Opcode()));
                    if (cf.IsExec())
                    {
                        out += Format(" exec addr %u count %u seq %03X bool %u cond %u%s\n", cf.ExecAddress(),
                            cf.ExecCount(), cf.ExecSequence(), cf.BoolAddress(), cf.Condition(),
                            cf.EndsShader() ? " END" : "");
                        // The commands themselves: 12 bytes each. Two bits say what kind it is
                        for (uint32_t j = 0; j < cf.ExecCount(); j++)
                        {
                            uint32_t slot = cf.ExecAddress() + j;
                            bool fetch = (cf.ExecSequence() >> (2 * j)) & 1;
                            const uint32_t* d = m_dwords + slot * 3;
                            if (fetch)
                            {
                                FetchInstruction f{ { d[0], d[1], d[2] } };
                                out += Format("       %s fetch op %u r%u <- r%u const %u\n",
                                    f.Opcode() == FetchOpcode::VertexFetch ? "vertex" : "texture",
                                    uint32_t(f.Opcode()), f.DstReg(), f.SrcReg(),
                                    f.Opcode() == FetchOpcode::VertexFetch ? f.VertexConstIndex() : f.TextureConstIndex());
                                if (f.Opcode() != FetchOpcode::VertexFetch)
                                    out += Format("         filters mag %u min %u mip %u aniso %u%s%s bias %g\n", f.TextureMagFilter(),
                                        f.TextureMinFilter(), f.TextureMipFilter(), (d[1] >> 18) & 7,
                                        f.TextureUseComputedLod() ? " computed-lod" : "", f.TextureUseRegisterLod() ? " register-lod" : "",
                                        double(f.TextureLodBias()));
                            }
                            else
                            {
                                AluInstruction a{ { d[0], d[1], d[2] } };
                                out += Format("       alu vec %2u -> %s%u mask %X | scl %2u -> %u mask %X\n",
                                    uint32_t(a.VectorOp()), a.IsExport() ? "export " : "r", a.VectorDest(),
                                    a.VectorWriteMask(), uint32_t(a.ScalarOp()), a.ScalarDest(), a.ScalarWriteMask());
                            }
                        }
                    }
                    else
                    {
                        out += Format(" target %u loop %u\n", cf.TargetAddress(), cf.LoopId());
                    }
                }
                return out;
            }

        private:
            bool m_vertex;
            std::vector<std::pair<int, std::string>> m_debug;  // H3_DEBUG_PS: (case, expression) per variant
            bool m_compute;  // the memexport compute variant of a vertex shader
            bool m_usesGuestBilinear = false;  // emits xe_guest_bilinear (kGuestBilinearGlsl)
            bool m_structured = false;  // the body is structured GLSL, not the state machine (EmitBody)
            // With structured control flow and no relative register access,
            // the registers become separate variables r<n> instead of the
            // array r[64] (written "r[<n>]" throughout the body): the array
            // stays in memory on the driver's side (a pixel shader's
            // ps_param_gen writes it with a dynamic index), separate
            // variables optimize like any local. Fills `used` with the
            // registers the body touches.
            static std::string ScalarRegisters(const std::string& body, std::set<uint32_t>& used)
            {
                std::string out;
                out.reserve(body.size());
                size_t at = 0;
                while (true)
                {
                    // Look for r[number], and write rnumber instead
                    size_t found = body.find("r[", at);
                    if (found == std::string::npos)
                        break;
                    size_t digits = found + 2, end = digits;
                    while (end < body.size() && isdigit(uint8_t(body[end])))
                        end++;
                    // Only if it isn't the end of another name, and if it is a plain number
                    bool name = found == 0 || !(isalnum(uint8_t(body[found - 1])) || body[found - 1] == '_');
                    if (!name || end == digits || end >= body.size() || body[end] != ']')
                    {
                        out.append(body, at, digits - at);
                        at = digits;
                        continue;
                    }
                    uint32_t index = uint32_t(std::stoul(body.substr(digits, end - digits)));
                    used.insert(index);
                    out.append(body, at, found - at);
                    out += "r" + std::to_string(index);
                    at = end + 1;
                }
                out.append(body, at, std::string::npos);
                return out;
            }
            const uint32_t* m_dwords;
            uint32_t m_count;
            ShaderInfo m_info;
            std::string m_error;

            std::vector<CfInstruction> m_cf;
            uint32_t m_cfCount = 0;

            std::string m_body;
            // Float constants read by fixed index, and whether any is read
            // relative to an address register (CompactConstants).
            std::set<uint32_t> m_usedConstants;
            bool m_relativeConstants = false;

            // The body with fixed constant indices renumbered densely
            // (ShaderInfo::compactConstants), for draw shaders that never
            // address constants relatively; otherwise the body as is.
            std::string CompactConstants(const std::string& body)
            {
                if (m_compute || m_relativeConstants || m_usedConstants.empty())
                    return body;
                std::unordered_map<uint32_t, uint32_t> compact;
                for (uint32_t index : m_usedConstants)
                {
                    compact[index] = uint32_t(m_info.compactConstants.size());
                    m_info.compactConstants.push_back(index);
                }
                // Every fixed access was emitted as "XE_C(<digits>)".
                static const std::string kToken = "XE_C(";
                std::string out;
                out.reserve(body.size());
                size_t at = 0;
                while (true)
                {
                    // The same with these: put the new number in the place of the old one
                    size_t found = body.find(kToken, at);
                    if (found == std::string::npos)
                        break;
                    size_t digits = found + kToken.size();
                    size_t end = digits;
                    while (end < body.size() && isdigit(uint8_t(body[end])))
                        end++;
                    out.append(body, at, digits - at);
                    if (end > digits && end < body.size() && body[end] == ')')
                        out += std::to_string(compact.at(uint32_t(std::stoul(body.substr(digits, end - digits)))));
                    else
                        out.append(body, digits, end - digits);
                    at = end;
                }
                out.append(body, at, std::string::npos);
                // H3_LOG_COMPACT_CONSTANTS=1: print each compact index's
                // hardware constant (XE_C(i) in the GLSL is c<list[i]>).
                static const bool logCompact = std::getenv("H3_LOG_COMPACT_CONSTANTS") != nullptr;
                if (logCompact)
                {
                    fprintf(stderr, "[shader] compact constants:");
                    for (size_t i = 0; i < m_info.compactConstants.size(); i++)
                        fprintf(stderr, " %zu=c%u", i, m_info.compactConstants[i]);
                    fprintf(stderr, "\n");
                }
                return out;
            }
            std::set<uint32_t> m_vertexFetchSet;
            // Fetch constants the shader asks bilinear weights for (ScanFetches).
            std::set<uint32_t> m_weightedFetchConstants;
            bool m_usesPosition = false;
            int m_indent = 0;

            // vfetch_mini reuses the address of the previous vfetch_full.
            FetchInstruction m_previousFullFetch;

            // Records the first error; translation continues but the result is marked failed.
            void Fail(const std::string& message)
            {
                if (m_error.empty())
                    m_error = message;
            }

            // Appends one line to the shader body at the current indentation.
            void Line(const std::string& text)
            {
                m_body.append(size_t(m_indent) * 4, ' ');
                m_body += text;
                m_body += '\n';
            }

            // Control flow comes first; its length is the lowest exec address
            // (in three-dword pairs), as Xenia and freedreno determine it.
            void ScanControlFlow()
            {
                // We don't know how long the list is. But it ends where the first commands begin
                uint32_t pairBound = m_count / 3;
                for (uint32_t pair = 0; pair < pairBound; pair++)
                {
                    CfInstruction cf[2];
                    UnpackCfPair(m_dwords, pair, cf);
                    for (const CfInstruction& instruction : cf)
                        if (instruction.IsExec())
                            pairBound = std::min(pairBound, instruction.ExecAddress());
                }
                // Two entries of the list share 12 bytes: take them apart
                m_cf.clear();
                for (uint32_t pair = 0; pair < pairBound; pair++)
                {
                    CfInstruction cf[2];
                    UnpackCfPair(m_dwords, pair, cf);
                    m_cf.push_back(cf[0]);
                    m_cf.push_back(cf[1]);
                }
                m_cfCount = uint32_t(m_cf.size());
            }

            // Texture bindings and vertex fetch constants are needed before the
            // body is emitted (declarations come first), so collect them in a
            // separate pass over all exec clauses.
            void ScanFetches()
            {
                // Go through all commands that fetch something
                for (const CfInstruction& cf : m_cf)
                {
                    if (!cf.IsExec())
                        continue;
                    for (uint32_t j = 0; j < cf.ExecCount(); j++)
                    {
                        if (!((cf.ExecSequence() >> (2 * j)) & 1))
                            continue;
                        uint32_t slot = cf.ExecAddress() + j;
                        if ((slot + 1) * 3 > m_count)
                            continue;
                        const uint32_t* d = m_dwords + slot * 3;
                        FetchInstruction f{ { d[0], d[1], d[2] } };
                        // Data for a point, or a texture: remember which one
                        if (f.Opcode() == FetchOpcode::VertexFetch)
                        {
                            if (!f.VertexIsMini())
                                m_vertexFetchSet.insert(f.VertexConstIndex());
                        }
                        else if (f.Opcode() == FetchOpcode::TextureFetch ||
                            f.Opcode() == FetchOpcode::GetTextureWeights ||
                            f.Opcode() == FetchOpcode::GetTextureComputedLod)
                        {
                            TextureBindingFor(f.TextureConstIndex(), f.TextureDim());
                            if (f.Opcode() == FetchOpcode::GetTextureWeights)
                                m_weightedFetchConstants.insert(f.TextureConstIndex());
                            if (f.Opcode() == FetchOpcode::TextureFetch &&
                                (f.TextureMagFilter() == kTextureFilterLinear || f.TextureMinFilter() == kTextureFilterLinear))
                                for (TextureBinding& binding : m_info.textures)
                                    if (binding.fetchConstant == f.TextureConstIndex())
                                        binding.forceLinear = true;
                            // Stacked textures' second (2D array) binding,
                            // registered here too: every sampler must be
                            // numbered before the vertex memory buffer, which
                            // follows them in the same set (registered later,
                            // it took the buffer's binding and the water's
                            // vertex shader read its vertex data from the
                            // wrong resource).
                            if (f.Opcode() == FetchOpcode::TextureFetch && f.TextureDim() == TextureDimension::D3OrStacked)
                                TextureBindingFor(f.TextureConstIndex(), f.TextureDim(), true);
                        }
                    }
                }
                m_info.vertexFetchConstants.assign(m_vertexFetchSet.begin(), m_vertexFetchSet.end());
                m_info.storageBufferBinding = uint32_t(m_info.textures.size());
            }

            // The sampler binding for a texture fetch constant used with a dimension (one binding
            // per distinct pair, in first-use order).
            uint32_t TextureBindingFor(uint32_t fetchConstant, TextureDimension dimension, bool array = false)
            {
                for (const TextureBinding& binding : m_info.textures)
                    if (binding.fetchConstant == fetchConstant && binding.dimension == dimension && binding.array == array)
                        return binding.binding;
                uint32_t binding = uint32_t(m_info.textures.size());
                m_info.textures.push_back({ fetchConstant, dimension, binding, array });
                return binding;
            }

            // --- Body ----------------------------------------------------

            // GLSL for boolean constant `index` (bits packed 32 per word in xe_sys.bools).
            std::string BoolConstant(uint32_t index)
            {
                return Format("((xe_sys.bools[%u][%u] & %uu) != 0u)", index >> 7, (index >> 5) & 3, 1u << (index & 31));
            }

            // Emits the control flow. Structured GLSL (ifs and for loops) when
            // the shader's jumps and loops nest (StructuredRegion); otherwise a
            // state machine, one switch case per control flow instruction.
            void EmitBody()
            {
                // First try to write it with if and for. That only works if the jumps are simple
                m_structured = g_structuredControlFlow && StructuredRegion(0, m_cfCount, m_cfCount, false);
                if (m_structured)
                {
                    m_indent = 1;
                    StructuredRegion(0, m_cfCount, m_cfCount, true);
                    return;
                }
                // Otherwise: one big switch that goes from case to case
                m_indent = 2;
                for (uint32_t i = 0; i < m_cfCount && m_error.empty(); i++)
                {
                    const CfInstruction& cf = m_cf[i];
                    m_indent = 2;
                    Line(Format("case %u:", i));
                    m_indent = 3;
                    EmitDebug(i);
                    EmitControlFlow(i, cf);
                }
            }

            // H3_DEBUG_PS expressions attached to control flow instruction i.
            void EmitDebug(uint32_t i)
            {
                for (size_t k = 0; k < m_debug.size(); k++)
                    if (int(i) == m_debug[k].first)
                        Line(Format("if (xe_sys.debug_variant == %uu) xe_debug = vec4(%s);", unsigned(k + 1), m_debug[k].second.c_str()));
            }

            // GLSL for a conditional exec's or jump's condition.
            std::string CfCondition(const CfInstruction& cf, bool onPredicate)
            {
                return onPredicate ? Format("(p0 == %s)", cf.Condition() ? "true" : "false")
                                   : Format("(%s == %s)", BoolConstant(cf.BoolAddress()).c_str(), cf.Condition() ? "true" : "false");
            }

            // Control flow instructions [begin, end) as structured GLSL: the
            // state machine's while/switch keeps every register in memory
            // and costs the driver up to seconds per pipeline, while ifs and
            // loops optimize like ordinary code. With `emit` false it only
            // checks that the region has the shapes handled here (what Halo
            // 3's shaders use), returning false otherwise:
            // - conditional execs without a conditional end of the shader;
            // - a forward conditional jump over a block: if; when the block
            //   ends in an unconditional jump further forward, or by ending
            //   the shader, what it jumps over is the else;
            // - loops whose start and end pair up within the region;
            // - no calls, returns or backward jumps, and no jump or loop
            //   leaving its enclosing block any other way.
            // `exit`: the instruction control reaches once the region is done
            // (its end, where an enclosing block's jump leads, a loop's end;
            // m_cfCount: the shader is over). A jump there leaves the region,
            // and an exec that ends the shader is handled only where the
            // exit is the shader's end (what follows it is dead).
            bool StructuredRegion(uint32_t begin, uint32_t end, uint32_t exit, bool emit)
            {
                uint32_t i = begin;
                while (i < end)
                {
                    const CfInstruction& cf = m_cf[i];
                    if (emit)
                        EmitDebug(i);
                    switch (cf.Opcode())
                    {
                    case CfOpcode::Alloc:
                        // A new export allocation stores the previous memexport.
                        if (emit && m_compute)
                            Line("xe_memexport_flush();");
                        i++;
                        continue;
                    case CfOpcode::Nop:
                    case CfOpcode::MarkVsFetchDone:
                        i++;
                        continue;

                    case CfOpcode::Exec:
                    case CfOpcode::ExecEnd:
                        if (emit)
                            EmitExec(cf);
                        if (cf.EndsShader())
                            return exit == m_cfCount;  // the rest is dead
                        i++;
                        continue;

                    // Commands that are only done under a condition become an "if"
                    case CfOpcode::CondExec:
                    case CfOpcode::CondExecEnd:
                    case CfOpcode::CondExecPredClean:
                    case CfOpcode::CondExecPredCleanEnd:
                    case CfOpcode::CondExecPred:
                    case CfOpcode::CondExecPredEnd:
                        if (cf.EndsShader())
                            return false;
                        if (emit)
                        {
                            bool onPredicate = cf.Opcode() == CfOpcode::CondExecPred || cf.Opcode() == CfOpcode::CondExecPredEnd;
                            Line("if " + CfCondition(cf, onPredicate));
                            Line("{");
                            m_indent++;
                            EmitExec(cf);
                            m_indent--;
                            Line("}");
                        }
                        i++;
                        continue;

                    case CfOpcode::LoopStart:
                    {
                        // The start names the instruction after the end; the
                        // end names the first of the body.
                        uint32_t after = cf.TargetAddress();
                        if (after <= i + 1 || after > end)
                            return false;
                        const CfInstruction& loopEnd = m_cf[after - 1];
                        if (loopEnd.Opcode() != CfOpcode::LoopEnd || loopEnd.TargetAddress() != i + 1)
                            return false;
                        if (emit)
                        {
                            // Becomes a "for". The constant says how often, where to begin, and how
                            // far to go each time
                            Line("{");
                            m_indent++;
                            Line(Format("uint xe_loop%u = xe_sys.loops[%u][%u];", i, cf.LoopId() >> 2, cf.LoopId() & 3));
                            Line(Format("int xe_saved_aL%u = aL;", i));
                            if (!cf.LoopIsRepeat())
                                Line(Format("aL = int((xe_loop%u >> 8) & 0xFFu);", i));
                            Line(Format("for (uint xe_iteration%u = 0u; xe_iteration%u < (xe_loop%u & 0xFFu); xe_iteration%u++)", i, i, i, i));
                            Line("{");
                            m_indent++;
                        }
                        // What is in the loop is done in the same way
                        if (!StructuredRegion(i + 1, after - 1, after - 1, emit))
                            return false;
                        if (emit)
                        {
                            EmitDebug(after - 1);
                            Line(Format("aL += int(bitfieldExtract(int(xe_loop%u), 16, 8));", i));
                            if (loopEnd.LoopIsPredicatedBreak())
                                Line(Format("if (p0 == %s) break;", loopEnd.Condition() ? "true" : "false"));
                            m_indent--;
                            Line("}");
                            Line(Format("aL = xe_saved_aL%u;", i));
                            m_indent--;
                            Line("}");
                        }
                        i = after;
                        continue;
                    }

                    case CfOpcode::CondJmp:
                    {
                        // A jump to where the region continues anyway skips
                        // the rest of it.
                        uint32_t target = cf.TargetAddress();
                        if (target > end && target == exit)
                            target = end;
                        if (target <= i || target > end)
                            return false;
                        if (cf.IsUnconditional())
                        {
                            i = target;  // what it jumps over is dead
                            continue;
                        }
                        std::string skip = CfCondition(cf, cf.IsPredicated());
                        // How the block the jump skips ends: by jumping on
                        // (to within the region or to its exit) or by ending
                        // the shader, and what's between is the else.
                        const CfInstruction& lastCf = m_cf[target - 1];
                        bool elseJump = target - 1 > i && lastCf.Opcode() == CfOpcode::CondJmp && lastCf.IsUnconditional() &&
                            lastCf.TargetAddress() > target && (lastCf.TargetAddress() <= end || lastCf.TargetAddress() == exit);
                        uint32_t last = target - 1;
                        while (last > i && (m_cf[last].Opcode() == CfOpcode::Nop || m_cf[last].Opcode() == CfOpcode::MarkVsFetchDone ||
                            m_cf[last].Opcode() == CfOpcode::Alloc))
                            last--;
                        bool elseEnd = !elseJump && exit == m_cfCount && last > i && target < end &&
                            (m_cf[last].Opcode() == CfOpcode::Exec || m_cf[last].Opcode() == CfOpcode::ExecEnd) && m_cf[last].EndsShader();
                        uint32_t thenEnd = elseJump ? target - 1 : target;
                        uint32_t after = elseJump ? std::min(lastCf.TargetAddress(), end) : (elseEnd ? end : target);
                        uint32_t blockExit = after == end ? exit : after;
                        // A jump over some commands becomes an "if" with the condition turned around
                        if (emit)
                        {
                            Line("if (!" + skip + ")");
                            Line("{");
                            m_indent++;
                        }
                        if (!StructuredRegion(i + 1, thenEnd, blockExit, emit))
                            return false;
                        if (emit)
                        {
                            m_indent--;
                            Line("}");
                        }
                        // There is an "else", too
                        if (after > target)
                        {
                            if (emit)
                            {
                                Line("else");
                                Line("{");
                                m_indent++;
                            }
                            if (!StructuredRegion(target, after, blockExit, emit))
                                return false;
                            if (emit)
                            {
                                m_indent--;
                                Line("}");
                            }
                        }
                        i = after;
                        continue;
                    }

                    default:
                        return false;  // LoopEnd on its own, calls, returns
                    }
                }
                return true;
            }

            // Emits the case for one control flow instruction: exec clauses, loops, calls, jumps,
            // allocs.
            void EmitControlFlow(uint32_t index, const CfInstruction& cf)
            {
                uint32_t next = index + 1;
                switch (cf.Opcode())
                {
                case CfOpcode::Alloc:
                    // A new export allocation stores the previous memexport.
                    if (m_compute)
                        Line("xe_memexport_flush();");
                    Line(Format("pc = %u; break;", next));
                    return;
                case CfOpcode::Nop:
                case CfOpcode::MarkVsFetchDone:
                    Line(Format("pc = %u; break;", next));
                    return;

                // Do these commands, then go on with the next entry
                case CfOpcode::Exec:
                case CfOpcode::ExecEnd:
                    EmitExec(cf);
                    Line(cf.EndsShader() ? "running = false; break;" : Format("pc = %u; break;", next));
                    return;

                // The same, but only under a condition
                case CfOpcode::CondExec:
                case CfOpcode::CondExecEnd:
                case CfOpcode::CondExecPredClean:
                case CfOpcode::CondExecPredCleanEnd:
                case CfOpcode::CondExecPred:
                case CfOpcode::CondExecPredEnd:
                {
                    bool onPredicate = cf.Opcode() == CfOpcode::CondExecPred || cf.Opcode() == CfOpcode::CondExecPredEnd;
                    std::string condition = onPredicate ? Format("(p0 == %s)", cf.Condition() ? "true" : "false")
                                                        : Format("(%s == %s)", BoolConstant(cf.BoolAddress()).c_str(),
                                                              cf.Condition() ? "true" : "false");
                    Line(Format("if %s", condition.c_str()));
                    Line("{");
                    m_indent++;
                    EmitExec(cf);
                    // Ending execs end the shader only when their condition holds.
                    if (cf.EndsShader())
                        Line("running = false; break;");
                    m_indent--;
                    Line("}");
                    Line(Format("pc = %u; break;", next));
                    return;
                }

                // Begin a loop: remember where we are, and go on behind it if it is to run 0 times
                case CfOpcode::LoopStart:
                    Line(Format("loopDepth++; loopSavedAL[loopDepth] = aL; loopIteration[loopDepth] = 0;"));
                    Line(Format("loopConstant[loopDepth] = xe_sys.loops[%u][%u];", cf.LoopId() >> 2, cf.LoopId() & 3));
                    if (!cf.LoopIsRepeat())
                        Line("aL = int((loopConstant[loopDepth] >> 8) & 0xFFu);");
                    Line(Format("if ((loopConstant[loopDepth] & 0xFFu) == 0u) { aL = loopSavedAL[loopDepth]; loopDepth--; pc = %u; break; }",
                        cf.TargetAddress()));
                    Line(Format("pc = %u; break;", next));
                    return;

                // Once more, or go on?
                case CfOpcode::LoopEnd:
                {
                    Line("loopIteration[loopDepth]++;");
                    Line("aL += int(bitfieldExtract(int(loopConstant[loopDepth]), 16, 8));");
                    std::string continueCondition = "uint(loopIteration[loopDepth]) < (loopConstant[loopDepth] & 0xFFu)";
                    if (cf.LoopIsPredicatedBreak())
                        continueCondition += Format(" && !(p0 == %s)", cf.Condition() ? "true" : "false");
                    Line(Format("if (%s) { pc = %u; break; }", continueCondition.c_str(), cf.TargetAddress()));
                    Line(Format("aL = loopSavedAL[loopDepth]; loopDepth--; pc = %u; break;", next));
                    return;
                }

                // Jump to another entry, or call it and come back later
                case CfOpcode::CondCall:
                case CfOpcode::CondJmp:
                {
                    std::string condition;
                    if (cf.IsUnconditional())
                        condition = "true";
                    else if (cf.IsPredicated())
                        condition = Format("(p0 == %s)", cf.Condition() ? "true" : "false");
                    else
                        condition = Format("(%s == %s)", BoolConstant(cf.BoolAddress()).c_str(), cf.Condition() ? "true" : "false");
                    if (cf.Opcode() == CfOpcode::CondCall)
                        Line(Format("if (%s && callDepth < 3) { callDepth++; callStack[callDepth] = %u; pc = %u; break; }",
                            condition.c_str(), next, cf.TargetAddress()));
                    else
                        Line(Format("if (%s) { pc = %u; break; }", condition.c_str(), cf.TargetAddress()));
                    Line(Format("pc = %u; break;", next));
                    return;
                }

                // Back to where it was called from
                case CfOpcode::Return:
                    Line(Format("if (callDepth >= 0) { pc = callStack[callDepth]; callDepth--; break; }"));
                    Line(Format("pc = %u; break;", next));
                    return;
                }
                Fail(Format("unknown control flow opcode %u", uint32_t(cf.Opcode())));
            }

            // Emits an exec clause's ALU and fetch instructions, each guarded by its predicate
            // condition if it has one.
            void EmitExec(const CfInstruction& cf)
            {
                for (uint32_t j = 0; j < cf.ExecCount(); j++)
                {
                    uint32_t slot = cf.ExecAddress() + j;
                    if ((slot + 1) * 3 > m_count)
                    {
                        Fail(Format("instruction slot %u out of range", slot));
                        return;
                    }
                    const uint32_t* d = m_dwords + slot * 3;
                    bool fetch = (cf.ExecSequence() >> (2 * j)) & 1;
                    if (fetch)
                        EmitFetch(FetchInstruction{ { d[0], d[1], d[2] } });
                    else
                        EmitAlu(AluInstruction{ { d[0], d[1], d[2] } });
                }
            }

            // --- ALU -----------------------------------------------------

            // GLSL for temporary register `index`, optionally relative to the address register a0.
            std::string TempRegister(uint32_t index, bool relative)
            {
                if (relative)
                    return Format("r[clamp(%u + aL, 0, %u)]", index, kMaxRegisters - 1);
                return Format("r[%u]", index & (kMaxRegisters - 1));
            }

            // GLSL for float constant `index`, optionally indexed by an
            // address register (a0 when registerRelative, else the loop
            // index aL). Notes the constants used in m_info.
            std::string ConstantRegister(uint32_t index, bool addressed, bool registerRelative)
            {
                if (addressed)
                {
                    m_relativeConstants = true;
                    m_info.floatConstantCount = kFloatConstantCount;  // any of them
                    return Format("XE_C(clamp(%u + %s, 0, %u))", index, registerRelative ? "a0" : "aL", kFloatConstantCount - 1);
                }
                m_info.floatConstantCount = std::max(m_info.floatConstantCount, std::min(index + 1, kFloatConstantCount));
                m_usedConstants.insert(index);
                return Format("XE_C(%u)", index);
            }

            // Decodes ALU source operand i (1-3): register or constant, relative addressing,
            // swizzle, negation, absolute value.
            SourceOperand AluSource(const AluInstruction& alu, uint32_t i)
            {
                SourceOperand op;
                uint32_t reg = alu.SrcReg(i);
                op.negate = alu.SrcNegate(i);
                op.swizzle = alu.SrcSwizzle(i);
                if (alu.SrcIsTemp(i))
                {
                    op.base = TempRegister(reg & 0x3F, (reg & 0x40) != 0);
                    op.absolute = (reg & 0x80) != 0;
                }
                else
                {
                    op.base = ConstantRegister(reg, alu.SrcConstAddressed(i), alu.ConstAddressRegisterRelative());
                    op.absolute = alu.AbsConstants();
                }
                return op;
            }

            // Applies an operand's absolute value and negation modifiers to an expression.
            static std::string Apply(const SourceOperand& op, const std::string& swizzled)
            {
                std::string value = swizzled;
                if (op.absolute)
                    value = "abs(" + value + ")";
                if (op.negate)
                    value = "-" + value;
                return value;
            }

            // The operand as a vec4 with its swizzle and modifiers.
            static std::string Vector(const SourceOperand& op)
            {
                std::string swizzle = ".";
                for (uint32_t c = 0; c < 4; c++)
                    swizzle += kSwizzleChars[SwizzledComponent(op.swizzle, c)];
                return Apply(op, op.base + swizzle);
            }

            // One component of the operand (after swizzle) with its modifiers, as a float.
            static std::string Component(const SourceOperand& op, uint32_t component)
            {
                return Apply(op, op.base + "." + kSwizzleChars[SwizzledComponent(op.swizzle, component)]);
            }

            // The GLSL expression for an ALU instruction's vector op on sources
            // a, b, c (Xenia's semantics). Also reports whether it sets the address
            // register, the predicate, or kills the pixel.
            std::string VectorOperation(const AluInstruction& alu, const std::string s[3], bool& writesA0,
                bool& writesPredicate, bool& kills)
            {
                const std::string& a = s[0];
                const std::string& b = s[1];
                const std::string& c = s[2];
                // One line of GLSL for each of the chip's commands. The xe_ functions do what the chip
                // does with odd numbers
                switch (alu.VectorOp())
                {
                case VectorOpcode::Add: return a + " + " + b;
                case VectorOpcode::Mul: return "xe_mul(" + a + ", " + b + ")";
                case VectorOpcode::Max: return "xe_max(" + a + ", " + b + ")";
                case VectorOpcode::Min: return "xe_min(" + a + ", " + b + ")";
                case VectorOpcode::Seq: return "vec4(equal(" + a + ", " + b + "))";
                case VectorOpcode::Sgt: return "vec4(greaterThan(" + a + ", " + b + "))";
                case VectorOpcode::Sge: return "vec4(greaterThanEqual(" + a + ", " + b + "))";
                case VectorOpcode::Sne: return "vec4(notEqual(" + a + ", " + b + "))";
                case VectorOpcode::Frc: return a + " - floor(" + a + ")";
                case VectorOpcode::Trunc: return "trunc(" + a + ")";
                case VectorOpcode::Floor: return "floor(" + a + ")";
                case VectorOpcode::Mad: return "xe_mul(" + a + ", " + b + ") + " + c;
                case VectorOpcode::CndEq: return "mix(" + c + ", " + b + ", equal(" + a + ", vec4(0.0)))";
                case VectorOpcode::CndGe: return "mix(" + c + ", " + b + ", greaterThanEqual(" + a + ", vec4(0.0)))";
                case VectorOpcode::CndGt: return "mix(" + c + ", " + b + ", greaterThan(" + a + ", vec4(0.0)))";
                case VectorOpcode::Dp4: return "vec4(xe_dot4(" + a + ", " + b + "))";
                case VectorOpcode::Dp3: return "vec4(xe_dot3(" + a + ", " + b + "))";
                case VectorOpcode::Dp2Add:
                    return "vec4(xe_mul(" + a + ".x, " + b + ".x) + xe_mul(" + a + ".y, " + b + ".y) + " + c + ".x)";
                case VectorOpcode::Cube: return "xe_cube(" + a + ")";
                case VectorOpcode::Max4: return "xe_max4(" + a + ")";
                // These compare, and remember the result for later conditions
                case VectorOpcode::SetpEqPush:
                case VectorOpcode::SetpNePush:
                case VectorOpcode::SetpGtPush:
                case VectorOpcode::SetpGePush:
                {
                    static const char* kCompare[] = { "==", "!=", ">", ">=" };
                    const char* compare = kCompare[uint32_t(alu.VectorOp()) - uint32_t(VectorOpcode::SetpEqPush)];
                    writesPredicate = true;
                    Line(Format("newP0 = (%s.w == 0.0 && %s.w %s 0.0);", a.c_str(), b.c_str(), compare));
                    return Format("vec4((%s.x == 0.0 && %s.x %s 0.0) ? 0.0 : %s.x + 1.0)", a.c_str(), b.c_str(), compare, a.c_str());
                }
                // These throw the dot away
                case VectorOpcode::KillEq:
                case VectorOpcode::KillGt:
                case VectorOpcode::KillGe:
                case VectorOpcode::KillNe:
                {
                    static const char* kCompare[] = { "equal", "greaterThan", "greaterThanEqual", "notEqual" };
                    const char* compare = kCompare[uint32_t(alu.VectorOp()) - uint32_t(VectorOpcode::KillEq)];
                    kills = true;
                    Line(Format("kill = kill || any(%s(%s, %s));", compare, a.c_str(), b.c_str()));
                    return Format("vec4(any(%s(%s, %s)) ? 1.0 : 0.0)", compare, a.c_str(), b.c_str());
                }
                case VectorOpcode::Dst:
                    return "vec4(1.0, xe_mul(" + a + ".y, " + b + ".y), " + a + ".z, " + b + ".w)";
                case VectorOpcode::MaxA:
                    writesA0 = true;
                    Line("newA0 = xe_address(" + a + ".w);");
                    return "xe_max(" + a + ", " + b + ")";
                }
                Fail(Format("unknown vector opcode %u", uint32_t(alu.VectorOp())));
                return "vec4(0.0)";
            }

            // The same for the scalar op (a, b: its one or two components).
            std::string ScalarOperation(const AluInstruction& alu, const std::string& a, const std::string& b,
                bool& writesA0, bool& writesPredicate, bool& kills)
            {
                // Compare and remember, or compare and throw away
                auto setp = [&](const std::string& condition, const std::string& otherwise) {
                    writesPredicate = true;
                    Line("newP0 = " + condition + ";");
                    return "(" + condition + " ? 0.0 : " + otherwise + ")";
                };
                auto kill = [&](const std::string& condition) {
                    kills = true;
                    Line("kill = kill || " + condition + ";");
                    return "(" + condition + " ? 1.0 : 0.0)";
                };
                // One line of GLSL for each command
                switch (alu.ScalarOp())
                {
                case ScalarOpcode::Adds: return a + " + " + b;
                case ScalarOpcode::AddsPrev: return a + " + ps";
                case ScalarOpcode::Muls: return "xe_mul(" + a + ", " + b + ")";
                case ScalarOpcode::MulsPrev: return "xe_mul(" + a + ", ps)";
                case ScalarOpcode::MulsPrev2:
                    return "((ps == -XE_FLT_MAX || isinf(ps) || isnan(ps) || isinf(" + b + ") || isnan(" + b + ") || " + b +
                        " <= 0.0) ? -XE_FLT_MAX : xe_mul(" + a + ", ps))";
                case ScalarOpcode::Maxs: return "(" + a + " >= " + b + " ? " + a + " : " + b + ")";
                case ScalarOpcode::Mins: return "(" + a + " < " + b + " ? " + a + " : " + b + ")";
                case ScalarOpcode::Seqs: return "(" + a + " == 0.0 ? 1.0 : 0.0)";
                case ScalarOpcode::Sgts: return "(" + a + " > 0.0 ? 1.0 : 0.0)";
                case ScalarOpcode::Sges: return "(" + a + " >= 0.0 ? 1.0 : 0.0)";
                case ScalarOpcode::Snes: return "(" + a + " != 0.0 ? 1.0 : 0.0)";
                case ScalarOpcode::Frcs: return a + " - floor(" + a + ")";
                case ScalarOpcode::Truncs: return "trunc(" + a + ")";
                case ScalarOpcode::Floors: return "floor(" + a + ")";
                case ScalarOpcode::Exp: return "(" + a + " == 0.0 ? 1.0 : exp2(" + a + "))";
                case ScalarOpcode::Logc:
                    return "xe_clamp_inf(" + a + " == 1.0 ? 0.0 : log2(" + a + "), XE_FLT_MAX)";
                case ScalarOpcode::Log: return "(" + a + " == 1.0 ? 0.0 : log2(" + a + "))";
                case ScalarOpcode::Rcpc: return "xe_clamp_inf(" + a + " == 1.0 ? 1.0 : 1.0 / " + a + ", XE_FLT_MAX)";
                case ScalarOpcode::Rcpf: return "xe_clamp_inf(" + a + " == 1.0 ? 1.0 : 1.0 / " + a + ", 0.0)";
                case ScalarOpcode::Rcp: return "(" + a + " == 1.0 ? 1.0 : 1.0 / " + a + ")";
                case ScalarOpcode::Rsqc:
                    return "xe_clamp_inf(" + a + " == 1.0 ? 1.0 : inversesqrt(" + a + "), XE_FLT_MAX)";
                case ScalarOpcode::Rsqf: return "xe_clamp_inf(" + a + " == 1.0 ? 1.0 : inversesqrt(" + a + "), 0.0)";
                case ScalarOpcode::Rsq: return "(" + a + " == 1.0 ? 1.0 : inversesqrt(" + a + "))";
                case ScalarOpcode::MaxAs:
                    writesA0 = true;
                    Line("newA0 = xe_address(" + a + ");");
                    return "(" + a + " >= " + b + " ? " + a + " : " + b + ")";
                case ScalarOpcode::MaxAsf:
                    writesA0 = true;
                    Line("newA0 = xe_address_floor(" + a + ");");
                    return "(" + a + " >= " + b + " ? " + a + " : " + b + ")";
                case ScalarOpcode::Subs: return a + " - " + b;
                case ScalarOpcode::SubsPrev: return a + " - ps";
                case ScalarOpcode::SetpEq: return setp("(" + a + " == 0.0)", "1.0");
                case ScalarOpcode::SetpNe: return setp("(" + a + " != 0.0)", "1.0");
                case ScalarOpcode::SetpGt: return setp("(" + a + " > 0.0)", "1.0");
                case ScalarOpcode::SetpGe: return setp("(" + a + " >= 0.0)", "1.0");
                case ScalarOpcode::SetpInv:
                    return setp("(" + a + " == 1.0)", "(" + a + " == 0.0 ? 1.0 : " + a + ")");
                case ScalarOpcode::SetpPop: return setp("(" + a + " - 1.0 <= 0.0)", "(" + a + " - 1.0)");
                case ScalarOpcode::SetpClr:
                    writesPredicate = true;
                    Line("newP0 = false;");
                    return "XE_FLT_MAX";
                case ScalarOpcode::SetpRstr: return setp("(" + a + " == 0.0)", a);
                case ScalarOpcode::KillsEq: return kill("(" + a + " == 0.0)");
                case ScalarOpcode::KillsGt: return kill("(" + a + " > 0.0)");
                case ScalarOpcode::KillsGe: return kill("(" + a + " >= 0.0)");
                case ScalarOpcode::KillsNe: return kill("(" + a + " != 0.0)");
                case ScalarOpcode::KillsOne: return kill("(" + a + " == 1.0)");
                case ScalarOpcode::Sqrt: return "sqrt(" + a + ")";
                case ScalarOpcode::Mulsc0:
                case ScalarOpcode::Mulsc1: return "xe_mul(" + a + ", " + b + ")";
                case ScalarOpcode::Addsc0:
                case ScalarOpcode::Addsc1: return a + " + " + b;
                case ScalarOpcode::Subsc0:
                case ScalarOpcode::Subsc1: return a + " - " + b;
                case ScalarOpcode::Sin: return "sin(" + a + ")";
                case ScalarOpcode::Cos: return "cos(" + a + ")";
                case ScalarOpcode::RetainPrev: return "ps";
                }
                Fail(Format("unknown scalar opcode %u", uint32_t(alu.ScalarOp())));
                return "0.0";
            }

            // Where an export register goes; empty if it's dropped.
            std::string ExportTarget(uint32_t index)
            {
                if (m_vertex)
                {
                    if (index < 16)
                    {
                        m_info.interpolatorMask |= 1u << index;
                        return Format("xe_outputs[%u]", index);
                    }
                    if (index == kExportVsPosition)
                    {
                        m_usesPosition = true;
                        m_info.writesPosition = true;
                        return "xe_position";
                    }
                    if (index == kExportAddress)
                    {
                        m_info.usesMemExport = true;
                        return m_compute ? "xe_eA" : "";  // dropped outside the compute variant
                    }
                    if (index >= kExportData0 && index < kExportData0 + kMemExportElements)
                    {
                        m_info.usesMemExport = true;
                        return m_compute ? Format("xe_eM[%u]", index - kExportData0) : "";
                    }
                    return "";  // point size / edge flag / kill vertex
                }
                if (index < 4)
                {
                    m_info.colorTargetMask |= 1u << index;
                    return Format("xe_color%u", index);
                }
                if (index == kExportPsDepth)
                {
                    m_info.writesDepth = true;
                    return "xe_depth";
                }
                return "";
            }

            // Emits one ALU instruction: the vector and scalar operations it pairs, their
            // saturation, write masks and exports.
            void EmitAlu(const AluInstruction& alu)
            {
                bool predicated = alu.IsPredicated();
                if (predicated)
                {
                    Line(Format("if (p0 == %s)", alu.PredicateCondition() ? "true" : "false"));
                }
                Line("{");
                m_indent++;

                // Read every operand before anything is written: the vector and
                // scalar operations are co-issued.
                // Each command can do two things at once: one with four numbers ("vector"), one with a
                // single number ("scalar"). First read what both need...
                uint32_t vectorOperands = VectorOperandCount(alu.VectorOp());
                std::string vectorSources[3];
                for (uint32_t i = 0; i < vectorOperands; i++)
                {
                    Line(Format("vec4 s%u = %s;", i, Vector(AluSource(alu, i + 1)).c_str()));
                    vectorSources[i] = Format("s%u", i);
                }

                std::string scalarA = "0.0", scalarB = "0.0";
                uint32_t scalarOperands = ScalarOperandCount(alu.ScalarOp());
                if (scalarOperands == 1)
                {
                    SourceOperand op = AluSource(alu, 3);
                    Line("float sa = " + Component(op, 3) + ";");
                    scalarA = "sa";
                    if (ScalarIsTwoComponent(alu.ScalarOp()))
                    {
                        Line("float sb = " + Component(op, vectorOperands == 3 ? 2 : 0) + ";");
                        scalarB = "sb";
                    }
                }
                else if (scalarOperands == 2)
                {
                    // Constant (W) and temporary register (X), both taking the
                    // third source's negation and abs_constants.
                    SourceOperand constant = AluSource(alu, 3);
                    constant.base = ConstantRegister(alu.SrcReg(3), alu.SrcConstAddressed(3), alu.ConstAddressRegisterRelative());
                    constant.absolute = alu.AbsConstants();
                    SourceOperand temp = constant;
                    temp.base = TempRegister(alu.ScalarConstOpTempReg(), false);
                    Line("float sa = " + Component(constant, 3) + ";");
                    Line("float sb = " + Component(temp, 0) + ";");
                    scalarA = "sa";
                    scalarB = "sb";
                }

                // ...then calculate...
                bool writesA0 = false, writesPredicate = false, kills = false;
                std::string vector = VectorOperation(alu, vectorSources, writesA0, writesPredicate, kills);
                Line("vec4 v = " + vector + ";");
                std::string scalar = ScalarOperation(alu, scalarA, scalarB, writesA0, writesPredicate, kills);
                Line("float s = " + scalar + ";");
                if (alu.ScalarOp() != ScalarOpcode::RetainPrev)
                    Line("ps = s;");
                // ...and limit the results to 0..1 if the command says so
                if (alu.VectorClamp())
                    Line("v = clamp(v, 0.0, 1.0);");
                if (alu.ScalarClamp())
                    Line("s = clamp(s, 0.0, 1.0);");

                // Writes.
                if (alu.IsExport())
                {
                    std::string target = ExportTarget(alu.VectorDest());
                    if (!target.empty())
                    {
                        uint32_t vectorMask = alu.VectorResultMask();
                        uint32_t scalarMask = alu.ScalarResultMask();
                        uint32_t zeroMask = alu.Constant0Mask();
                        uint32_t oneMask = alu.Constant1Mask();
                        // For each of the four numbers: does it get one from the vector, the scalar,
                        // or simply 0 or 1?
                        for (uint32_t c = 0; c < 4; c++)
                        {
                            const char* value = nullptr;
                            std::string component = Format("v.%c", kSwizzleChars[c]);
                            if (vectorMask & (1u << c))
                                value = component.c_str();
                            else if (scalarMask & (1u << c))
                                value = "s";
                            else if (zeroMask & (1u << c))
                                value = "0.0";
                            else if (oneMask & (1u << c))
                                value = "1.0";
                            if (value)
                                Line(Format("%s.%c = %s;", target.c_str(), kSwizzleChars[c], value));
                        }
                        uint32_t dest = alu.VectorDest();
                        if (m_compute && dest >= kExportData0 && dest < kExportData0 + kMemExportElements)
                            Line(Format("xe_eM_written |= %uu;", 1u << (dest - kExportData0)));
                    }
                    // The float constants feeding eA are memexport stream
                    // constant candidates: the renderer checks them for the
                    // stream signature to learn which memory gets written.
                    if (m_vertex && alu.VectorDest() == kExportAddress)
                        for (uint32_t i = 1; i <= 3; i++)
                            if (!alu.SrcIsTemp(i) && !alu.SrcConstAddressed(i) &&
                                std::find(m_info.memExportStreamConstants.begin(), m_info.memExportStreamConstants.end(),
                                    alu.SrcReg(i)) == m_info.memExportStreamConstants.end())
                                m_info.memExportStreamConstants.push_back(alu.SrcReg(i));
                }
                else
                {
                    // Into a register: which of its four numbers get a new value?
                    uint32_t vectorMask = alu.VectorResultMask();
                    if (vectorMask)
                    {
                        std::string reg = TempRegister(alu.VectorDest(), alu.VectorDestRelative());
                        std::string mask;
                        for (uint32_t c = 0; c < 4; c++)
                            if (vectorMask & (1u << c))
                                mask += kSwizzleChars[c];
                        Line(Format("%s.%s = v.%s;", reg.c_str(), mask.c_str(), mask.c_str()));
                    }
                    uint32_t scalarMask = alu.ScalarResultMask();
                    if (scalarMask)
                    {
                        std::string reg = TempRegister(alu.ScalarDest(), alu.ScalarDestRelative());
                        std::string mask;
                        for (uint32_t c = 0; c < 4; c++)
                            if (scalarMask & (1u << c))
                                mask += kSwizzleChars[c];
                        Line(Format("%s.%s = vec4(s).%s;", reg.c_str(), mask.c_str(), mask.c_str()));
                    }
                }
                // Only now do the other results count, because the command itself still had to see the
                // old ones
                if (writesA0)
                    Line("a0 = newA0;");
                if (writesPredicate)
                    Line("p0 = newP0;");
                if (kills)
                {
                    m_info.usesKill = true;
                    if (!m_vertex)
                        // Not in depth-only EDRAM mode (flags bit 22, set
                        // by the renderer): the console doesn't run the
                        // pixel shader there.
                        Line("if (kill && (xe_sys.flags & 0x400000u) == 0u) discard;");
                }

                m_indent--;
                Line("}");
            }

            // --- Fetch ---------------------------------------------------

            // GLSL assignments writing a fetch's result into its destination register through the
            // destination swizzle (components set to 0/1 or kept).
            static std::string DestinationWrites(const FetchInstruction& f, const std::string& value)
            {
                // 3 bits per destination component: 0-3 = fetched component,
                // 4 = 0, 5 = 1, 6/7 = keep.
                std::string out;
                for (uint32_t c = 0; c < 4; c++)
                {
                    uint32_t select = (f.DstSwizzle() >> (3 * c)) & 7;
                    if (select >= 6)
                        continue;
                    std::string source = select < 4 ? value + "." + kSwizzleChars[select] : (select == 4 ? "0.0" : "1.0");
                    if (!out.empty())
                        out += ' ';
                    out += Format("dst.%c = %s;", kSwizzleChars[c], source.c_str());
                }
                return out;
            }

            // Emits a vertex or texture fetch.
            void EmitFetch(const FetchInstruction& f)
            {
                if (f.IsPredicated())
                    Line(Format("if (p0 == %s)", f.PredicateCondition() ? "true" : "false"));
                Line("{");
                m_indent++;
                if (f.Opcode() == FetchOpcode::VertexFetch)
                    EmitVertexFetch(f);
                else
                    EmitTextureFetch(f);
                m_indent--;
                Line("}");
            }

            // Emits a vertex fetch: reads the element from the vertex memory buffer (through the
            // fetch constant's offset, stride and endian) and converts it from its vertex format to
            // floats.
            void EmitVertexFetch(const FetchInstruction& f)
            {
                if (!f.VertexIsMini())
                    m_previousFullFetch = f;
                const FetchInstruction& full = m_previousFullFetch;
                if (!m_vertex)
                {
                    Fail("vertex fetch in a pixel shader");
                    return;
                }

                uint32_t constant = full.VertexConstIndex();
                std::string index = Format("%s.%c", TempRegister(full.SrcReg(), full.SrcRelative()).c_str(),
                    kSwizzleChars[full.VertexSrcSwizzle()]);
                Line(Format("int index = int(%s(%s));", full.VertexIndexRounded() ? "xe_round_index" : "floor", index.c_str()));
                Line(Format("int address = index * %u + %d;", full.VertexStride(), f.VertexOffset()));

                // Component values as written, unconverted.
                std::string raw;
                uint32_t components = 0;
                bool packed = false;
                int widths[4] = {}, offsets[4] = {};
                // How many numbers there are, and how many bits each one has
                switch (f.VertexDataFormat())
                {
                case VertexFormat::F8_8_8_8:
                    packed = true, components = 4;
                    widths[0] = widths[1] = widths[2] = widths[3] = 8;
                    offsets[1] = 8, offsets[2] = 16, offsets[3] = 24;
                    break;
                case VertexFormat::F2_10_10_10:
                    packed = true, components = 4;
                    widths[0] = widths[1] = widths[2] = 10, widths[3] = 2;
                    offsets[1] = 10, offsets[2] = 20, offsets[3] = 30;
                    break;
                case VertexFormat::F10_11_11:
                    packed = true, components = 3;
                    widths[0] = widths[1] = 11, widths[2] = 10;
                    offsets[1] = 11, offsets[2] = 22;
                    break;
                case VertexFormat::F11_11_10:
                    packed = true, components = 3;
                    widths[0] = 10, widths[1] = widths[2] = 11;
                    offsets[1] = 10, offsets[2] = 21;
                    break;
                case VertexFormat::F16_16:
                    packed = true, components = 2;
                    widths[0] = widths[1] = 16;
                    offsets[1] = 16;
                    break;
                case VertexFormat::F16_16_16_16:
                    packed = true, components = 4;
                    widths[0] = widths[1] = widths[2] = widths[3] = 16;
                    offsets[1] = offsets[3] = 16;
                    break;
                case VertexFormat::F16_16_Float:
                    Line(Format("vec4 fetched = vec4(unpackHalf2x16(xe_vfetch(%u, address)), 0.0, 1.0);", constant));
                    components = 2;
                    break;
                case VertexFormat::F16_16_16_16_Float:
                    Line(Format("vec4 fetched = vec4(unpackHalf2x16(xe_vfetch(%u, address)), unpackHalf2x16(xe_vfetch(%u, address + 1)));",
                        constant, constant));
                    components = 4;
                    break;
                case VertexFormat::F32:
                case VertexFormat::F32_32:
                case VertexFormat::F32_32_32_32:
                case VertexFormat::F32_Float:
                case VertexFormat::F32_32_Float:
                case VertexFormat::F32_32_32_Float:
                case VertexFormat::F32_32_32_32_Float:
                {
                    VertexFormat format = f.VertexDataFormat();
                    components = (format == VertexFormat::F32 || format == VertexFormat::F32_Float) ? 1
                        : (format == VertexFormat::F32_32 || format == VertexFormat::F32_32_Float) ? 2
                        : format == VertexFormat::F32_32_32_Float ? 3 : 4;
                    bool isFloat = format == VertexFormat::F32_Float || format == VertexFormat::F32_32_Float ||
                        format == VertexFormat::F32_32_32_Float || format == VertexFormat::F32_32_32_32_Float;
                    std::string words[4] = { "0u", "0u", "0u", "0u" };
                    for (uint32_t c = 0; c < components; c++)
                        words[c] = Format("xe_vfetch(%u, address + %u)", constant, c);
                    if (isFloat)
                    {
                        Line(Format("vec4 fetched = vec4(uintBitsToFloat(%s), uintBitsToFloat(%s), uintBitsToFloat(%s), %s);",
                            words[0].c_str(), words[1].c_str(), words[2].c_str(),
                            components == 4 ? ("uintBitsToFloat(" + words[3] + ")").c_str() : "1.0"));
                    }
                    else
                    {
                        // 32-bit integers, optionally normalized.
                        const char* convert = f.VertexIsSigned() ? "vec4(ivec4(" : "vec4(uvec4(";
                        Line(Format("vec4 fetched = %s%s, %s, %s, %s));", convert, words[0].c_str(), words[1].c_str(),
                            words[2].c_str(), words[3].c_str()));
                        if (!f.VertexIsInteger())
                        {
                            if (!f.VertexIsSigned())
                                Line("fetched *= 1.0 / 4294967295.0;");
                            else if (f.VertexSignedRfZeroClamp())
                                Line("fetched *= 1.0 / 2147483647.0;");
                            else
                                Line("fetched = fetched * (1.0 / 2147483647.5) + (0.5 / 2147483647.5);");
                        }
                        if (components < 4)
                            Line(Format("fetched.w = 1.0;"));
                    }
                    break;
                }
                default:
                    Fail(Format("unsupported vertex format %u", uint32_t(f.VertexDataFormat())));
                    return;
                }

                if (packed)
                {
                    // Words in the order the components use them.
                    uint32_t wordCount = (f.VertexDataFormat() == VertexFormat::F16_16_16_16) ? 2 : 1;
                    Line(Format("uint w0 = xe_vfetch(%u, address);", constant));
                    if (wordCount == 2)
                        Line(Format("uint w1 = xe_vfetch(%u, address + 1);", constant));
                    std::string values[4];
                    // Take each number out of its bits. If it isn't meant as a whole number, stretch
                    // it to 0..1 or -1..1
                    for (uint32_t c = 0; c < 4; c++)
                    {
                        if (c >= components)
                        {
                            values[c] = c == 3 ? "1.0" : "0.0";
                            continue;
                        }
                        const char* word = (wordCount == 2 && c >= 2) ? "w1" : "w0";
                        int width = widths[c];
                        if (f.VertexIsSigned())
                        {
                            std::string extracted = Format("float(bitfieldExtract(int(%s), %d, %d))", word, offsets[c], width);
                            if (f.VertexIsInteger())
                                values[c] = extracted;
                            else
                            {
                                float maxValue = float((1u << (width - 1)) - 1);
                                if (f.VertexSignedRfZeroClamp())
                                    values[c] = Format("max(%s * %.9g, -1.0)", extracted.c_str(), 1.0f / maxValue);
                                else
                                    values[c] = Format("(%s * 2.0 + 1.0) * %.9g", extracted.c_str(), 1.0 / (double((1u << width) - 1)));
                            }
                        }
                        else
                        {
                            std::string extracted = Format("float(bitfieldExtract(%s, %d, %d))", word, offsets[c], width);
                            values[c] = f.VertexIsInteger() ? extracted
                                                            : Format("%s * %.9g", extracted.c_str(), 1.0 / double((1u << width) - 1));
                        }
                    }
                    Line(Format("vec4 fetched = vec4(%s, %s, %s, %s);", values[0].c_str(), values[1].c_str(),
                        values[2].c_str(), values[3].c_str()));
                }
                else if (components < 4 && (f.VertexDataFormat() == VertexFormat::F32_Float ||
                                               f.VertexDataFormat() == VertexFormat::F32_32_Float ||
                                               f.VertexDataFormat() == VertexFormat::F32_32_32_Float))
                {
                    // Unused components of float formats read as 0 (w as 1).
                    for (uint32_t c = components; c < 3; c++)
                        Line(Format("fetched.%c = 0.0;", kSwizzleChars[c]));
                }

                if (f.VertexExpAdjust() != 0)
                    Line(Format("fetched *= %.9g;", double(std::ldexp(1.0, f.VertexExpAdjust()))));

                std::string dst = TempRegister(f.DstReg(), f.DstRelative());
                std::string writes = DestinationWrites(f, "fetched");
                if (!writes.empty())
                    Line(Format("vec4 dst = %s; %s %s = dst;", dst.c_str(), writes.c_str(), dst.c_str()));
            }

            // Emits a texture fetch (sample, LOD/gradient queries, or texture info) with offsets,
            // filtering overrides and the fetch constant's result conversion.
            void EmitTextureFetch(const FetchInstruction& f)
            {
                std::string dst = TempRegister(f.DstReg(), f.DstRelative());
                std::string src = TempRegister(f.SrcReg(), f.SrcRelative());
                uint32_t srcSwizzle = f.TextureSrcSwizzle();
                auto coordinate = [&](uint32_t c) {
                    return Format("%s.%c", src.c_str(), kSwizzleChars[(srcSwizzle >> (2 * c)) & 3]);
                };

                switch (f.Opcode())
                {
                case FetchOpcode::TextureFetch:
                {
                    uint32_t binding = TextureBindingFor(f.TextureConstIndex(), f.TextureDim());
                    std::string sampler = Format("xe_texture%u", binding);
                    bool volume = f.TextureDim() == TextureDimension::D3OrStacked;
                    // The sample coordinates for one of the fetch's samplers
                    // (3D-or-stacked fetches have two).
                    auto buildCoords = [&](const std::string& sampler) {
                        std::string coords;
                        switch (f.TextureDim())
                        {
                        case TextureDimension::D1:
                            coords = Format("vec2(%s, 0.5)", coordinate(0).c_str());
                            break;
                        case TextureDimension::D2:
                            coords = Format("vec2(%s, %s)", coordinate(0).c_str(), coordinate(1).c_str());
                            break;
                        case TextureDimension::D3OrStacked:
                            coords = Format("vec3(%s, %s, %s)", coordinate(0).c_str(), coordinate(1).c_str(), coordinate(2).c_str());
                            break;
                        case TextureDimension::Cube:
                            // Xenos cube coordinates: SC/TC in [1, 2) and the
                            // face ID; turn them back into a direction.
                            return Format("xe_cube_direction(vec3(%s, %s, %s))", coordinate(0).c_str(), coordinate(1).c_str(),
                                coordinate(2).c_str());
                        }
                        // Fetch offsets (half-texel steps), as multi-tap
                        // filters use them: in texels before normalizing.
                        const char* sizeType = volume ? "vec3" : "vec2";
                        float ox = f.TextureOffset(0), oy = f.TextureDim() == TextureDimension::D1 ? 0.0f : f.TextureOffset(1),
                              oz = volume ? f.TextureOffset(2) : 0.0f;
                        bool offset = ox != 0.0f || oy != 0.0f || oz != 0.0f;
                        std::string offsetVector = volume ? Format("vec3(%.9g, %.9g, %.9g)", ox, oy, oz) : Format("vec2(%.9g, %.9g)", ox, oy);
                        // The guest's texture size: the host texture can be
                        // larger (resolves at a render scale). For a 2D
                        // array, z is the layer count.
                        std::string size = Format("(%s(textureSize(%s, 0)) / xe_texture_scale(%uu))", sizeType, sampler.c_str(),
                            f.TextureConstIndex());
                        if (f.TextureUnnormalized())
                        {
                            if (offset)
                                coords = Format("(%s + %s)", coords.c_str(), offsetVector.c_str());
                            coords = Format("(%s / %s)", coords.c_str(), size.c_str());
                        }
                        else if (offset)
                            coords = Format("(%s + %s / %s)", coords.c_str(), offsetVector.c_str(), size.c_str());

                        // An instruction that forces point filtering (the
                        // host sampler follows the fetch constant, which may
                        // say linear): snap to the nearest host texel's
                        // center. Matters for data that mustn't be blended,
                        // such as depth read back as 8_8_8_8 bytes (Halo's
                        // depth restore), where a linear blend of bytes
                        // across a carry gives garbage depth.
                        // Both after sub-texel quantization (xe_snap_texcoord).
                        // Stacked textures: only x and y are texel positions.
                        std::string hostSize = Format("vec2(textureSize(%s, 0).xy)", sampler.c_str());
                        std::string xy = volume ? Format("%s.xy", coords.c_str()) : coords;
                        std::string snapped = Format("xe_snap_texcoord(%s, %s)", xy.c_str(), hostSize.c_str());
                        if (f.TextureMagFilter() == kTextureFilterPoint && f.TextureMinFilter() == kTextureFilterPoint)
                            snapped = Format("((floor(%s * %s) + 0.5) / %s)", snapped.c_str(), hostSize.c_str(), hostSize.c_str());
                        // A shader that also asks for this texture's bilinear
                        // weights (getWeights) filters by hand: point taps a
                        // guest texel apart, blended by the weights (Halo's
                        // shadow PCF). The weights are in guest texels, so
                        // each tap must be one value per guest texel. On a
                        // resolve at a render scale the taps read whichever
                        // host texel the coordinate fell in, changing value
                        // mid guest texel while the weights didn't: blocky,
                        // comb-edged shadows at scale 2 (smooth at 1). Snap
                        // those taps to one host texel per guest texel (its
                        // first; no change at scale 1).
                        if (!volume && f.TextureDim() == TextureDimension::D2 && m_weightedFetchConstants.count(f.TextureConstIndex()) &&
                            g_snapWeightedTaps)
                            snapped = Format("xe_guest_texel(%s, %s, xe_texture_scale(%uu))", snapped.c_str(), hostSize.c_str(),
                                f.TextureConstIndex());
                        return volume ? Format("vec3(%s, %s.z)", snapped.c_str(), coords.c_str()) : snapped;
                    };
                    float bias = f.TextureLodBias();
                    // The LOD: computed from the coordinates' derivatives
                    // (pixel shaders), else explicit: the register LOD
                    // (SetTextureLod, xe_lod) or 0, plus the instruction's
                    // bias (as Xenia). These were all sampled with a
                    // computed LOD before.
                    // H3_NO_REGISTER_LOD=1: computed in every pixel shader fetch, as before.
                    bool registerLod = g_registerLod && f.TextureUseRegisterLod();
                    bool explicitLod = m_vertex || (g_registerLod && (!f.TextureUseComputedLod() || registerLod));
                    std::string lod = registerLod ? Format("xe_lod + %.9g", bias) : Format("%.9g", m_vertex ? 0.0f : bias);
                    auto sampleOf = [&](const std::string& sampler, const std::string& coords) {
                        if (explicitLod)
                            return Format("textureLod(%s, %s, %s)", sampler.c_str(), coords.c_str(), lod.c_str());
                        if (bias != 0.0f)
                            return Format("texture(%s, %s, %.9g)", sampler.c_str(), coords.c_str(), bias);
                        return Format("texture(%s, %s)", sampler.c_str(), coords.c_str());
                    };
                    std::string writes = DestinationWrites(f, "fetched");
                    if (writes.empty())
                        return;
                    if (volume)
                    {
                        // Stacked textures (2D arrays) or true 3D textures,
                        // by the layer count the renderer put in tfetch.w
                        // (bits 16-26; 0: 3D). Stacked: z selects the layer
                        // (normalized like a 3D coordinate), blending the two
                        // nearest when the fetch constant filters between
                        // layers (bit 27), as a 3D texture would.
                        std::string arraySampler = Format("xe_texture%u", TextureBindingFor(f.TextureConstIndex(), f.TextureDim(), true));
                        uint32_t fc = f.TextureConstIndex();
                        Line("vec4 fetched;");
                        // Which two layers lie next to the place, and how much of each?
                        Line(Format("uint layers = (xe_sys.tfetch[%u].w >> 16) & 0x7FFu;", fc));
                        Line("if (layers != 0u)");
                        Line("{");
                        Line(Format("    vec3 sc = %s;", buildCoords(arraySampler).c_str()));
                        Line(Format("    float lp = (xe_sys.tfetch[%u].w & 0x8000000u) != 0u ? sc.z * float(layers) - 0.5 : floor(sc.z * float(layers));",
                            fc));
                        Line("    float l0 = clamp(floor(lp), 0.0, float(layers) - 1.0), l1 = min(l0 + 1.0, float(layers) - 1.0);");
                        Line(Format("    fetched = mix(%s, %s, clamp(lp - floor(lp), 0.0, 1.0));",
                            sampleOf(arraySampler, "vec3(sc.xy, l0)").c_str(), sampleOf(arraySampler, "vec3(sc.xy, l1)").c_str()));
                        Line("}");
                        Line("else");
                        Line(Format("    fetched = %s;", sampleOf(sampler, buildCoords(sampler)).c_str()));
                        Line(Format("fetched = xe_texture_result(fetched, %uu); vec4 dst = %s; %s %s = dst;", fc, dst.c_str(),
                            writes.c_str(), dst.c_str()));
                        return;
                    }
                    std::string raw = sampleOf(sampler, buildCoords(sampler));
                    // A linear fetch (by the instruction or, at run time,
                    // the fetch constant) from a resolved texture at a render scale filters in guest
                    // texels (xe_guest_bilinear) when the texture is
                    // downsized (bloom and blur chains: a quarter of the
                    // screen and less) or the draw renders into a downsized
                    // target (flags bit 24: the downsample from the full
                    // image). Full-size lookups elsewhere keep host detail. The plain sample is taken
                    // first, outside the branch, for its derivatives.
                    if (g_guestBilinear && f.TextureDim() == TextureDimension::D2 &&
                        (f.TextureMagFilter() == kTextureFilterLinear || f.TextureMagFilter() == kTextureFilterUseFetchConstant) &&
                        !m_weightedFetchConstants.count(f.TextureConstIndex()))
                    {
                        uint32_t fc = f.TextureConstIndex();
                        m_usesGuestBilinear = true;
                        Line(Format("vec4 plain = %s;", raw.c_str()));
                        Line(Format("float tex_scale = xe_texture_scale(%uu);", fc));
                        // tfetch.w bit 16: a resolved texture the fetch
                        // filters linearly (renderer/textures.cpp).
                        Line(Format("if (tex_scale > 1.0 && (xe_sys.tfetch[%uu].w & 0x10000u) != 0u &&", fc));
                        Line(Format("    ((xe_sys.flags & 0x1000000u) != 0u || float(textureSize(%s, 0).x) <= %.1f * tex_scale))",
                            sampler.c_str(), kGuestBilinearMaxWidth));
                        Line(Format("    plain = xe_guest_bilinear(%s, %s, tex_scale);", sampler.c_str(), buildCoords(sampler).c_str()));
                        raw = "plain";
                    }
                    if (g_borderClamp && f.TextureDim() != TextureDimension::Cube)
                    {
                        // Clamp-to-border (g_borderClamp): fade the edge-
                        // clamped sample by the coordinates' guest texels
                        // inside, before the fetch constant's conversion as a
                        // sampler's border color would be.
                        bool point = f.TextureMagFilter() == kTextureFilterPoint && f.TextureMinFilter() == kTextureFilterPoint;
                        Line(Format("vec2 border_coords = %s;", buildCoords(sampler).c_str()));
                        raw = Format("xe_border(%s, border_coords, vec2(textureSize(%s, 0)) / xe_texture_scale(%uu), %s, %uu)",
                            sampleOf(sampler, "border_coords").c_str(), sampler.c_str(), f.TextureConstIndex(),
                            point ? "false" : "true", f.TextureConstIndex());
                    }
                    std::string sample = Format("xe_texture_result(%s, %uu)", raw.c_str(), f.TextureConstIndex());
                    Line(Format("vec4 fetched = %s; vec4 dst = %s; %s %s = dst;", sample.c_str(), dst.c_str(), writes.c_str(),
                        dst.c_str()));
                    return;
                }
                case FetchOpcode::GetTextureWeights:
                {
                    // Bilinear weights: the fractional texel position, in
                    // guest texels, with the instruction's offset (as
                    // Xenia: fract(coords * size + offset - 0.5)). Halo's
                    // shadow PCF asks for weights at offset +0.5 to line them
                    // up with its point taps at floor(coords * size) + {-1,
                    // 0, 1}; without the offset the weights were half a texel
                    // off and every shadow map texel edge became a hard step
                    // (blocky shadows, flicker as they move).
                    // H3_NO_WEIGHTS_OFFSET=1: the old behaviour (no offset).
                    // Where between four dots does the place lie?
                    uint32_t binding = TextureBindingFor(f.TextureConstIndex(), f.TextureDim());
                    float ox = g_weightsOffset ? f.TextureOffset(0) : 0.0f;
                    float oy = g_weightsOffset && f.TextureDim() != TextureDimension::D1 ? f.TextureOffset(1) : 0.0f;
                    std::string texels = Format("vec2(%s, %s)", coordinate(0).c_str(), coordinate(1).c_str());
                    if (!f.TextureUnnormalized() || !g_weightsOffset)
                        texels = Format("%s * (vec2(textureSize(xe_texture%u, 0).xy) / xe_texture_scale(%uu))", texels.c_str(),
                            binding, f.TextureConstIndex());
                    Line(Format("vec2 texel = %s + vec2(%.9g, %.9g);", texels.c_str(), ox - 0.5f, oy - 0.5f));
                    std::string writes = DestinationWrites(f, "fetched");
                    if (!writes.empty())
                        Line(Format("vec4 fetched = vec4(fract(texel), 0.0, 0.0); vec4 dst = %s; %s %s = dst;", dst.c_str(),
                            writes.c_str(), dst.c_str()));
                    return;
                }
                // Which of the smaller levels fits?
                case FetchOpcode::GetTextureComputedLod:
                {
                    std::string writes = DestinationWrites(f, "fetched");
                    if (!writes.empty() && !m_vertex)
                    {
                        uint32_t binding = TextureBindingFor(f.TextureConstIndex(), f.TextureDim());
                        Line(Format("vec4 fetched = vec4(textureQueryLod(xe_texture%u, vec2(%s, %s)).y); vec4 dst = %s; %s %s = dst;",
                            binding, coordinate(0).c_str(), coordinate(1).c_str(), dst.c_str(), writes.c_str(), dst.c_str()));
                    }
                    return;
                }
                // How fast does the place change from one dot to the next?
                case FetchOpcode::GetTextureGradients:
                {
                    std::string writes = DestinationWrites(f, "fetched");
                    if (!writes.empty() && !m_vertex)
                        Line(Format("vec2 g = vec2(%s, %s); vec4 fetched = vec4(dFdx(g.x), dFdy(g.x), dFdx(g.y), dFdy(g.y)); "
                                    "vec4 dst = %s; %s %s = dst;",
                            coordinate(0).c_str(), coordinate(1).c_str(), dst.c_str(), writes.c_str(), dst.c_str()));
                    return;
                }
                case FetchOpcode::SetTextureLod:
                    Line(Format("xe_lod = %s;", coordinate(0).c_str()));
                    return;
                case FetchOpcode::SetTextureGradientsHorz:
                case FetchOpcode::SetTextureGradientsVert:
                case FetchOpcode::GetTextureBorderColorFrac:
                    // Register gradients aren't used by the sampling above.
                    return;
                default:
                    Fail(Format("unknown fetch opcode %u", uint32_t(f.Opcode())));
                    return;
                }
            }

            // --- Assembly ------------------------------------------------

            // The GLSL sampler type for a texture dimension.
            std::string SamplerType(TextureDimension dimension)
            {
                switch (dimension)
                {
                case TextureDimension::D1: return "sampler2D";  // SDL_GPU has no 1D textures
                case TextureDimension::D2: return "sampler2D";
                case TextureDimension::D3OrStacked: return "sampler3D";
                case TextureDimension::Cube: return "samplerCube";
                }
                return "sampler2D";
            }

            // Whether this shader reads float constants from the draws'
            // storage buffer (else a uniform block; compute shaders always).
            bool StorageConstants() const { return !m_compute && g_storageConstants; }

            // Assembles the final GLSL: header, interface declarations, helper functions, the body
            // and main().
            std::string EmitShader()
            {
                // SDL_GPU's descriptor sets: vertex 0 (resources) / 1
                // (uniforms), fragment 2 / 3, compute 0 (read-only resources),
                // 1 (read-write), 2 (uniforms).
                uint32_t textureSet = m_vertex ? 0 : 2;
                uint32_t uniformSet = m_compute ? 2 : (m_vertex ? 1 : 3);

                std::string out = "#version 450\n";
                // Float constants (XE_C(i): constant i). Compute shaders
                // (memory export) get them pushed as a uniform block. Draws
                // read them from a storage buffer holding every draw's
                // snapshots of a flush (renderer/draw.cpp): the draw's first
                // instance indexes its header there, (vertex base, pixel
                // base) in vec4s, and the vertex shader hands the pixel base
                // on as a flat interpolator. Pushing ~12 MB of uniforms a
                // frame, draw by draw, cost more CPU than the draws.
                if (!StorageConstants())
                {
                    out += Format("layout(std140, set = %u, binding = 0) uniform XeFloatConstants { vec4 c[%u]; };\n", uniformSet,
                        kFloatConstantCount);
                    out += "#define XE_C(i) c[i]\n";
                }
                else
                {
                    out += Format("layout(std430, set = %u, binding = %u) readonly buffer XeFloatConstants { uvec4 xe_constants[]; };\n",
                        textureSet, m_info.storageBufferBinding + (m_vertex ? 1 : 0));
                    out += "#define XE_C(i) uintBitsToFloat(xe_constants[xe_constant_base + uint(i)])\n";
                    out += Format("layout(location = %u) flat %s uint xe_ps_constant_base;\n", kConstantBaseLocation,
                        m_vertex ? "out" : "in");
                    out += "#define XE_STORAGE_CONSTANTS\n";
                }
                out += Format("layout(std140, set = %u, binding = 1) uniform XeSystem\n{\n"
                              "    uvec4 bools[2];\n    uvec4 loops[8];\n    uvec4 vfetch[96];\n"
                              "    vec4 ndc_scale;\n    vec4 ndc_offset;\n    uint ps_param_gen;\n    uint flags;\n    uint rect_indices;\n    uint tess_segments;\n    uint tess_patch_base;\n    float depth_bias_slope;\n    float point_size;\n"
                              "    uvec4 tfetch[32];\n    vec4 color_exp_bias;\n    float alpha_ref;\n    float pixel_scale_x;\n    float pixel_scale_y;\n    float render_scale;\n    float target_width;\n    float target_height;\n    uint query_id;\n    uint debug_variant;\n    vec4 ucp[6];\n} xe_sys;\n",
                    uniformSet);
                for (const TextureBinding& texture : m_info.textures)
                    out += Format("layout(set = %u, binding = %u) uniform %s xe_texture%u;\n", textureSet, texture.binding,
                        texture.array ? "sampler2DArray" : SamplerType(texture.dimension).c_str(), texture.binding);
                if (m_vertex)
                {
                    out += Format("layout(std430, set = 0, binding = %u) readonly buffer XeVertexMemory { uint xe_memory[]; };\n",
                        m_info.storageBufferBinding);
                    // Draws: vertex data unchanged across frames stays in a
                    // resident buffer (renderer/draw.cpp, ResidentOffset); a
                    // fetch constant's w says which buffer it's in. After
                    // the float constants' buffer, if that's in use.
                    if (!m_compute)
                        out += Format("#define XE_RESIDENT\nlayout(std430, set = 0, binding = %u) readonly buffer XeResidentMemory { uint xe_resident[]; };\n",
                            m_info.storageBufferBinding + (StorageConstants() ? 2 : 1));
                    if (m_compute)
                    {
                        out += "layout(std430, set = 1, binding = 0) buffer XeExport { uint xe_export[]; };\n";
                        out += Format("layout(std140, set = %u, binding = 2) uniform XeExportInfo\n{\n"
                                      "    uvec4 xe_export_streams[4];\n    uint xe_export_vertex_count;\n    uint xe_export_indexed;\n"
                                      "    uint xe_export_index_offset;\n    uint xe_export_index_base;\n    uint xe_export_capacity;\n"
                                      "    uint xe_export_debug;\n    uint xe_export_record_base;\n};\n",
                            uniformSet);
                    }
                    else
                        out += "layout(location = 0) out vec4 xe_out[16];\n";
                }
                else
                {
                    out += "layout(location = 0) in vec4 xe_in[16];\n";
                    for (uint32_t i = 0; i < 4; i++)
                        if (m_info.colorTargetMask & (1u << i))
                            out += Format("layout(location = %u) out vec4 xe_color%u_out;\n", i, i);
                }
                out += kPrelude;
                out += kPwlGammaGlsl;
                if (g_borderClamp)
                    out += kBorderGlsl;
                if (m_usesGuestBilinear)
                    out += kGuestBilinearGlsl;
                if (!m_vertex && !m_compute && g_centeredPositions)
                    out += kPixelPositionGlsl;
                if (m_compute)
                    out += kMemExportFunctions;

                if (m_vertex)
                {
                    out += R"(
// Dword `offset` of vertex fetch constant `constant`'s data, byte-swapped;
// 0 past the end, like the hardware.
uint xe_vfetch(uint constant, int offset)
{
    uvec4 info = xe_sys.vfetch[constant];
    if (offset < 0 || uint(offset) >= info.y)
        return 0u;
#ifdef XE_RESIDENT
    if (info.w != 0u)
        return xe_swap(xe_resident[info.x + uint(offset)], info.z);
#endif
    return xe_swap(xe_memory[info.x + uint(offset)], info.z);
}
float xe_round_index(float value) { return floor(value + 0.5); }
)";
                }
                out += R"(
// The "cube" ALU op: cube map face coordinates (t, s, 2 * major axis, face
// index) for a direction.
vec4 xe_cube(vec4 v)
{
    // v is src0 = source.zzxy: x = v.z, y = v.w, z = v.x.
    float x = v.z, y = v.w, z = v.x;
    float tc, sc, ma, id;
    if (abs(z) >= abs(x) && abs(z) >= abs(y)) { tc = -y; sc = z < 0.0 ? -x : x; ma = 2.0 * z; id = z < 0.0 ? 5.0 : 4.0; }
    else if (abs(y) >= abs(x)) { tc = y < 0.0 ? -z : z; sc = x; ma = 2.0 * y; id = y < 0.0 ? 3.0 : 2.0; }
    else { tc = -y; sc = x < 0.0 ? z : -z; ma = 2.0 * x; id = x < 0.0 ? 1.0 : 0.0; }
    return vec4(tc, sc, ma, id);
}
// The "max4" ALU op: the largest component, broadcast.
vec4 xe_max4(vec4 v)
{
    if (v.x > v.y && v.x > v.z && v.x > v.w) return vec4(v.x);
    if (v.y > v.z && v.y > v.w) return vec4(v.y);
    if (v.z > v.w) return vec4(v.z);
    return vec4(v.w);
}
// Texture coordinates quantized to 1/256 of a host texel, as texture units
// address texels in fixed point (8 sub-texel bits). Interpolated
// coordinates that the console delivers exactly on a texel edge (D3D's
// integer pixel centers) come out a hair below it on the host, and nearest
// filtering then picks the previous texel (Halo's depth restore read every
// depth one texel up and left). A coordinate exactly on an edge picks the
// texel after it, as on the console: the half-step bias (1/512 texel) makes
// that unambiguous on the host and is invisible to linear filtering.
vec2 xe_snap_texcoord(vec2 coords, vec2 size)
{
    return (round(coords * size * 256.0) + 0.5) / (256.0 * size);
}

// A coordinate moved to the center of the first host texel of the guest
// texel it is in (scale: host texels per guest texel; 1: unchanged).
vec2 xe_guest_texel(vec2 coords, vec2 hostSize, float scale)
{
    if (scale <= 1.0)
        return coords;
    vec2 guestSize = hostSize / scale;
    return (floor(coords * guestSize) + 0.5 / scale) / guestSize;
}

// Host texels per guest texel of a fetch constant's texture (tfetch.w bits
// 8-15; resolved textures are larger at a render scale).
float xe_texture_scale(uint fetchConstant)
{
    uint scale = (xe_sys.tfetch[fetchConstant].w >> 8) & 0xFFu;
    return scale == 0u ? 1.0 : float(scale);
}

// The texture fetch constant's view of a sample (xe_sys.tfetch, set for
// textures decoded from memory): per-component sign mode (signed, biased,
// gamma), then the swizzle, then the exponent adjustment.
vec4 xe_texture_result(vec4 v, uint fetchConstant)
{
    uvec4 t = xe_sys.tfetch[fetchConstant];
    uint apply = t.w & 0xFFu;
    if (apply == 0u)
        return v;
    for (int i = 0; i < 4; i++)
    {
        uint sign = (t.y >> (2 * i)) & 3u;
        if (sign == 1u && apply == 2u)
        {
            float s = floor(v[i] * 65535.0 + 0.5);
            v[i] = max((s >= 32768.0 ? s - 65536.0 : s) / 32767.0, -1.0);
        }
        else if (sign == 1u)
        {
            float s = floor(v[i] * 255.0 + 0.5);
            v[i] = max((s >= 128.0 ? s - 256.0 : s) / 127.0, -1.0);
        }
        else if (sign == 2u)
            v[i] = v[i] * 2.0 - 1.0;
        else if (sign == 3u)
            v[i] = (xe_sys.flags & 0x800u) != 0u ? v[i] * v[i] : xe_pwl_gamma_to_linear(v[i]);
    }
    vec4 r;
    for (int i = 0; i < 4; i++)
    {
        uint s = (t.x >> (3 * i)) & 7u;
        r[i] = s < 4u ? v[s] : (s == 5u ? 1.0 : 0.0);
    }
    return r * exp2(float(int(t.z)));
}

// Xenos compare functions: never, <, ==, <=, >, !=, >=, always.
bool xe_compare(uint func, float a, float b)
{
    switch (func)
    {
    case 0u: return false;
    case 1u: return a < b;
    case 2u: return a == b;
    case 3u: return a <= b;
    case 4u: return a > b;
    case 5u: return a != b;
    case 6u: return a >= b;
    default: return true;
    }
}

// Turns cube texture coordinates (face s, t and face index) back into a
// direction for a host samplerCube.
vec3 xe_cube_direction(vec3 stf)
{
    // Inverse of cube + "mad r.xy, r, 1/|ma|, 1.5": face coordinates in
    // [1, 2) back to [-1, 1], then to a direction for the face.
    vec2 st = stf.xy * 2.0 - 3.0;
    int face = int(stf.z + 0.5);
    if (face == 0) return vec3(1.0, -st.y, -st.x);
    if (face == 1) return vec3(-1.0, -st.y, st.x);
    if (face == 2) return vec3(st.x, 1.0, st.y);
    if (face == 3) return vec3(st.x, -1.0, -st.y);
    if (face == 4) return vec3(st.x, -st.y, 1.0);
    return vec3(-st.x, -st.y, -1.0);
}
)";

                if (m_vertex)
                    out += "\nvoid xe_vertex_shader(int xe_vertex_index, vec3 xe_domain, out vec4 xe_position, out vec4 xe_outputs[16])\n{\n";
                else
                    out += "\nvoid main()\n{\n";
                if (StorageConstants())  // the draw's constants (see the XE_C declaration)
                    out += m_vertex ? "    uint xe_constant_base = xe_constants[gl_InstanceIndex].x;\n"
                                    : "    uint xe_constant_base = xe_ps_constant_base;\n";
                // The body, with registers as variables where possible
                // (ScalarRegisters); r0 and r1 take a vertex shader's inputs.
                std::set<uint32_t> registers = { 0, 1 };
                // (Operands are decoded even where unused: look at what was emitted.)
                bool scalarRegisters = m_structured && m_body.find("r[clamp(") == std::string::npos;
                std::string body = CompactConstants(m_body);
                if (scalarRegisters)
                    body = ScalarRegisters(body, registers);
                auto reg = [&](uint32_t i) { return scalarRegisters ? Format("r%u", i) : Format("r[%u]", i); };
                if (scalarRegisters)
                {
                    for (uint32_t i : registers)
                        out += !m_vertex && i < 16 ? Format("    vec4 r%u = xe_in[%u];\n", i, i) : Format("    vec4 r%u = vec4(0.0);\n", i);
                }
                else
                    out += "    vec4 r[64];\n    for (int i = 0; i < 64; i++) r[i] = vec4(0.0);\n";
                out += "    int a0 = 0;\n    int aL = 0;\n    bool p0 = false;\n    float ps = 0.0;\n    float xe_lod = 0.0;\n";
                out += "    int newA0 = 0;\n    bool newP0 = false;\n    bool kill = false;\n";
                if (!m_debug.empty())
                    out += "    vec4 xe_debug = vec4(0.0);\n";
                if (!m_structured)
                {
                    out += "    int loopDepth = -1;\n    int loopSavedAL[4];\n    int loopIteration[4];\n    uint loopConstant[4];\n";
                    out += "    int callDepth = -1;\n    int callStack[4];\n";
                }
                if (m_vertex)
                {
                    out += "    xe_position = vec4(0.0, 0.0, 0.0, 1.0);\n";
                    out += "    for (int i = 0; i < 16; i++) xe_outputs[i] = vec4(0.0);\n";
                    // Tessellated patches (flags bit 10) get the patch's
                    // domain location and index instead of a vertex index
                    // (see kVertexMain).
                    out += "    if ((xe_sys.flags & 1024u) != 0u)\n    {\n"
                           "        " + reg(0) + ".xyz = xe_domain.zyx;\n        " + reg(1) + ".x = float(xe_vertex_index);\n    }\n"
                           "    else\n        " + reg(0) + ".x = float(xe_vertex_index);\n";
                }
                else
                {
                    // The pixel position: samples of one guest pixel share
                    // it, but at a render scale above 1 it keeps steps of
                    // 1/scale so screen-space lookups stay sharp.
                    // g_centeredPositions, on MSAA surfaces: each step sits
                    // where a lookup at position + 0.5 (D3D's pixel center)
                    // hits the center of its own host texel, never below the
                    // whole pixel (so floor() still gives the pixel). Plain steps of 1/2 put
                    // the second one at x.5: its lookups landed on the edge
                    // between this guest texel and the next and blended both
                    // half and half. At the bottom of a predicated tile the
                    // next row isn't drawn yet: the menu's 4x lighting pass
                    // darkened the last row of every tile (lines across the
                    // menu at 2x).
                    const char* position = g_centeredPositions
                        ? "xe_pixel_position(gl_FragCoord.xy, vec2(xe_sys.pixel_scale_x, xe_sys.pixel_scale_y), xe_sys.render_scale, gl_FrontFacing)"
                        : "vec4(floor(gl_FragCoord.xy * xe_sys.render_scale / vec2(xe_sys.pixel_scale_x, xe_sys.pixel_scale_y)) / xe_sys.render_scale, gl_FrontFacing ? 0.0 : -0.0, 0.0)";
                    if (scalarRegisters)
                    {
                        // Only registers the shader reads can matter.
                        out += Format("    vec4 xe_param_gen = %s;\n", position);
                        for (uint32_t i : registers)
                            out += Format("    if (xe_sys.ps_param_gen == %uu) r%u = xe_param_gen;\n", i, i);
                    }
                    else
                    {
                        out += "    for (int i = 0; i < 16; i++) r[i] = xe_in[i];\n";
                        out += Format("    if (xe_sys.ps_param_gen < 64u)\n        r[xe_sys.ps_param_gen] = %s;\n", position);
                    }
                    for (uint32_t i = 0; i < 4; i++)
                        if (m_info.colorTargetMask & (1u << i))
                            out += Format("    vec4 xe_color%u = vec4(0.0);\n", i);
                    if (m_info.writesDepth)
                        out += "    vec4 xe_depth = vec4(gl_FragCoord.z);\n";
                }
                if (m_structured)
                    out += body;
                else
                {
                    out += "    int pc = 0;\n    bool running = true;\n";
                    out += "    while (running)\n    {\n        switch (pc)\n        {\n";
                    out += body;
                    out += "        default:\n            running = false;\n            break;\n";
                    out += "        }\n    }\n";
                }
                if (m_vertex)
                {
                    if (m_compute)
                        out += "    xe_memexport_flush();\n";
                    out += "}\n";
                    out += m_compute ? kComputeMain : kVertexMain;
                    return out;
                }
                // Alpha test (RB_COLORCONTROL): flags bits 5-7 compare
                // function, bit 8 enable; color 0's alpha against alpha_ref.
                if (m_info.colorTargetMask & 1)
                    out += "    if ((xe_sys.flags & 0x100u) != 0u && !xe_compare((xe_sys.flags >> 5) & 7u, xe_color0.a, xe_sys.alpha_ref))\n"
                           "        discard;\n";
                for (uint32_t i = 0; i < 4; i++)
                    if (m_info.colorTargetMask & (1u << i))
                    {
                        out += Format("    xe_color%u_out = xe_color%u * xe_sys.color_exp_bias[%u];\n", i, i, i);
                        out += Format("    if ((xe_sys.flags & %uu) != 0u)\n        xe_color%u_out = clamp(xe_color%u_out, 0.0, 1.0);\n",
                            0x1000u << i, i, i);
                    }
                if (!m_debug.empty() && (m_info.colorTargetMask & 1))
                    out += "    if (xe_sys.debug_variant != 0u)\n        xe_color0_out = xe_debug;\n";
                // Polygon offset, slope part (the constant part moved the
                // vertices' depth): the depth's steepest screen-space change
                // times the factor. Done here rather than as host depth
                // bias since the depth is written from the shader anyway.
                // Only for rasterized depth, as on the console.
                out += m_info.writesDepth ? "    float xe_frag_depth = xe_depth.x;\n"
                                          : "    float xe_frag_depth = gl_FragCoord.z;\n"
                                            "    if (xe_sys.depth_bias_slope != 0.0)\n"
                                            "        xe_frag_depth = clamp(xe_frag_depth + xe_sys.depth_bias_slope *\n"
                                            "            max(abs(dFdx(gl_FragCoord.z)), abs(dFdy(gl_FragCoord.z))), 0.0, 1.0);\n";
                out += "    if ((xe_sys.flags & 2u) != 0u)\n        xe_frag_depth = xe_float24_round(xe_frag_depth);\n";
                out += "    gl_FragDepth = xe_frag_depth;\n";
                out += "}\n";
                return out;
            }
        };
    }

    const char* const kPwlGammaGlsl = R"(
// Xenos piecewise-linear gamma (Xenia's xenos.cc). Pieces are chosen with
// value >= threshold so NaN falls into the lowest piece.
float xe_pwl_gamma_to_linear(float gamma)
{
    gamma = clamp(gamma, 0.0, 1.0);
    float scale, offset;
    if (gamma >= 96.0 / 255.0)
    {
        if (gamma >= 192.0 / 255.0) { scale = 8.0 / 1024.0; offset = -1024.0; }
        else { scale = 4.0 / 1024.0; offset = -256.0; }
    }
    else
    {
        if (gamma >= 64.0 / 255.0) { scale = 2.0 / 1024.0; offset = -64.0; }
        else { scale = 1.0 / 1024.0; offset = 0.0; }
    }
    float linear = gamma * ((255.0 * 1024.0) * scale) + offset;
    linear += trunc(linear * scale);
    return linear * (1.0 / 1023.0);
}
float xe_linear_to_pwl_gamma(float linear)
{
    linear = clamp(linear, 0.0, 1.0);
    float scale, offset;
    if (linear >= 128.0 / 1023.0)
    {
        if (linear >= 512.0 / 1023.0) { scale = 1023.0 / 8.0; offset = 128.0 / 255.0; }
        else { scale = 1023.0 / 4.0; offset = 64.0 / 255.0; }
    }
    else
    {
        if (linear >= 64.0 / 1023.0) { scale = 1023.0 / 2.0; offset = 32.0 / 255.0; }
        else { scale = 1023.0; offset = 0.0; }
    }
    return trunc(linear * scale) * (1.0 / 255.0) + offset;
}
vec3 xe_pwl_gamma_to_linear(vec3 v)
{
    return vec3(xe_pwl_gamma_to_linear(v.r), xe_pwl_gamma_to_linear(v.g), xe_pwl_gamma_to_linear(v.b));
}
vec3 xe_linear_to_pwl_gamma(vec3 v)
{
    return vec3(xe_linear_to_pwl_gamma(v.r), xe_linear_to_pwl_gamma(v.g), xe_linear_to_pwl_gamma(v.b));
}
)";

    // The public entry points: one Translator per shader.
    TranslationResult Translate(bool isVertex, const uint32_t* dwords, uint32_t dwordCount, bool compute)
    {
        return Translator(isVertex, dwords, dwordCount, compute).Run();
    }

    // A shader's disassembly (h3shader --disasm).
    std::string Disassemble(bool isVertex, const uint32_t* dwords, uint32_t dwordCount)
    {
        return Translator(isVertex, dwords, dwordCount).Disassemble();
    }
}
