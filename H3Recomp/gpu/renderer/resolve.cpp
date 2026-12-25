// In short: The console draws into a small, very fast memory, and then copies the result to the
// ordinary one. This does that copying.
//
// Resolves: Xenos copies a rectangle of an EDRAM render target out to main
// memory, where the game then uses it as a texture (or the swap presents
// it). Here the destination memory is stood in for by a host texture
// (ResolvedTexture) and the copy happens on the GPU; texture fetches from
// that memory sample the host texture instead of decoding memory.
//
// Small resolves are also copied back into guest memory, because the CPU
// reads some of them (Halo's auto exposure reads back the scene luminance).
//
// With a render scale above 1 the render targets, and so the resolved
// textures, are larger than the guest's: resolved textures keep their guest
// layout (pitch, height, offsets in guest texels) and every host position
// is that times g_renderScale. Write-backs are scaled down first.

#include "gpu/renderer/internal.h"
#include "gpu/frame_capture.h"

#include "config/env.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace h3::gpu::renderer::internal
{
    namespace
    {
        // D3D lays resolve destinations out in 32x32-texel macro tiles, and
        // destination pitches and heights are multiples of the tile size.
        constexpr uint32_t kMacroTileSize = 32;
        // Resolve rectangles cover whole 8x8-pixel blocks.
        constexpr int32_t kResolveAlignment = 8;
        // Resolves of at most this many pixels are written back to guest
        // memory for the CPU (exposure readbacks are tiny; big resolves are
        // textures only the GPU reads).
        constexpr uint32_t kMaxWriteBackPixels = 64 * 64;
        // D3D puts the resolve rectangle's three corners (x, y) in vertex
        // fetch constant 0 (Xenia's GetResolveInfo).
        constexpr uint32_t kResolveRectangleFetch = 0;
        constexpr uint32_t kResolveRectangleDwords = 6;

        // RB_COPY_CONTROL source select: 0-3 color targets, 4 depth.
        constexpr uint32_t kCopySourceDepth = 4;

        std::vector<ResolvedTexture> g_resolved;

        // Texel position of an address inside a resolved texture: D3D
        // advances the base in 32x32 macro tiles.
        void ResolvedOffset(const ResolvedTexture& texture, uint32_t address, uint32_t& x, uint32_t& y)
        {
            uint32_t delta = GuestToPhysical(address) - texture.base;
            uint32_t macroTileBytes = kMacroTileSize * kMacroTileSize * texture.bpp;
            uint32_t macroRowBytes = texture.pitch * kMacroTileSize * texture.bpp;
            // A zero pitch (or bpp) would divide by zero: treat the address
            // as the texture's origin (this crashed the game, SIGFPE).
            if (!macroRowBytes || !macroTileBytes)
            {
                x = y = 0;
                return;
            }
            y = (delta / macroRowBytes) * kMacroTileSize;
            x = ((delta % macroRowBytes) / macroTileBytes) * kMacroTileSize;
        }

        // Components of a host texture format (resolve destinations).
        uint32_t HostChannels(SDL_GPUTextureFormat format)
        {
            switch (format)
            {
            case SDL_GPU_TEXTUREFORMAT_R32_FLOAT:
            case SDL_GPU_TEXTUREFORMAT_R16_FLOAT:
            case SDL_GPU_TEXTUREFORMAT_R8_UNORM:
                return 1;
            case SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT:
            case SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT:
            case SDL_GPU_TEXTUREFORMAT_R8G8_UNORM:
                return 2;
            case SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT:
                return 3;
            default:
                return 4;
            }
        }

        // Bytes per texel and host format of a resolve destination texture
        // format (xenos::TextureFormat). False if unsupported.
        bool ResolveFormat(uint32_t textureFormat, uint32_t& bpp, SDL_GPUTextureFormat& format)
        {
            switch (textureFormat)
            {
            case 6:   // k_8_8_8_8
            case 14:  // k_8_8_8_8_A
            case 62:  // k_8_8_8_8_GAMMA_EDRAM
                bpp = 4, format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
                return true;
            case 7:   // k_2_10_10_10
                bpp = 4, format = SDL_GPU_TEXTUREFORMAT_R10G10B10A2_UNORM;
                return true;
            case 16:  // k_10_11_11
            case 17:  // k_11_11_10
                bpp = 4, format = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;
                return true;
            case 25:  // k_16_16
            case 31:  // k_16_16_FLOAT
                bpp = 4, format = SDL_GPU_TEXTUREFORMAT_R16G16_FLOAT;
                return true;
            case 26:  // k_16_16_16_16
            case 32:  // k_16_16_16_16_FLOAT
            case 63:  // k_2_10_10_10_FLOAT_EDRAM
                bpp = 8, format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
                return true;
            case 22:  // k_24_8 (depth resolves)
            case 23:  // k_24_8_FLOAT
            case 36:  // k_32_FLOAT
                bpp = 4, format = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;
                return true;
            case 37:  // k_32_32_FLOAT
                bpp = 8, format = SDL_GPU_TEXTUREFORMAT_R32G32_FLOAT;
                return true;
            case 4:   // k_5_6_5
            case 24:  // k_16
            case 30:  // k_16_FLOAT
                bpp = 2, format = SDL_GPU_TEXTUREFORMAT_R16_FLOAT;
                return true;
            case 2:   // k_8
                bpp = 1, format = SDL_GPU_TEXTUREFORMAT_R8_UNORM;
                return true;
            case 10:  // k_8_8
                // The sniper rifle's scope screen: its depth-edge image
                // (288x160 at 1FC10000, from a 16_16_FLOAT target) is
                // resolved to 8_8. Unsupported, the resolve was skipped and
                // the screen showed only its scanlines.
                bpp = 2, format = SDL_GPU_TEXTUREFORMAT_R8G8_UNORM;
                return true;
            default:
                return false;
            }
        }

        // --- Write-backs -------------------------------------------------

        // A resolve being copied back to guest memory for the CPU. The
        // download completes asynchronously: waiting for it would drain the
        // GPU several times a frame and serialize command processing with
        // GPU execution. The CPU sees the data a frame or so late, which
        // exposure adaption doesn't mind. H3_SYNC_WRITEBACK=1 waits instead
        // (debugging).
        struct PendingWriteBack
        {
            SDL_GPUFence* fence = nullptr;
            SDL_GPUTransferBuffer* download = nullptr;
            uint32_t base = 0, pitch = 0, size = 0, bpp = 0;  // the resolved texture's memory
            uint32_t x0 = 0, y0 = 0, w = 0, h = 0, endian = 0;  // the rectangle, RB_COPY_DEST_INFO endian
        };
        std::vector<PendingWriteBack> g_pendingWriteBacks;  // oldest first

        // Download buffers for write-backs, reused (creating one per
        // write-back cost a driver call each time). All the same size: the
        // largest write-back, kMaxWriteBackPixels at 8 bytes per pixel.
        constexpr uint32_t kMaxWriteBackBpp = 8;
        constexpr uint32_t kDownloadBufferSize = kMaxWriteBackPixels * kMaxWriteBackBpp;
        std::vector<SDL_GPUTransferBuffer*> g_freeDownloads;

        // A download buffer for a write-back, from the free list or new.
        SDL_GPUTransferBuffer* AcquireDownload()
        {
            if (!g_freeDownloads.empty())
            {
                SDL_GPUTransferBuffer* buffer = g_freeDownloads.back();
                g_freeDownloads.pop_back();
                return buffer;
            }
            SDL_GPUTransferBufferCreateInfo info{ SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, kDownloadBufferSize, 0 };
            return SDL_CreateGPUTransferBuffer(g_device, &info);
        }

        // Byte-swaps one element in place for an RB_COPY_DEST_INFO endian
        // mode: 1 8in16, 2 8in32, 3 16in32, 4 8in64.
        void SwapElement(uint8_t* element, uint32_t bpp, uint32_t endian)
        {
            switch (endian)
            {
            // Swap the two bytes of each pair
            case 1:
                for (uint32_t i = 0; i + 1 < bpp; i += 2)
                    std::swap(element[i], element[i + 1]);
                break;
            case 2:
            // Turn around four bytes
            case 3:
                for (uint32_t i = 0; i + 3 < bpp; i += 4)
                {
                    uint32_t value;
                    memcpy(&value, element + i, 4);
                    value = SwapEndian32(value, endian);
                    memcpy(element + i, &value, 4);
                }
                break;
            // Turn around eight bytes
            case 4:
                for (uint32_t i = 0; i + 7 < bpp; i += 8)
                {
                    uint64_t value;
                    memcpy(&value, element + i, 8);
                    value = __builtin_bswap64(value);
                    memcpy(element + i, &value, 8);
                }
                break;
            default:
                break;
            }
        }

        // Tiles and byte-swaps the downloaded pixels into guest memory, as
        // the console stores them.
        void CompleteWriteBack(const PendingWriteBack& pending)
        {
            uint32_t bpp = pending.bpp, w = pending.w, h = pending.h;
            const uint8_t* pixels = static_cast<const uint8_t*>(SDL_MapGPUTransferBuffer(g_device, pending.download, false));
            uint8_t* guest = GuestPtr<uint8_t>(PhysicalToGuest(pending.base));
            uint8_t element[16];
            // Dot by dot: turn the bytes around, and put it where the console would have it
            for (uint32_t y = 0; y < h; y++)
            {
                for (uint32_t x = 0; x < w; x++)
                {
                    memcpy(element, pixels + (size_t(y) * w + x) * bpp, bpp);
                    SwapElement(element, bpp, pending.endian);
                    size_t offset = size_t(texture::TiledOffset(pending.x0 + x, pending.y0 + y, pending.pitch, bpp)) * bpp;
                    if (offset + bpp <= pending.size)
                        memcpy(guest + offset, element, bpp);
                }
            }
            // The room can be used again
            SDL_UnmapGPUTransferBuffer(g_device, pending.download);
            g_freeDownloads.push_back(pending.download);
            SDL_ReleaseGPUFence(g_device, pending.fence);
        }

        // Guest-sized textures that scaled write-backs are averaged into,
        // kept for reuse: (format, width, height) -> texture.
        std::unordered_map<uint64_t, SDL_GPUTexture*> g_writeBackScratch;

        // A width x height scratch texture of a format for WriteBackResolve.
        SDL_GPUTexture* WriteBackScratch(SDL_GPUTextureFormat format, uint32_t width, uint32_t height)
        {
            SDL_GPUTexture*& texture = g_writeBackScratch[(uint64_t(format) << 32) | (uint64_t(width) << 16) | height];
            if (!texture)
            {
                SDL_GPUTextureCreateInfo info{};
                info.type = SDL_GPU_TEXTURETYPE_2D;
                info.format = format;
                info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                info.width = width;
                info.height = height;
                info.layer_count_or_depth = 1;
                info.num_levels = 1;
                texture = SDL_CreateGPUTexture(g_device, &info);
            }
            return texture;
        }

        // Starts copying a rectangle (guest texels) of a resolved texture
        // back to guest memory. Submits the command buffer to get a fence.
        void WriteBackResolve(const ResolvedTexture& texture, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h, uint32_t endian)
        {
            if (texture.hostFormat == SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT)  // not the guest's 10_11_11 layout
                return;
            FenceMemExports();  // this submits g_commands
            // At a render scale, average each guest texel's block of host
            // texels into a guest-sized texture first, and download that.
            SDL_GPUTexture* source = texture.texture;
            uint32_t sourceX = x0, sourceY = y0;
            if (g_renderScale > 1)
            {
                source = WriteBackScratch(texture.hostFormat, w, h);
                if (!source)
                    return;
                int32_t scale = int32_t(g_renderScale);
                ConvertCopy(texture.texture, source, texture.hostFormat, w, h, int32_t(x0) * scale, int32_t(y0) * scale, 0, 0, w, h,
                    CopyMode::Value, false, 1.0f, scale, scale);
                sourceX = sourceY = 0;
            }
            // Fetch it from the graphics card. That takes a while, so don't wait for it
            uint32_t bpp = texture.bpp;
            if (w * h * bpp > kDownloadBufferSize)
                return;
            SDL_GPUTransferBuffer* download = AcquireDownload();
            if (!download)
                return;
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(Commands());
            SDL_GPUTextureRegion region{};
            region.texture = source;
            region.x = sourceX;
            region.y = sourceY;
            region.w = w;
            region.h = h;
            region.d = 1;
            SDL_GPUTextureTransferInfo destination{ download, 0, w, h };
            SDL_DownloadFromGPUTexture(copy, &region, &destination);
            SDL_EndGPUCopyPass(copy);
            g_submits++;
            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(g_commands);
            g_commands = nullptr;
            if (!fence)
            {
                g_freeDownloads.push_back(download);
                return;
            }
            // Note what has to be done when it has arrived
            g_pendingWriteBacks.push_back({ fence, download, texture.base, texture.pitch, texture.size, bpp, x0, y0, w, h, endian });
            static const bool sync = EnvFlag("H3_SYNC_WRITEBACK");
            PollWriteBacks(sync);
        }

        // --- Views of resolved textures ---------------------------------

        // A texture inside a resolved texture at another size or position
        // (memory reused for smaller surfaces, or a later macro tile): copied
        // out at exactly the size the fetch constant asks for, so UVs and
        // clamping work. Re-copied when the resolved texture changes.
        struct SubTexture
        {
            SDL_GPUTexture* texture = nullptr;
            SDL_GPUTexture* source = nullptr;  // resolved texture it was copied from
            uint32_t generation = ~0u;         // source's generation at the copy
            uint32_t usedFrame = 0;            // last frame it was sampled
            uint64_t bytes = 0;                // video memory (for logs)
        };
        std::unordered_map<uint64_t, SubTexture> g_subTextures;  // (address, size, format) -> copy
        // Views unused this many frames are freed (about ten seconds at
        // 30 fps), so views of memory the game stopped reusing don't pile up
        // in video memory; ones used within kMinViewIdleFrames never are (a
        // command buffer may still reference them).
        constexpr uint32_t kMaxViewIdleFrames = 300;
        constexpr uint32_t kMinViewIdleFrames = 4;

        // Reads the resolve rectangle from vertex fetch constant 0 into
        // pixel bounds [x0, x1) x [y0, y1) (before the window offset).
        bool ResolveRectangle(int32_t& x0, int32_t& y0, int32_t& x1, int32_t& y1)
        {
            VertexFetch fetch = ReadVertexFetch(kResolveRectangleFetch);
            if (!fetch.valid || fetch.dwords != kResolveRectangleDwords)
                return false;
            float xs[3], ys[3];
            for (uint32_t i = 0; i < 3; i++)
            {
                xs[i] = VertexFloat(fetch, i * 2);
                ys[i] = VertexFloat(fetch, i * 2 + 1);
            }
            // Corners sit on pixel edges (-0.5 offsets).
            x0 = int32_t(std::floor(std::min({ xs[0], xs[1], xs[2] }) + 0.5f));
            y0 = int32_t(std::floor(std::min({ ys[0], ys[1], ys[2] }) + 0.5f));
            x1 = int32_t(std::floor(std::max({ xs[0], xs[1], xs[2] }) + 0.5f));
            y1 = int32_t(std::floor(std::max({ ys[0], ys[1], ys[2] }) + 0.5f));
            return true;
        }

        // The resolved texture for a destination, created (or recreated at a
        // new size/format) as needed. Null on failure. rebased: the resolve
        // was moved to a texture further on (Resolve), whose own pitch
        // stands.
        ResolvedTexture* DestinationTexture(uint32_t destBase, uint32_t destPitchReg, uint32_t destFormat, uint32_t bpp,
            SDL_GPUTextureFormat hostFormat, uint32_t minHeight, bool rebased)
        {
            ResolvedTexture* texture = FindResolved(destBase);
            // Color formats of one size share a texture (the copy converts);
            // depth's float texture is kept apart from color, and so are
            // formats with fewer channels: Halo's water ripples resolve a
            // 16_16_FLOAT height map to 0x04443000, turn it into 8_8_8_8
            // normals and resolve those to the same address; written into
            // the two-channel R16G16 texture they lost blue and alpha and
            // the water drew as foam.
            bool depthMismatch = texture && (hostFormat == SDL_GPU_TEXTUREFORMAT_R32_FLOAT) !=
                (texture->hostFormat == SDL_GPU_TEXTUREFORMAT_R32_FLOAT);
            // PERF: the ripple ping-pong recreates the 800x800 texture twice
            // a frame; a texture per channel layout would avoid that.
            bool channelMismatch = texture && HostChannels(hostFormat) != HostChannels(texture->hostFormat);
            // A resolve inside another texture at a pitch of its own is a
            // surface of its own, not part of that texture: split screen
            // resolves the players' 864x320 views to 04830000 and 049F2000,
            // inside the 1152x640 texture an earlier full-screen frame left
            // at 04830000. Taken for a corner of it, the second view was
            // clipped to 576x256 and drew shrunken. It gets a texture at
            // its own base (FindResolved prefers an exact base), and the
            // old one stays for whatever else lies in its range. (Strips
            // resolved inside a texture at its pitch, 1152x160 at 048E4000
            // in 04830000 every frame, are parts of it.)
            uint32_t destPitch = AlignUp(destPitchReg & 0x3FFF, kMacroTileSize);
            if (texture && !rebased && destPitch && texture->base != GuestToPhysical(destBase) && texture->pitch != destPitch)
                texture = nullptr;
            if (texture && texture->bpp == bpp && !depthMismatch && !channelMismatch)
                return texture;

            // No pitch: nothing to lay out (and no size to give the texture).
            if (!(destPitchReg & 0x3FFF))
                return nullptr;
            // A new one, as large as the game says, but in whole tiles of 32 dots
            ResolvedTexture created;
            created.base = destBase;
            created.pitch = AlignUp(destPitchReg & 0x3FFF, kMacroTileSize);
            created.height = AlignUp((destPitchReg >> 16) & 0x3FFF, kMacroTileSize);
            created.height = std::max(created.height, AlignUp(minHeight, kMacroTileSize));
            created.bpp = bpp;
            created.size = created.pitch * created.height * bpp;
            created.xenosFormat = destFormat;
            created.hostFormat = hostFormat;
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = hostFormat;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width = created.HostWidth();
            info.height = created.HostHeight();
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            created.texture = SDL_CreateGPUTexture(g_device, &info);
            if (!created.texture)
            {
                LogOnce(std::string("resolve texture creation failed: ") + SDL_GetError());
                return nullptr;
            }
            // New video memory can hold anything, and a resolve often fills only a part of the texture
            ClearTexture(created.texture, false);
            if (texture)
            {
                // Same memory reinterpreted at another size: replace it.
                // Pending draws may still sample the old texture: record them
                // first (releasing it under them crashed in Flush).
                Flush();
                SDL_ReleaseGPUTexture(g_device, texture->texture);
                *texture = created;
                return texture;
            }
            g_resolved.push_back(created);
            return &g_resolved.back();
        }

        // H3_DUMP_RESOLVE=<n>|all (with H3_DUMP_FRAME): save the destination
        // of that frame's n-th resolve (1-based), or of all of them, right
        // after it. H3_DUMP_SOURCE: also the source render target.
        void DumpResolve(const ResolvedTexture& texture, const RenderTarget& target, bool depthSource, uint32_t destBase,
            uint32_t w, uint32_t h)
        {
            static const uint32_t dumpFrame = EnvNumber("H3_DUMP_FRAME");
            static const uint32_t dumpResolve = EnvNumber("H3_DUMP_RESOLVE");
            static const bool dumpAll = EnvString("H3_DUMP_RESOLVE") && strcmp(EnvString("H3_DUMP_RESOLVE"), "all") == 0;
            // F9 captures (frame_capture.h) save every resolve of their frame.
            // Only if somebody wants this picture
            bool hotkey = capture::HotkeyFrame() != 0 && g_swaps + 1 == capture::HotkeyFrame();
            if (!hotkey && (!(dumpResolve || dumpAll) || g_swaps + 1 != dumpFrame || !(dumpAll || g_frameResolves == dumpResolve)))
                return;
            if (texture.bpp != 4 && texture.hostFormat != SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT)
                return;
            uint32_t frame = hotkey ? capture::HotkeyFrame() : dumpFrame;
            char path[96];
            if (dumpAll || hotkey)
                snprintf(path, sizeof(path), "resolve_%u_%02u_%08X_%ux%u.png", frame, g_frameResolves, destBase, w, h);
            else
                snprintf(path, sizeof(path), "resolve_%u_%u.png", frame, dumpResolve);
            std::string fullPath = hotkey ? capture::CapturePath(path) : std::string(path);
            DumpTexture(texture.texture, texture.pitch * g_renderScale, texture.height * g_renderScale, fullPath.c_str(), texture.hostFormat);
            static const bool dumpSource = EnvFlag("H3_DUMP_SOURCE");
            if (dumpSource && !depthSource &&
                (target.format == SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM || target.format == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT))
            {
                snprintf(path, sizeof(path), "source_%u_%02u.png", dumpFrame, g_frameResolves);
                DumpTexture(target.texture, kDumpTargetWidth * g_renderScale, kDumpTargetHeight * g_renderScale, path, target.format);
            }
        }
    }

    // The resolved texture (a render target copied out to memory, kept on
    // the GPU) that covers an address, so texture fetches of that memory use
    // it instead of decoding guest memory. Null if none.
    ResolvedTexture* FindResolved(uint32_t address)
    {
        // Addresses may come as physical (resolve registers) or through a
        // CPU view of physical memory (0xA/0xC/0xE..., the swap's fetch
        // constant); compare physical.
        // PERF: linear search over every resolved texture, several times
        // per draw (BindTextures); an interval map would scale better.
        // A texture starting at the address wins over one whose range
        // merely covers it (a surface resolved inside an older, larger one:
        // DestinationTexture).
        address = GuestToPhysical(address);
        ResolvedTexture* containing = nullptr;
        for (ResolvedTexture& texture : g_resolved)
        {
            if (address == texture.base)
                return &texture;
            if (!containing && address > texture.base && address < texture.base + texture.size)
                containing = &texture;
        }
        return containing;
    }

    // Something other than a resolve (memory export) wrote [begin, end): the
    // resolved textures there are stale, so fetches decode memory again.
    void InvalidateResolved(uint32_t begin, uint32_t end)
    {
        for (auto it = g_resolved.begin(); it != g_resolved.end();)
        {
            if (begin < it->base + it->size && end > it->base)
            {
                Flush();  // pending draws may still sample it
                // Views copied out of it go too (their source is gone).
                // Those also have to be thrown away
                for (auto sub = g_subTextures.begin(); sub != g_subTextures.end();)
                {
                    if (sub->second.source == it->texture)
                    {
                        if (sub->second.texture)
                            SDL_ReleaseGPUTexture(g_device, sub->second.texture);
                        sub = g_subTextures.erase(sub);
                    }
                    else
                        ++sub;
                }
                static const bool log = EnvFlag("H3_LOG_MEMEXPORT");
                if (log)
                    fprintf(stderr, "[render] memexport wrote %08X-%08X: dropped the resolved texture at %08X (%ux%u)\n", begin, end,
                        it->base, it->pitch, it->height);
                SDL_ReleaseGPUTexture(g_device, it->texture);
                it = g_resolved.erase(it);
            }
            else
                ++it;
        }
    }

    // Empties every resolved texture, as if nothing had been copied there
    // yet (film tests, at the start of a level). Their views are copied out
    // again when they are used (the new generation tells them).
    void ClearResolved()
    {
        for (ResolvedTexture& texture : g_resolved)
        {
            ClearTexture(texture.texture, false);
            texture.generation++;
        }
    }

    // Frees resolved views unused for a while (once per frame).
    void TrimResolvedViews()
    {
        static_assert(kMaxViewIdleFrames > kMinViewIdleFrames);
        for (auto it = g_subTextures.begin(); it != g_subTextures.end();)
        {
            if (g_swaps - it->second.usedFrame > kMaxViewIdleFrames)
            {
                if (it->second.texture)
                    SDL_ReleaseGPUTexture(g_device, it->second.texture);
                it = g_subTextures.erase(it);
            }
            else
                ++it;
        }
    }

    // How many views exist (logs).
    size_t ResolvedViewCount()
    {
        return g_subTextures.size();
    }

    // Video memory held by resolved textures / by their views (logs).
    VideoMemoryUse ResolvedMemory()
    {
        VideoMemoryUse use;
        for (const ResolvedTexture& texture : g_resolved)
        {
            use.count++;
            use.bytes += HostTextureBytes(texture.hostFormat, texture.HostWidth(), texture.HostHeight());
        }
        return use;
    }

    // (And their views.)
    VideoMemoryUse ResolvedViewMemory()
    {
        VideoMemoryUse use;
        for (const auto& [key, sub] : g_subTextures)
        {
            use.count++;
            use.bytes += sub.bytes;
        }
        return use;
    }

    // Finishes resolve write-backs (resolved pixels the CPU must see in guest
    // memory) whose GPU downloads are done; wait: all of them.
    void PollWriteBacks(bool wait)
    {
        size_t done = 0;
        for (; done < g_pendingWriteBacks.size(); done++)
        {
            PendingWriteBack& pending = g_pendingWriteBacks[done];
            if (wait)
                SDL_WaitForGPUFences(g_device, true, &pending.fence, 1);
            else if (!SDL_QueryGPUFence(g_device, pending.fence))
                break;
            CompleteWriteBack(pending);
        }
        g_pendingWriteBacks.erase(g_pendingWriteBacks.begin(), g_pendingWriteBacks.begin() + done);
    }

    // A fetch that reads part of a resolved texture, or reads it at another
    // size or format: a copy of that region, made on the GPU and kept while
    // it's used.
    SDL_GPUTexture* ResolvedView(ResolvedTexture& resolved, const texture::FetchConstant& fetch, uint32_t address)
    {
        GpuTimedScope timed{ "resolved view" };  // H3_GPU_TIMING
        // Positions and sizes in guest texels; host ones are times the scale.
        uint32_t guestWidth = resolved.GuestWidth(), guestHeight = resolved.GuestHeight();
        const uint32_t scale = g_renderScale;
        uint32_t x, y;
        ResolvedOffset(resolved, address, x, y);
        uint32_t width = fetch.width, height = fetch.height;
        // Depth resolved to 8_8_8_8 and sampled as such: the depth word's
        // bytes rather than the float.
        constexpr uint32_t kFormat8888 = 6, kFormat8888A = 14;  // xenos::TextureFormat
        bool depthBytes = resolved.hostFormat == SDL_GPU_TEXTUREFORMAT_R32_FLOAT && fetch.valid &&
            (fetch.format == kFormat8888 || fetch.format == kFormat8888A);
        SDL_GPUTextureFormat format = depthBytes ? SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM : resolved.hostFormat;
        // The whole texture as is: no copy needed.
        if (!fetch.valid || x >= guestWidth || y >= guestHeight || width == 0 || height == 0 ||
            (x == 0 && y == 0 && width == guestWidth && height == guestHeight && !depthBytes))
            return resolved.texture;
        // Do we have a copy of this piece already, and is it still up to date?
        uint32_t key[] = { GuestToPhysical(address), width, height, uint32_t(format) };
        SubTexture& sub = g_subTextures[Hash(key, sizeof(key))];
        sub.usedFrame = g_swaps;
        if (sub.texture && sub.source == resolved.texture && sub.generation == resolved.generation)
            return sub.texture;
        // The first time: make a texture for it
        if (!sub.texture)
        {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.format = format;
            info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            info.width = width * scale;
            info.height = height * scale;
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            sub.texture = SDL_CreateGPUTexture(g_device, &info);
            if (!sub.texture)
                return resolved.texture;
            ClearTexture(sub.texture, false);  // the piece can be smaller than the texture
            sub.bytes = HostTextureBytes(format, info.width, info.height);
        }
        // Copy the piece
        uint32_t w = std::min(width, guestWidth - x) * scale, h = std::min(height, guestHeight - y) * scale;
        if (depthBytes)
            ConvertCopy(resolved.texture, sub.texture, format, width * scale, height * scale, int32_t(x * scale), int32_t(y * scale), 0, 0,
                w, h, CopyMode::DepthBytes, resolved.depthFloat);
        else
        {
            SDL_GPUBlitInfo blit{};
            blit.source = { resolved.texture, 0, 0, x * scale, y * scale, w, h };
            blit.destination = { sub.texture, 0, 0, 0, 0, w, h };
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            blit.filter = SDL_GPU_FILTER_NEAREST;
            CountPass(PassKind::Blit, uint64_t(w) * h);
            SDL_BlitGPUTexture(Commands(), &blit);
        }
        sub.source = resolved.texture;
        sub.generation = resolved.generation;
        // H3_DUMP_VIEWS (with H3_DUMP_FRAME): save each copied-out view.
        static const bool dumpViews = EnvFlag("H3_DUMP_VIEWS");
        if (dumpViews && g_swaps + 1 == EnvNumber("H3_DUMP_FRAME"))
        {
            char path[96];
            snprintf(path, sizeof(path), "view_%u_%04u_%08X_%ux%u.png", g_swaps + 1, g_frameDraws, address, width, height);
            DumpTexture(sub.texture, width * scale, height * scale, path, format);
        }
        return sub.texture;
    }

    // RB_COPY_*: copies (or clears) the current render target region into
    // a resolved texture at the destination address, and writes it back to
    // guest memory when the CPU needs it.
    void Resolve()
    {
        GpuTimedScope timed{ "resolve" };  // H3_GPU_TIMING
        if (!g_enabled)
            return;
        uint32_t copyControl = ReadRegister(kRegRbCopyControl);
        uint32_t source = copyControl & 7;
        bool depthSource = source >= kCopySourceDepth;

        int32_t x0, y0, x1, y1;
        if (!ResolveRectangle(x0, y0, x1, y1))
        {
            LogOnce("unexpected resolve vertex buffer");
            return;
        }
        if ((ReadRegister(kRegPaSuScModeCntl) >> 16) & 1)  // window offset enabled
        {
            int32_t ox, oy;
            WindowOffset(ox, oy);
            x0 += ox, x1 += ox, y0 += oy, y1 += oy;
        }
        // The rectangle is in the surface's pixels; the render target holds
        // its samples.
        uint32_t surfaceMsaa = SurfaceMsaa();
        int32_t samplesX = int32_t(SamplesX(surfaceMsaa)), samplesY = int32_t(SamplesY(surfaceMsaa));
        // RB_COPY_CONTROL sample select (bits 4-6): 0-3 one sample, 4 samples
        // 0+1, 5 samples 2+3, 6 all four. Halo's 4x menu G-buffer resolves
        // depth from sample 0 alone (averaging made in-between depths along
        // every silhouette) and colors from all four.
        constexpr uint32_t kSampleSelectPair01 = 4, kSampleSelectPair23 = 5;
        constexpr uint32_t kSampleMaskPair01 = 0x3, kSampleMaskPair23 = 0xC;
        uint32_t sampleSelect = (copyControl >> 4) & 7;
        uint32_t samples = surfaceMsaa == 0 ? 1 : (surfaceMsaa == 1 ? 2 : 4);
        uint32_t sampleMask = 0;  // the whole pixel
        if (samples > 1)
        {
            if (sampleSelect < samples)
                sampleMask = 1u << sampleSelect;
            else if (sampleSelect == kSampleSelectPair01 && samples == 4)
                sampleMask = kSampleMaskPair01;
            else if (sampleSelect == kSampleSelectPair23 && samples == 4)
                sampleMask = kSampleMaskPair23;
        }
        // The edges are at multiples of 8 dots, and not outside of the picture
        constexpr int32_t kAlignMask = ~(kResolveAlignment - 1);
        x0 = std::clamp(x0 & kAlignMask, 0, int32_t(kRenderTargetWidth) / samplesX);
        y0 = std::clamp(y0 & kAlignMask, 0, int32_t(kRenderTargetHeight) / samplesY);
        x1 = std::clamp((x1 + kResolveAlignment - 1) & kAlignMask, x0, int32_t(kRenderTargetWidth) / samplesX);
        y1 = std::clamp((y1 + kResolveAlignment - 1) & kAlignMask, y0, int32_t(kRenderTargetHeight) / samplesY);
        if (x1 <= x0 || y1 <= y0)
            return;

        // Source: the color or depth target being resolved.
        RenderTarget* target;
        bool depthFloat = false;
        if (depthSource)
        {
            uint32_t depthInfo = ReadRegister(kRegRbDepthInfo);
            depthFloat = DepthIsFloat(depthInfo);
            target = GetRenderTarget(EdramBase(depthInfo), depthFloat, true);
        }
        else
        {
            uint32_t colorInfo = ReadRegister(kRegColorInfo[source]);
            target = GetColorTarget(EdramBase(colorInfo), ColorFormat(colorInfo));
        }
        if (!target)
            return;

        // Destination: the host texture covering the destination memory.
        uint32_t destBase = GuestToPhysical(ReadRegister(kRegRbCopyDestBase));
        uint32_t destPitchReg = ReadRegister(kRegRbCopyDestPitch);
        uint32_t destInfo = ReadRegister(kRegRbCopyDestInfo);
        uint32_t destFormat = (destInfo >> 7) & 0x3F;
        uint32_t destEndian = destInfo & 7;
        int32_t destExpBias = int32_t(destInfo << 10) >> 26;  // signed 6 bits @16
        uint32_t bpp;
        SDL_GPUTextureFormat hostFormat;
        if (!ResolveFormat(destFormat, bpp, hostFormat))
        {
            LogOnce("unsupported resolve format " + std::to_string(destFormat));
            return;
        }
        // Depth goes to any 32-bit destination (Halo uses 8_8_8_8) and is
        // sampled back as 24_8: keep it as a float.
        if (depthSource && bpp == 4)
            hostFormat = SDL_GPU_TEXTUREFORMAT_R32_FLOAT;

        // The rectangle lands at (x0, y0) of the destination layout. When it
        // doesn't fit the pitch and height the registers give, the game has
        // moved the base back so a rectangle from the middle of the surface
        // lands at the origin of a texture further on: the sniper rifle's
        // scope screen resolves the centre 288x160 of the half-size depth,
        // (144,80)-(432,240), with a 320x192 destination at 05088000 and
        // samples it from 050A0000, 4 macro tiles across and 2 down (128,64)
        // later, at (16,16). Memory runs on in macro tiles past the pitch,
        // so the rectangle belongs to the texture starting at its first
        // macro tile, not to a destination it overhangs. Looking it up by
        // the base alone clipped it to 176x112 in a texture nothing sampled,
        // while the fetch at 050A0000 got the shadow map resolved there
        // later in the frame: no depth edges, a blank scope screen.
        uint32_t destPitch = AlignUp(destPitchReg & 0x3FFF, kMacroTileSize);
        uint32_t destHeight = AlignUp((destPitchReg >> 16) & 0x3FFF, kMacroTileSize);
        uint32_t textureBase = destBase;
        uint32_t rectX = uint32_t(x0), rectY = uint32_t(y0);  // in the texture at textureBase
        // The piece lies outside of the texture, so the address must be meant for a later tile
        if (destPitch && (uint32_t(x1) > destPitch || uint32_t(y1) > destHeight))
        {
            uint32_t macroTileBytes = kMacroTileSize * kMacroTileSize * bpp;
            uint32_t macroRowBytes = destPitch * kMacroTileSize * bpp;
            textureBase = destBase + (rectY / kMacroTileSize) * macroRowBytes + (rectX / kMacroTileSize) * macroTileBytes;
            rectX %= kMacroTileSize, rectY %= kMacroTileSize;
        }
        ResolvedTexture* texture =
            DestinationTexture(textureBase, destPitchReg, destFormat, bpp, hostFormat, uint32_t(y1 - y0), textureBase != destBase);
        if (!texture)
            return;

        // Where in the texture does it go?
        uint32_t offsetX, offsetY;
        ResolvedOffset(*texture, textureBase, offsetX, offsetY);
        uint32_t destX = offsetX + rectX, destY = offsetY + rectY;
        uint32_t w = uint32_t(x1 - x0), h = uint32_t(y1 - y0);
        // Cut off what doesn't fit in
        if (destX + w > texture->pitch || destY + h > texture->height)
        {
            w = std::min(w, texture->pitch - std::min(destX, texture->pitch));
            h = std::min(h, texture->height - std::min(destY, texture->height));
            if (!w || !h)
                return;
        }

        static const bool logResolves = EnvFlag("H3_LOG_RESOLVES");
        if (logResolves)
            fprintf(stderr,
                "[render] f%u r%u resolve rt%u %d,%d-%d,%d -> %08X (pitch reg %08X fmt %u info %08X) tex %08X %ux%u at %u,%u surface %08X\n",
                g_swaps + 1, g_frameResolves + 1, source, x0, y0, x1, y1, destBase, destPitchReg, destFormat, destInfo, texture->base,
                texture->pitch, texture->height, destX, destY, ReadRegister(kRegRbSurfaceInfo));

        // The copy itself, in host texels: the source rectangle is in
        // samples times the render scale, the destination in texels times
        // the render scale; each destination texel averages one pixel's
        // samples.
        Flush();
        // From the console's dots to ours
        const int32_t scale = int32_t(g_renderScale);
        int32_t sampleX0 = x0 * samplesX * scale, sampleY0 = y0 * samplesY * scale;
        int32_t hostDestX = int32_t(destX) * scale, hostDestY = int32_t(destY) * scale;
        uint32_t hostW = w * uint32_t(scale), hostH = h * uint32_t(scale);
        auto copy = [&](CopyMode copyMode, float colorScale) {
            ConvertCopy(target->texture, texture->texture, texture->hostFormat, texture->HostWidth(), texture->HostHeight(), sampleX0,
                sampleY0, hostDestX, hostDestY, hostW, hostH, copyMode, depthFloat, colorScale, samplesX, samplesY, sampleMask);
        };
        // How to copy it depends on what it is
        if (depthSource)
        {
            copy(CopyMode::Value, 1.0f);
            texture->depthFloat = depthFloat;
        }
        else if (target->xenosFormat == kColorFormat8888Gamma && !IsFloatHostFormat(texture->hostFormat))
            copy(CopyMode::LinearToGamma, 1.0f);
        else if (destExpBias != 0 || samplesX != 1 || samplesY != 1)
        {
            // RB_COPY_DEST_INFO exp bias: the copy scales colors by 2^bias
            // (Halo copies its tone-mapped 7e3 image out with -5).
            copy(CopyMode::Value, std::ldexp(1.0f, destExpBias));
        }
        else
        {
            // Nothing has to be changed: a plain copy
            SDL_GPUBlitInfo blit{};
            blit.source = { target->texture, 0, 0, uint32_t(sampleX0), uint32_t(sampleY0), hostW, hostH };
            blit.destination = { texture->texture, 0, 0, uint32_t(hostDestX), uint32_t(hostDestY), hostW, hostH };
            blit.load_op = SDL_GPU_LOADOP_LOAD;
            blit.filter = SDL_GPU_FILTER_NEAREST;
            CountPass(PassKind::Blit, uint64_t(hostW) * hostH);
            SDL_BlitGPUTexture(Commands(), &blit);
        }

        // Small ones also go back to the game's memory, because the game may read them
        if (!depthSource && w * h <= kMaxWriteBackPixels && !g_noWriteBack)
            WriteBackResolve(*texture, destX, destY, w, h, destEndian);
        texture->generation++;
        g_frameResolves++;
        DumpResolve(*texture, *target, depthSource, destBase, w, h);
    }
}
