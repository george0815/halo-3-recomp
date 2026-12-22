// In short: Reads the console's formats for pictures. They are stored in small blocks in a special
// order, not line by line.
//
// Xenos texture decoding (texture.h): fetch constant parsing, layout
// (tiling, packed mips), format conversion and untiling.

#include "gpu/texture.h"

#include "memory.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace h3::gpu::texture
{
    namespace
    {
        // How a guest block becomes host data.
        enum class Convert
        {
            Copy,         // same layout as the host format
            R5G6B5,       // 16-bit packed -> RGBA8 (X in the low bits)
            R6G5B5,
            R5G5B5A1,
            R4G4B4A4,
            R11G11B10,    // unorm, X in the low 11 bits -> RGBA16
            R10G11B11,
            Dxt3a,        // 4-bit alpha block -> 4x4 R8
            Ctx1,         // two RG8 endpoints + 2-bit indices -> 4x4 RG8
        };

        // How a guest texture format is stored on the host: guest block size,
        // the host format, and the conversion between them (Copy when the host
        // format matches the guest's bytes after the endian swap).
        struct Format
        {
            uint32_t blockBytes = 0;  // guest bytes per block (or texel)
            uint32_t blockSize = 1;   // texels per block side: 1, or 4 for compressed
            SDL_GPUTextureFormat host = SDL_GPU_TEXTUREFORMAT_INVALID;
            Convert convert = Convert::Copy;
        };

        // How a xenos::TextureFormat is stored (block size, bytes) and which
        // host format/conversion decodes it. blockBytes 0: unsupported.
        Format FormatFor(uint32_t format)
        {
            switch (format)
            {
            case 2:   // k_8
            case 8:   // k_8_A
            case 9:   // k_8_B
                return { 1, 1, SDL_GPU_TEXTUREFORMAT_R8_UNORM };
            case 3: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, Convert::R5G5B5A1 };  // k_1_5_5_5
            case 4: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, Convert::R5G6B5 };    // k_5_6_5
            case 5: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, Convert::R6G5B5 };    // k_6_5_5
            case 6:   // k_8_8_8_8
            case 14:  // k_8_8_8_8_A
            case 50:  // k_8_8_8_8_AS_16_16_16_16
                return { 4, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM };
            case 7:   // k_2_10_10_10
            case 54:  // k_2_10_10_10_AS_16_16_16_16
                return { 4, 1, SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM };
            case 10: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM };  // k_8_8
            case 15: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, Convert::R4G4B4A4 };  // k_4_4_4_4
            case 16:  // k_10_11_11
            case 55:
                return { 4, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM, Convert::R10G11B11 };
            case 17:  // k_11_11_10
            case 56:
                return { 4, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM, Convert::R11G11B10 };
            case 18:  // k_DXT1
            case 51:
                return { 8, 4, SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM };
            case 19:  // k_DXT2_3
            case 52:
                return { 16, 4, SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM };
            case 20:  // k_DXT4_5
            case 53:
                return { 16, 4, SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM };
            case 24: return { 2, 1, SDL_GPU_TEXTUREFORMAT_R16_UNORM };            // k_16
            case 25: return { 4, 1, SDL_GPU_TEXTUREFORMAT_R16G16_UNORM };         // k_16_16
            case 26: return { 8, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_UNORM };   // k_16_16_16_16
            case 27:  // k_16_EXPAND (16-bit floats, as Xenia treats them)
            case 30:  // k_16_FLOAT
                return { 2, 1, SDL_GPU_TEXTUREFORMAT_R16_FLOAT };
            case 28: return { 4, 1, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT };         // k_16_16_EXPAND
            case 29: return { 8, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT };   // k_16_16_16_16_EXPAND
            case 31: return { 4, 1, SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT };         // k_16_16_FLOAT
            case 32: return { 8, 1, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT };   // k_16_16_16_16_FLOAT
            case 36: return { 4, 1, SDL_GPU_TEXTUREFORMAT_R32_FLOAT };            // k_32_FLOAT
            case 37: return { 8, 1, SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT };         // k_32_32_FLOAT
            case 38: return { 16, 1, SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT };  // k_32_32_32_32_FLOAT
            case 49: return { 16, 4, SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM };        // k_DXN
            case 58: return { 8, 4, SDL_GPU_TEXTUREFORMAT_R8_UNORM, Convert::Dxt3a };  // k_DXT3A
            case 59: return { 8, 4, SDL_GPU_TEXTUREFORMAT_BC4_R_UNORM };          // k_DXT5A
            case 60: return { 8, 4, SDL_GPU_TEXTUREFORMAT_R8G8_UNORM, Convert::Ctx1 };  // k_CTX1
            default: return {};
            }
        }

        // Host bytes per guest block after conversion.
        uint32_t HostBlockBytes(const Format& f)
        {
            switch (f.convert)
            {
            case Convert::Copy: return f.blockBytes;
            case Convert::R11G11B10:
            case Convert::R10G11B11: return 8;
            case Convert::Dxt3a: return 16;
            case Convert::Ctx1: return 32;
            default: return 4;
            }
        }

        // Smallest n with 2^n >= value.
        uint32_t Log2Ceil(uint32_t value)
        {
            uint32_t log2 = 0;
            while ((1u << log2) < value)
                log2++;
            return log2;
        }

        // Byte-swaps a block in place for a fetch constant endian mode.
        void Swap(uint8_t* data, uint32_t bytes, uint32_t endian)
        {
            switch (endian)
            {
            case 1:  // 8in16
                for (uint32_t i = 0; i + 1 < bytes; i += 2)
                    std::swap(data[i], data[i + 1]);
                break;
            case 2:  // 8in32
                for (uint32_t i = 0; i + 3 < bytes; i += 4)
                {
                    std::swap(data[i], data[i + 3]);
                    std::swap(data[i + 1], data[i + 2]);
                }
                break;
            case 3:  // 16in32
                for (uint32_t i = 0; i + 3 < bytes; i += 4)
                {
                    std::swap(data[i], data[i + 2]);
                    std::swap(data[i + 1], data[i + 3]);
                }
                break;
            default:
                break;
            }
        }

        // Widens an n-bit channel to 8 or 16 bits (max stays max: 31 -> 255).
        uint8_t Expand(uint32_t value, uint32_t bits) { return uint8_t(value * 255 / ((1u << bits) - 1)); }
        uint16_t Expand16(uint32_t value, uint32_t bits) { return uint16_t(value * 65535ull / ((1u << bits) - 1)); }

        // Converts one guest block (already byte-swapped) into host texels.
        // Uncompressed conversions write one texel; block conversions write a
        // 4x4 block row by row (rowBytes apart).
        void ConvertBlock(Convert convert, const uint8_t* src, uint8_t* dst, uint32_t rowBytes)
        {
            // The bytes of the dot as one number. Each color has a few bits of it, and gets stretched
            // to the full range
            uint32_t v16 = src[0] | (src[1] << 8);
            uint32_t v32 = v16 | (uint32_t(src[2]) << 16) | (uint32_t(src[3]) << 24);
            switch (convert)
            {
            case Convert::R5G6B5:
                dst[0] = Expand(v16 & 31, 5), dst[1] = Expand((v16 >> 5) & 63, 6), dst[2] = Expand(v16 >> 11, 5), dst[3] = 255;
                break;
            case Convert::R6G5B5:
                dst[0] = Expand(v16 & 63, 6), dst[1] = Expand((v16 >> 6) & 31, 5), dst[2] = Expand(v16 >> 11, 5), dst[3] = 255;
                break;
            case Convert::R5G5B5A1:
                dst[0] = Expand(v16 & 31, 5), dst[1] = Expand((v16 >> 5) & 31, 5), dst[2] = Expand((v16 >> 10) & 31, 5);
                dst[3] = (v16 >> 15) ? 255 : 0;
                break;
            case Convert::R4G4B4A4:
                // Four bits for each of the four colors
                for (int c = 0; c < 4; c++)
                    dst[c] = Expand((v16 >> (4 * c)) & 15, 4);
                break;
            case Convert::R11G11B10:
            case Convert::R10G11B11:
            {
                // Three colors with 10 or 11 bits: they need 16 bits each, so as not to lose anything
                uint32_t bits[3] = { 11, 11, 10 };
                if (convert == Convert::R10G11B11)
                    bits[0] = 10, bits[2] = 11;
                uint16_t out[4];
                uint32_t shift = 0;
                for (int c = 0; c < 3; c++)
                {
                    out[c] = Expand16((v32 >> shift) & ((1u << bits[c]) - 1), bits[c]);
                    shift += bits[c];
                }
                out[3] = 65535;
                memcpy(dst, out, 8);
                break;
            }
            case Convert::Dxt3a:
                // 16 4-bit alphas, row by row, low nibble first.
                for (uint32_t y = 0; y < 4; y++)
                    for (uint32_t x = 0; x < 4; x++)
                    {
                        uint32_t i = y * 4 + x;
                        dst[y * rowBytes + x] = Expand((src[i >> 1] >> ((i & 1) * 4)) & 15, 4);
                    }
                break;
            case Convert::Ctx1:
            {
                // Endpoints x2, then 2 bits per texel. Each endpoint is a
                // 16-bit value with R (the normal's x) in the high byte and
                // G in the low one, as Xenia found for Halo 3: reading them
                // the other way round swapped x and y of every CTX1 normal
                // map (marine faces lit as if creased the wrong way).
                // H3_CTX1_LOW_R=1: the old order (to compare).
                static const bool lowR = std::getenv("H3_CTX1_LOW_R") != nullptr;
                uint8_t r[4] = { src[lowR ? 0 : 1], src[lowR ? 2 : 3] }, g[4] = { src[lowR ? 1 : 0], src[lowR ? 3 : 2] };
                r[2] = uint8_t((2 * r[0] + r[1]) / 3), g[2] = uint8_t((2 * g[0] + g[1]) / 3);
                r[3] = uint8_t((r[0] + 2 * r[1]) / 3), g[3] = uint8_t((g[0] + 2 * g[1]) / 3);
                uint32_t indices = src[4] | (src[5] << 8) | (src[6] << 16) | (uint32_t(src[7]) << 24);
                for (uint32_t y = 0; y < 4; y++)
                    for (uint32_t x = 0; x < 4; x++)
                    {
                        uint32_t index = (indices >> (2 * (y * 4 + x))) & 3;
                        dst[y * rowBytes + x * 2] = r[index];
                        dst[y * rowBytes + x * 2 + 1] = g[index];
                    }
                break;
            }
            case Convert::Copy:
                break;
            }
        }

        // Conversions that decode whole 4x4 blocks (the host has no such format)
        // rather than texel by texel.
        bool IsBlockConversion(Convert convert) { return convert == Convert::Dxt3a || convert == Convert::Ctx1; }

        // Base level placement: blocks per row in memory, and where the level
        // starts (packed small textures share a 32x32 tile with their mips).
        void Layout(const FetchConstant& fetch, const Format& f, uint32_t& pitchBlocks, uint32_t& offsetX, uint32_t& offsetY)
        {
            pitchBlocks = std::max(fetch.pitch, fetch.width) / f.blockSize;
            if (fetch.tiled)
                pitchBlocks = AlignUp(pitchBlocks, kTileSize);
            offsetX = offsetY = 0;
            if (fetch.explicitOffset)
            {
                offsetX = fetch.offsetX;
                offsetY = fetch.offsetY;
                return;
            }
            uint32_t log2w = Log2Ceil(fetch.width), log2h = Log2Ceil(fetch.height);
            if (fetch.packedMips && std::min(log2w, log2h) <= kPackedMipMaxSizeLog2)
            {
                // Xenia's GetPackedTileOffset for the first packed level.
                if (log2w > log2h)
                    offsetY = kPackedMipMaxSize / f.blockSize;
                else
                    offsetX = kPackedMipMaxSize / f.blockSize;
            }
        }
    }

    // XGAddress2DTiledOffset: element index of block (x, y) in a tiled
    // surface pitch blocks wide (a multiple of 32).
    uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t pitch, uint32_t blockBytes)
    {
        uint32_t logBpp = (blockBytes >> 2) + ((blockBytes >> 1) >> (blockBytes >> 2));
        uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (logBpp + 7);
        uint32_t micro = ((x & 7) + ((y & 6) << 2)) << logBpp;
        uint32_t offset = macro + ((micro & ~15u) << 1) + (micro & 15) + ((y & 8) << (3 + logBpp)) + ((y & 1) << 4);
        return (((offset & ~511u) << 3) + ((offset & 448) << 2) + (offset & 63) + ((y & 16) << 7) +
                   (((((y & 8) >> 2) + (x >> 3)) & 3) << 6)) >>
            logBpp;
    }

    namespace
    {
        // 3D textures tile in 32x16x4-block macro tiles of 32x32x4-aligned
        // storage.
        constexpr uint32_t kTileDepth = 4;
        constexpr uint32_t kMacroTileHeight3D = 16;

        // Byte offset of block (x, y, z) in a tiled 3D texture whose
        // storage is pitch x height blocks per slice (multiples of 32), with
        // 2^log2Bytes bytes per block (Xenia's texture_address::Tiled3D).
        uint64_t TiledOffset3D(uint32_t x, uint32_t y, uint32_t z, uint32_t pitch, uint32_t height, uint32_t log2Bytes)
        {
            uint64_t outer = ((uint64_t(z / kTileDepth) * (height / kMacroTileHeight3D) + y / kMacroTileHeight3D) * (pitch / kTileSize) +
                                 x / kTileSize)
                << 7;
            uint64_t inner = ((z & 3) << 5) | (((y >> 1) & 3) << 3) | (x & 7);
            uint64_t bytes = (outer | inner) << log2Bytes;
            uint64_t bank = ((y >> 3) ^ (z >> 2)) & 1;
            uint64_t pipe = ((x >> 3) & 3) ^ (bank << 1);
            // TiledCombine: interleave the bank, pipe and y's low bit into
            // the address.
            return ((y & 1) << 4) | (pipe << 6) | (bank << 11) | (bytes & 15) | (((bytes >> 4) & 1) << 5) | (((bytes >> 5) & 7) << 8) |
                ((bytes >> 8) << 12);
        }
    }

    // Fetch constant layout (Xenia's xe_gpu_texture_fetch_t):
    //   word 0: type : 2, signs : 8 @2, clamp x/y/z : 3 each @10, pitch/32 : 9 @22, tiled @31
    //   word 1: format : 6, endian : 2 @6, stacked @10, base address (4 KB units) @12
    //   word 2: size (layout depends on the dimension; see below)
    //   word 3: swizzle : 12 @1, exp adjust : 6 @13, filters @19..27
    //   word 4: mip min/max level : 4 each @2/@6
    //   word 5: dimension : 2 @9, packed mips @11, mip address (4 KB units) @12
    FetchConstant ParseFetchConstant(const uint32_t words[6])
    {
        FetchConstant fetch;
        // Where each value is in the six numbers is given by the graphics chip
        fetch.valid = (words[0] & 3) == 2;
        fetch.signs = (words[0] >> 2) & 0xFF;
        fetch.clampX = (words[0] >> 10) & 7;
        fetch.clampY = (words[0] >> 13) & 7;
        fetch.clampZ = (words[0] >> 16) & 7;
        fetch.pitch = ((words[0] >> 22) & 0x1FF) << 5;
        fetch.tiled = (words[0] >> 31) & 1;
        fetch.format = words[1] & 0x3F;
        fetch.endian = (words[1] >> 6) & 3;
        fetch.address = words[1] & 0xFFFFF000;
        fetch.stacked = (words[1] >> 10) & 1;
        fetch.borderColor = words[5] & 3;
        fetch.dimension = (words[5] >> 9) & 3;
        fetch.packedMips = (words[5] >> 11) & 1;
        fetch.mipAddress = words[5] & 0xFFFFF000;
        fetch.volumeLinear = words[4] & 1;  // vol_mag_filter
        fetch.mipMin = (words[4] >> 2) & 0xF;
        fetch.mipMax = (words[4] >> 6) & 0xF;
        fetch.lodBias = int32_t(words[4] << 10) >> 22;
        // The size is stored differently, depending on whether it is a line, a flat picture, a volume
        // or a cube
        switch (fetch.dimension)
        {
        case 0:
            fetch.width = (words[2] & 0xFFFFFF) + 1;
            fetch.height = 1;
            break;
        case 2:
            fetch.width = (words[2] & 0x7FF) + 1;
            fetch.height = ((words[2] >> 11) & 0x7FF) + 1;
            fetch.depth = ((words[2] >> 22) & 0x3FF) + 1;
            break;
        default:
            fetch.width = (words[2] & 0x1FFF) + 1;
            fetch.height = ((words[2] >> 13) & 0x1FFF) + 1;
            if (fetch.dimension == 1 && fetch.stacked)
                fetch.depth = ((words[2] >> 26) & 0x3F) + 1;
            break;
        }
        // Which color goes where, and how smoothly to read it
        fetch.swizzle = (words[3] >> 1) & 0xFFF;
        fetch.expAdjust = int32_t(words[3] << 13) >> 26;
        fetch.magFilter = (words[3] >> 19) & 3;
        fetch.minFilter = (words[3] >> 21) & 3;
        fetch.mipFilter = (words[3] >> 23) & 3;
        fetch.anisoFilter = (words[3] >> 25) & 7;
        return fetch;
    }

    // How many guest bytes the base level occupies (tiled and padded as the
    // console lays it out): what to hash to see if the texture changed.
    uint32_t GuestSize(const FetchConstant& fetch)
    {
        Format f = FormatFor(fetch.format);
        if (!f.blockBytes)
            return 0;
        if (fetch.dimension == kDimension3DValue)
        {
            // Slices of 32-block-aligned rows, depth aligned to 4 (tiled or
            // not; Xenia's GetGuestTextureLayout for the base level).
            uint32_t pitchBlocks = AlignUp(AlignUp(fetch.pitch, f.blockSize) / f.blockSize, kTileSize);
            uint32_t rowBytes = pitchBlocks * f.blockBytes;
            if (!fetch.tiled)
                rowBytes = AlignUp(rowBytes, kLinearRowAlignment);
            uint32_t rows = AlignUp((fetch.height + f.blockSize - 1) / f.blockSize, kTileSize);
            return AlignUp(rowBytes * rows * AlignUp(fetch.depth, kTileDepth), kLevelAlignment);
        }
        // A flat one: count the rows, whole tiles only
        uint32_t pitchBlocks, offsetX, offsetY;
        Layout(fetch, f, pitchBlocks, offsetX, offsetY);
        uint32_t rows = (fetch.height + f.blockSize - 1) / f.blockSize + offsetY;
        if (fetch.tiled)
            rows = AlignUp(rows, kTileSize);
        uint32_t rowBytes = pitchBlocks * f.blockBytes;
        if (!fetch.tiled)
            rowBytes = AlignUp(rowBytes, kLinearRowAlignment);
        return rows * rowBytes;
    }

    // Untiles one level (or one 3D slice) into linear host order, swapping
    // bytes per the fetch constant's endian mode and converting formats the
    // host can't sample directly.
    bool Decode(const FetchConstant& fetch, const uint8_t* guest, Decoded& out, uint32_t slice)
    {
        Format f = FormatFor(fetch.format);
        if (!f.blockBytes || fetch.width == 0 || fetch.height == 0)
            return false;
        uint32_t pitchBlocks, offsetX, offsetY;
        Layout(fetch, f, pitchBlocks, offsetX, offsetY);
        // 3D textures: one slice, from the 3D layout.
        bool volume = fetch.dimension == kDimension3DValue;
        uint32_t volumePitchBlocks = AlignUp(AlignUp(fetch.pitch, f.blockSize) / f.blockSize, kTileSize);
        uint32_t volumeRows = AlignUp((fetch.height + f.blockSize - 1) / f.blockSize, kTileSize);
        uint32_t log2BlockBytes = uint32_t(std::countr_zero(f.blockBytes));
        if (volume)
            offsetX = offsetY = 0;
        uint32_t blocksX = (fetch.width + f.blockSize - 1) / f.blockSize;
        uint32_t blocksY = (fetch.height + f.blockSize - 1) / f.blockSize;
        uint32_t linearRowBytes = AlignUp(pitchBlocks * f.blockBytes, kLinearRowAlignment);

        // Host layout: compressed formats stay in blocks (rows of blocks);
        // block conversions expand to texels.
        bool expand = IsBlockConversion(f.convert);
        // How large it becomes in the form for our graphics card
        uint32_t hostBlockBytes = HostBlockBytes(f);
        out.format = f.host;
        out.width = fetch.width;
        out.height = fetch.height;
        out.rowTexels = blocksX * f.blockSize;
        out.rows = blocksY * f.blockSize;
        uint32_t hostRowBytes = expand ? out.rowTexels * (hostBlockBytes / 16) : blocksX * hostBlockBytes;
        uint32_t hostBlockRows = expand ? 4 : 1;
        out.data.assign(size_t(hostRowBytes) * blocksY * hostBlockRows, 0);

        // Go through it block by block: find it, fetch it, turn its bytes around, and write it in the
        // new form
        uint8_t block[16];
        for (uint32_t y = 0; y < blocksY; y++)
        {
            for (uint32_t x = 0; x < blocksX; x++)
            {
                uint32_t gx = x + offsetX, gy = y + offsetY;
                // On the console the blocks aren't in simple rows but mixed ("tiled"), so that
                // neighbors are close together in memory
                size_t source;
                if (volume)
                {
                    uint32_t volumeRowBytes = AlignUp(volumePitchBlocks * f.blockBytes, kLinearRowAlignment);
                    source = fetch.tiled ? size_t(TiledOffset3D(gx, gy, slice, volumePitchBlocks, volumeRows, log2BlockBytes))
                                         : size_t(slice) * volumeRowBytes * volumeRows + size_t(gy) * volumeRowBytes + size_t(gx) * f.blockBytes;
                }
                else
                    source = fetch.tiled ? size_t(TiledOffset(gx, gy, pitchBlocks, f.blockBytes)) * f.blockBytes
                                         : size_t(gy) * linearRowBytes + size_t(gx) * f.blockBytes;
                memcpy(block, guest + source, f.blockBytes);
                Swap(block, f.blockBytes, fetch.endian);
                uint8_t* dst = out.data.data() + size_t(y) * hostRowBytes * hostBlockRows;
                if (expand)
                    ConvertBlock(f.convert, block, dst + x * 4 * (hostBlockBytes / 16), hostRowBytes);
                else if (f.convert == Convert::Copy)
                    memcpy(dst + size_t(x) * hostBlockBytes, block, hostBlockBytes);
                else
                    ConvertBlock(f.convert, block, dst + size_t(x) * hostBlockBytes, 0);
            }
        }
        return true;
    }

    // Builds a fetch constant per mip level from the mip chain's address
    // (small levels are packed together into one tile: Xenia's packed mip
    // layout, handled where levels are located above).
    std::vector<FetchConstant> MipLevels(const FetchConstant& fetch)
    {
        std::vector<FetchConstant> levels;
        Format f = FormatFor(fetch.format);
        // 2D textures, stacked textures (2D arrays) and cube maps.
        constexpr uint32_t kDimension2D = 1, kDimensionCube = 3;
        constexpr uint32_t kCubeFaces = 6;
        bool cube = fetch.dimension == kDimensionCube;
        bool stacked = fetch.dimension == kDimension2D && fetch.stacked;
        if (!f.blockBytes || !(fetch.dimension == kDimension2D || cube) || fetch.mipAddress == 0 || fetch.mipMax == 0)
            return levels;
        // Each level holds all of its faces (or layers), one level stride
        // apart, before the next level starts (Xenia's GetGuestTextureLayout).
        uint32_t slices = cube ? kCubeFaces : stacked ? fetch.depth : 1;
        bool layered = slices > 1;
        uint32_t log2w = Log2Ceil(fetch.width), log2h = Log2Ceil(fetch.height);
        uint32_t maxLevel = std::min(fetch.mipMax, std::max(log2w, log2h));
        // Levels from packedLevel on share one tile (Xenia's
        // GetPackedMipLevel / GetPackedMipOffset).
        uint32_t log2Min = std::min(log2w, log2h);
        uint32_t packedLevel = fetch.packedMips ? (log2Min > kPackedMipMaxSizeLog2 ? log2Min - kPackedMipMaxSizeLog2 : 0) : ~0u;
        auto alignUp = [](uint32_t value, uint32_t alignment) { return (value + alignment - 1) / alignment * alignment; };
        // Level l's storage: power-of-two dimensions, 32x32-block aligned,
        // linear rows 256-byte aligned, each level 4 KB aligned.
        // How wide a level is in memory, and how many bytes it has. Each one is half as wide and high
        // as the one before
        auto stridePitch = [&](uint32_t level) { return std::max(1u, (1u << log2w) >> level); };
        auto strideBytes = [&](uint32_t level) {
            uint32_t pitchBlocks = alignUp(alignUp(stridePitch(level), f.blockSize) / f.blockSize, kTileSize);
            uint32_t rowBytes = pitchBlocks * f.blockBytes;
            if (!fetch.tiled)
                rowBytes = alignUp(rowBytes, kLinearRowAlignment);
            uint32_t rows = alignUp(alignUp(std::max(1u, (1u << log2h) >> level), f.blockSize) / f.blockSize, kTileSize);
            return alignUp(rowBytes * rows, kLevelAlignment);
        };
        // One level after the other
        uint32_t address = fetch.mipAddress;
        for (uint32_t level = 1; level <= maxLevel; level++)
        {
            FetchConstant mip = fetch;
            mip.packedMips = false;
            mip.mipMin = mip.mipMax = 0;
            mip.width = std::max(1u, fetch.width >> level);
            mip.height = std::max(1u, fetch.height >> level);
            if (level >= packedLevel)
            {
                // The packed tail lives at the packed level's address with
                // that level's pitch; each level at its own block offset.
                // The smallest levels share one place. First find that...
                uint32_t tailAddress = fetch.mipAddress;
                for (uint32_t l = 1; l < std::max(packedLevel, 1u); l++)
                    tailAddress += strideBytes(l) * slices;
                mip.address = tailAddress;
                if (layered)
                    mip.sliceStride = strideBytes(std::max(packedLevel, 1u));
                mip.pitch = stridePitch(std::max(packedLevel, 1u));
                // ...and then where in it this level is
                uint32_t baseLevel = log2Min > kPackedMipMaxSizeLog2 ? log2Min - kPackedMipMaxSizeLog2 : 0;
                uint32_t packedMip = level - baseLevel;
                uint32_t x = 0, y = 0;
                if (packedMip < 3)
                {
                    if (log2w > log2h)
                        y = 16 >> packedMip;
                    else
                        x = 16 >> packedMip;
                }
                else if (log2w > log2h)
                    x = (1u << (log2w - baseLevel)) >> (packedMip - 2);
                else
                    y = (1u << (log2h - baseLevel)) >> (packedMip - 2);
                mip.explicitOffset = true;
                mip.offsetX = x / f.blockSize;
                mip.offsetY = y / f.blockSize;
                // Tail levels need the tile's full 32-texel pitch.
                mip.pitch = std::max(mip.pitch, 32u);
            }
            else
            {
                mip.address = address;
                mip.pitch = stridePitch(level);
                if (layered)
                    mip.sliceStride = strideBytes(level);
                address += strideBytes(level) * slices;
            }
            levels.push_back(mip);
        }
        return levels;
    }

    // When the sampler's mipMin excludes the base level (still streaming),
    // the largest level it can use, made into a base level of its own.
    FetchConstant LargestUsableLevel(const FetchConstant& fetch)
    {
        constexpr uint32_t kDimension2D = 1, kDimensionCube = 3;
        bool cube = fetch.dimension == kDimensionCube;
        if (fetch.mipMin == 0 || fetch.mipAddress == 0 || (fetch.dimension != kDimension2D && !cube))
            return fetch;
        if (fetch.stacked || cube)
        {
            // Levels hold all layers or faces (MipLevels' layout); the base
            // level may not be resident (its address is then the mip
            // address). Packed tail levels share a tile: stay above them.
            // Cube maps used to skip this and decode the base level from
            // the mip address, the tail as six garbage faces (Sierra's
            // 64x64 cube at 079FE000, mips 1-6, in reflections).
            std::vector<FetchConstant> levels = MipLevels(fetch);
            for (uint32_t level = fetch.mipMin; level >= 1; level--)
                if (level - 1 < levels.size() && !levels[level - 1].explicitOffset)
                {
                    FetchConstant result = levels[level - 1];
                    result.mipAddress = 0;
                    result.mipMax = 0;
                    return result;
                }
            return fetch;
        }
        // Levels 1 on start at the mip address, each with power-of-two
        // dimensions and 4 KB aligned. Levels of 16 texels or less share a
        // packed tile; stop above those.
        auto levelSize = [&](uint32_t size, uint32_t level) { return std::max(1u, (1u << Log2Ceil(size)) >> level); };
        uint32_t level = fetch.mipMin;
        while (level > 1 && fetch.packedMips && std::min(levelSize(fetch.width, level), levelSize(fetch.height, level)) <= 16)
            level--;
        if (fetch.packedMips && std::min(levelSize(fetch.width, level), levelSize(fetch.height, level)) <= 16)
        {
            // Even level 1 is in the packed tail (a thin texture, e.g.
            // Floodgate's 512x32 sky cloud strip): decode it from its place
            // in the tail, without smaller levels. The base address is the
            // mip address here, so decoding the base level read the tail as
            // a 512x32 image (blocks of garbage colors in the sky).
            std::vector<FetchConstant> levels = MipLevels(fetch);
            if (levels.empty())
                return fetch;
            FetchConstant result = levels[0];
            result.mipAddress = 0;
            result.mipMax = 0;
            return result;
        }

        FetchConstant result = fetch;
        result.packedMips = false;
        result.mipMin = 0;
        result.address = fetch.mipAddress;
        // A level's storage has power-of-two dimensions (the pitch and the
        // stride to the next level), but its image is the real size: a
        // 384x384 texture's level 1 is 192x192 in a 256x256 slot. Sized to
        // the slot, the host texture's 0-1 coordinates spanned the black
        // padding, and tiled terrain showed it as a dark grid (The
        // Covenant's opening: the island and the mountains).
        for (uint32_t l = 1; l <= level; l++)
        {
            FetchConstant slot = result;
            slot.width = slot.pitch = levelSize(fetch.width, l);
            slot.height = levelSize(fetch.height, l);
            result.pitch = slot.pitch;
            result.width = std::max(1u, fetch.width >> l);
            result.height = std::max(1u, fetch.height >> l);
            if (l < level)
                result.address += AlignUp(GuestSize(slot), kLevelAlignment);
        }
        return result;
    }

    // The swizzle the shader applies after sampling (one- and two-component
    // formats replicate their channels as the console does).
    uint32_t HostSwizzle(const FetchConstant& fetch)
    {
        uint32_t last;  // the host texture's last component
        switch (fetch.format)
        {
        case 2: case 8: case 9:     // k_8, k_8_A, k_8_B
        case 24: case 27: case 30:  // k_16, k_16_EXPAND, k_16_FLOAT
        case 36:                    // k_32_FLOAT
        case 58: case 59:           // k_DXT3A, k_DXT5A
            last = 0;
            break;
        case 10:                    // k_8_8
        case 25: case 28: case 31:  // k_16_16, k_16_16_EXPAND, k_16_16_FLOAT
        case 37:                    // k_32_32_FLOAT
        case 49: case 60:           // k_DXN, k_CTX1
            last = 1;
            break;
        default:
            return fetch.swizzle;
        }
        uint32_t swizzle = fetch.swizzle;
        for (uint32_t i = 0; i < 4; i++)
        {
            uint32_t component = (swizzle >> (3 * i)) & 7;
            if (component < 4 && component > last)
                swizzle = (swizzle & ~(7u << (3 * i))) | (last << (3 * i));
        }
        return swizzle;
    }

    // Which sign handling the shader needs for this format.
    uint32_t SignPrecision(const FetchConstant& fetch)
    {
        switch (fetch.format)
        {
        case 27: case 28: case 29:  // k_16_EXPAND, k_16_16_EXPAND, k_16_16_16_16_EXPAND
        case 30: case 31: case 32:  // k_16_FLOAT, k_16_16_FLOAT, k_16_16_16_16_FLOAT
        case 36: case 37: case 38:  // k_32_FLOAT, k_32_32_FLOAT, k_32_32_32_32_FLOAT
        case 57:                    // k_32_32_32_FLOAT
            return 0;
        case 24: case 25: case 26:  // k_16, k_16_16, k_16_16_16_16
            return 2;
        default:
            return 1;
        }
    }
}
