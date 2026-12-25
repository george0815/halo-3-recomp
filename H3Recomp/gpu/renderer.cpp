// In short: The entrance to the part that draws. Orders come in here from the command processor,
// and a finished picture goes out to the window.
//
// The renderer's public entry points (gpu/renderer.h): initialization, the
// command processor's draw/resolve/shader/swap notifications, and handing
// finished frames to the window. The work itself is in gpu/renderer/*.cpp;
// renderer/internal.h describes how it's split.

#include "gpu/renderer.h"

#include "config/env.h"
#include "config/settings.h"
#include "gpu/renderer/internal.h"
#include "hooks/tick_rate.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <mutex>

namespace h3::gpu::renderer
{
    using namespace internal;

    namespace
    {
        // Gray: what placeholder textures read as.
        constexpr uint32_t kPlaceholderColor = 0xFF808080;
        // Mip levels the default sampler may use.
        constexpr float kDefaultMaxLod = 16.0f;
        // How often H3_LOG_FPS prints pipeline/shader/texture counts.
        constexpr uint32_t kCountLogInterval = 150;
        // H3_LOG_FPS also logs video memory use whenever it changes by this
        // much between frames.
        constexpr uint64_t kVramLogStepBytes = 64ull << 20;

        // The last presented frame, read by the window on the main thread.
        std::mutex g_frameMutex;
        Frame g_frame;

        // Frames the GPU may lag behind this thread. Nothing else holds the
        // command processor back: when the GPU fell behind (render scale 3
        // in the menu), every frame's cycled buffers and upload buffers
        // still in use made SDL create new instances, which it never frees -
        // gigabytes of video and host memory in seconds, until the driver
        // ran out. Fewer than draw.cpp's kTransferAge, so upload buffers it
        // reuses are always idle.
        constexpr size_t kMaxFramesInFlight = 2;
        std::deque<SDL_GPUFence*> g_frameFences;  // oldest first

        // Film tests: a level's first pictures can use what earlier ones
        // left (last frame's depth, a glow, a light's visibility), and that
        // came from the menu, which looks different each time. So while a
        // level loads, everything drawn so far is emptied: before the first
        // thing that is drawn after the load began, and after each picture
        // until the level runs. The loading screen may turn black by it.
        uint32_t g_levelsSeen = 0;      // the last load we saw
        bool g_levelLoading = false;    // that one hasn't reached its first tick yet
        uint32_t g_timesEmptied = 0;    // how often we have emptied for it
        uint32_t g_tickBeforeLoad = 0;  // the game's clock at the last picture before it began

        void EmptyOldPictures()
        {
            ClearResolved();
            ClearRenderTargets();
            ForgetOcclusionQueries();
            g_timesEmptied++;
        }

        // Before each draw and each copy: has a new load begun?
        void NoticeLevelLoad()
        {
            static const bool film = hooks::FilmDeterminism();
            const uint32_t loads = film ? hooks::LevelLoads() : 0;
            if (loads == g_levelsSeen)
                return;
            Flush();  // what was still to be drawn belongs to the old one
            g_levelsSeen = loads, g_levelLoading = true, g_timesEmptied = 0;
            EmptyOldPictures();
        }

        // After each picture: does the level run now?
        void ForgetLastLevel()
        {
            if (!hooks::FilmDeterminism())
                return;
            NoticeLevelLoad();
            const uint32_t tick = hooks::CurrentGameTick();
            if (!g_levelLoading)
            {
                g_tickBeforeLoad = tick;
                return;
            }
            // While it loads, the game's clock keeps the time of the old
            // level (if there was one), and is then set to zero
            if (tick == 0 || (g_tickBeforeLoad != 0 && tick >= g_tickBeforeLoad))
                EmptyOldPictures();
            // It runs, so stop
            else
            {
                g_levelLoading = false;
                fprintf(stderr, "[render] level load %u: emptied the old pictures %u times, runs at tick %u\n", g_levelsSeen,
                    g_timesEmptied, tick);
            }
        }

        // Submits the frame's last commands and waits until at most
        // kMaxFramesInFlight frames are still running on the GPU.
        void SubmitFrame()
        {
            // Always submit (even an empty command buffer) for a fence that
            // marks the end of this frame's work; submissions finish in order.
            g_submits++;
            SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(Commands());
            g_commands = nullptr;
            if (fence)
                g_frameFences.push_back(fence);
            while (g_frameFences.size() > kMaxFramesInFlight)
            {
                SDL_GPUFence* oldest = g_frameFences.front();
                auto waitStart = std::chrono::steady_clock::now();
                SDL_WaitForGPUFences(g_device, true, &oldest, 1);
                g_frameWaitSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - waitStart).count();
                SDL_ReleaseGPUFence(g_device, oldest);
                g_frameFences.pop_front();
            }
        }

        // Creates the 1x1 gray placeholder textures (2D, 3D, cube, array) and
        // uploads their texels.
        void CreatePlaceholders(SDL_GPUDevice* device)
        {
            // Textures with a single dot, one of each kind. They are used where a real one is missing
            auto placeholder = [&](SDL_GPUTextureType type, uint32_t layers) {
                SDL_GPUTextureCreateInfo info{};
                info.type = type;
                info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
                info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
                info.width = info.height = 1;
                info.layer_count_or_depth = layers;
                info.num_levels = 1;
                return SDL_CreateGPUTexture(device, &info);
            };
            constexpr uint32_t kCubeFaces = 6;
            g_placeholder2D = placeholder(SDL_GPU_TEXTURETYPE_2D, 1);
            g_placeholder3D = placeholder(SDL_GPU_TEXTURETYPE_3D, 1);
            g_placeholderCube = placeholder(SDL_GPU_TEXTURETYPE_CUBE, kCubeFaces);
            g_placeholderArray = placeholder(SDL_GPU_TEXTURETYPE_2D_ARRAY, 1);

            // One gray texel per layer (the cube's six faces at most).
            SDL_GPUTransferBufferCreateInfo transferInfo{ SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, kCubeFaces * 4, 0 };
            SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transferInfo);
            uint32_t* gray = static_cast<uint32_t*>(SDL_MapGPUTransferBuffer(device, transfer, false));
            for (uint32_t i = 0; i < kCubeFaces; i++)
                gray[i] = kPlaceholderColor;
            SDL_UnmapGPUTransferBuffer(device, transfer);
            // Send the color to all of them
            SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device);
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
            for (auto [texture, layers] : { std::pair{ g_placeholder2D, 1u }, { g_placeholder3D, 1u }, { g_placeholderCube, kCubeFaces },
                     { g_placeholderArray, 1u } })
            {
                for (uint32_t layer = 0; layer < layers; layer++)
                {
                    SDL_GPUTextureTransferInfo source{ transfer, layer * 4, 1, 1 };
                    SDL_GPUTextureRegion destination{};
                    destination.texture = texture;
                    destination.layer = layer;
                    destination.w = destination.h = destination.d = 1;
                    SDL_UploadToGPUTexture(copy, &source, &destination, false);
                }
            }
            SDL_EndGPUCopyPass(copy);
            SDL_SubmitGPUCommandBuffer(commands);
            SDL_ReleaseGPUTransferBuffer(device, transfer);
        }
    }

    // Sets the renderer up on the window's GPU device (H3_RENDER=0 turns
    // rendering off): the shader compiler, the sampler, the render scale,
    // placeholder textures, background shader compilation, and the shader
    // cache warm-up.
    bool Initialize(SDL_GPUDevice* device)
    {
        // One can switch off drawing completely, for tests
        const char* setting = EnvString("H3_RENDER");
        if (setting && strcmp(setting, "0") == 0)
            return false;
        g_device = device;
        // This translates shaders for the graphics card
        g_compiler = shaderc_compiler_initialize();
        if (!g_compiler)
            return false;

        // Not every graphics card can do the first choice for depths: then take the other one
        if (!SDL_GPUTextureSupportsFormat(device, g_depthFormat, SDL_GPU_TEXTURETYPE_2D,
                SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER))
            g_depthFormat = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;

        // How textures are read when nothing else is said: smoothly, and without repeating at the
        // edges
        SDL_GPUSamplerCreateInfo sampler{};
        sampler.min_filter = SDL_GPU_FILTER_LINEAR;
        sampler.mag_filter = SDL_GPU_FILTER_LINEAR;
        sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.max_lod = kDefaultMaxLod;
        g_sampler = SDL_CreateGPUSampler(device, &sampler);
        // Render scale: settings.ini, or H3_RENDER_SCALE.
        int scale = int(EnvNumber("H3_RENDER_SCALE", uint32_t(config::Active().video.renderScale)));
        g_renderScale = uint32_t(std::clamp(scale, 1, config::kMaxRenderScale));
        if (g_renderScale > 1)
            fprintf(stderr, "[render] render scale %ux\n", g_renderScale);
        // Switches for looking for errors. They turn off one thing each
        g_noTextures = EnvFlag("H3_NO_TEXTURES");
        g_noWriteBack = EnvFlag("H3_NO_WRITEBACK");
        g_uniformConstants = EnvFlag("H3_UNIFORM_CONSTANTS");
        shader::g_storageConstants = !g_uniformConstants;
        shader::g_borderClamp = EnvFlag("H3_BORDER_CLAMP");
        shader::g_weightsOffset = !EnvFlag("H3_NO_WEIGHTS_OFFSET");
        shader::g_snapWeightedTaps = !EnvFlag("H3_NO_SNAP_WEIGHTED_TAPS");
        shader::g_guestBilinear = !EnvFlag("H3_NO_GUEST_BILINEAR");
        shader::g_centeredPositions = !EnvFlag("H3_NO_CENTERED_POSITIONS");
        shader::g_structuredControlFlow = !EnvFlag("H3_NO_STRUCTURED_SHADERS");
        shader::g_registerLod = !EnvFlag("H3_NO_REGISTER_LOD");
        CreatePlaceholders(device);

        // Shader compilation (pipelines.cpp): asynchronous if asked, and
        // always with system link on: a map's first load on a PC that hasn't
        // seen its shaders otherwise stalls the frame (and the game thread
        // with it) for seconds, long enough for the other games to drop
        // this one; asynchronous, objects are missing for a few frames
        // instead. H3_ASYNC_SHADERS=1/0 overrides. Warm-up from the
        // manifest unless turned off (H3_NO_WARMUP).
        const config::VideoSettings& video = config::Active().video;
        bool async = video.asyncShaders || config::Active().network.systemLink;
        g_asyncShaders = EnvNumber("H3_ASYNC_SHADERS", async ? 1 : 0) != 0;
        if (video.precompileShaders && !EnvFlag("H3_NO_WARMUP"))
            StartShaderWarmup();

        g_enabled = true;
        return true;
    }

    // Creates the shader cache folder (main.cpp: shadercache/ next to the
    // XEX); empty if that fails (no cache then).
    void SetShaderCacheDirectory(const std::filesystem::path& directory)
    {
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        g_shaderCacheDirectory = error ? std::filesystem::path() : directory;
    }

    namespace
    {
        // The console's display controller applies the gamma ramp D3D
        // programmed (gpu::GammaRamp) to the front buffer at scanout. Do the
        // same: run the frame through it into a presentation texture (two,
        // alternating, so the window can still be showing the last one) and
        // show that instead. H3_NO_GAMMA=1 shows the front buffer as is.
        void ApplyDisplayGamma(Frame& frame, SDL_GPUTextureFormat& format)
        {
            static const bool disabled = EnvFlag("H3_NO_GAMMA");
            if (disabled || !frame.texture)
                return;
            GammaRamp ramp = CurrentGammaRamp();
            if (!ramp.valid)
                return;
            struct Presentation
            {
                SDL_GPUTexture* textures[2] = {};
                uint32_t next = 0;
            };
            // By size; textures are never released, since the window keeps
            // wrappers of them (render scale or mode changes add a set).
            static std::unordered_map<uint64_t, Presentation> presentations;
            // Two pictures for each size, used in turns: one can be shown while the other is being
            // drawn
            Presentation& presentation = presentations[(uint64_t(frame.width) << 32) | frame.height];
            SDL_GPUTexture*& target = presentation.textures[presentation.next];
            presentation.next ^= 1;
            if (!target)
            {
                SDL_GPUTextureCreateInfo info{};
                info.type = SDL_GPU_TEXTURETYPE_2D;
                info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
                info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                info.width = frame.width;
                info.height = frame.height;
                info.layer_count_or_depth = 1;
                info.num_levels = 1;
                target = SDL_CreateGPUTexture(g_device, &info);
                if (!target)
                    return;
            }
            // Correct the brightness, and go on with the corrected picture
            ApplyGammaRamp(frame.texture, int32_t(frame.x), int32_t(frame.y), target, frame.width, frame.height, ramp);
            frame.texture = target;
            frame.textureWidth = frame.width;
            frame.textureHeight = frame.height;
            frame.x = frame.y = 0;
            format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        }
    }

    // The command stream loaded a shader: it becomes the current vertex or
    // pixel shader for the next draws.
    void OnShaderLoad(uint32_t type, const uint32_t* dwords, uint32_t dwordCount)
    {
        if (!g_enabled)
            return;
        Shader* shader = LoadShader(type == 0, dwords, dwordCount);
        (type == 0 ? g_vertexShader : g_pixelShader) = shader;
    }

    // A draw from the command stream: counts it (H3_SKIP_DRAWS can drop
    // some, for bisecting), then Draw (draw.cpp).
    void OnDraw(uint32_t initiator, uint32_t indexBase, uint32_t dmaSize)
    {
        // H3_SKIP_DRAWS=<first>-<last>[,<first>-<last>...]: drop those draws
        // (numbered like H3_GPU_CAPTURE's "draw #n") in every frame, to
        // bisect which draw produces an artifact.
        static const std::vector<std::pair<uint32_t, uint32_t>> skipRanges = [] {
            std::vector<std::pair<uint32_t, uint32_t>> ranges;
            for (const char* p = EnvString("H3_SKIP_DRAWS"); p && *p;)
            {
                uint32_t first = 0, last = 0;
                int consumed = 0;
                if (sscanf(p, "%u-%u%n", &first, &last, &consumed) != 2)
                    break;
                ranges.emplace_back(first, last);
                p += consumed;
                if (*p == ',')
                    p++;
            }
            return ranges;
        }();
        for (const auto& [first, last] : skipRanges)
            if (g_frameDraws >= first && g_frameDraws <= last)
            {
                g_frameDraws++;
                return;
            }
        if (g_enabled)
            NoticeLevelLoad();
        // The actual drawing. The other calls save pictures for looking for errors, when somebody
        // wants them
        DumpAroundPrimitive(initiator & 0x3F, false);
        Draw(initiator, indexBase, dmaSize);
        DumpAroundPrimitive(initiator & 0x3F, true);
        DumpAfterDraw();
        g_frameDraws++;
    }

    // EDRAM copy mode: copies a render target out to guest memory
    // (resolve.cpp), after recording queued exports that might read it.
    void OnResolve()
    {
        // Queued memory exports first: a resolve may overwrite a texture
        // they sample (last frame's depth for visibility tests).
        if (g_enabled)
        {
            NoticeLevelLoad();
            RecordPendingMemExports();
        }
        Resolve();
        g_frameDraws++;
    }

    // End of a frame: flushes the draws, finds the front buffer texture,
    // hands it to the window for presenting, and does the per-frame
    // bookkeeping (buffers, debug dumps, logs).
    void OnSwap(uint32_t frontbuffer, uint32_t width, uint32_t height)
    {
        g_frameDraws = 0;
        if (!g_enabled)
            return;
        Flush();

        // The frame to show: whatever was resolved to the front buffer.
        Frame frame;
        SDL_GPUTextureFormat frameFormat = SDL_GPU_TEXTUREFORMAT_INVALID;
        if (ResolvedTexture* texture = FindResolved(frontbuffer))
        {
            // The host texture is at the render scale.
            frame.texture = texture->texture;
            frame.textureWidth = texture->HostWidth();
            frame.textureHeight = texture->HostHeight();
            frame.width = std::min(width ? width : texture->pitch, texture->pitch) * g_renderScale;
            frame.height = std::min(height ? height : texture->height, texture->height) * g_renderScale;
            frameFormat = texture->hostFormat;
            GpuTimedScope timed{ "display" };  // H3_GPU_TIMING
            ApplyDisplayGamma(frame, frameFormat);
            ApplyAntiAliasing(frame, frameFormat);
        }

        g_swaps++;
        // H3_LOG_TICKS=1 (testing): wall-clock time of each presented frame,
        // to match frames to the [tick] lines of hooks/tick_rate.cpp.
        static const bool logSwaps = EnvFlag("H3_LOG_TICKS");
        if (logSwaps)
            fprintf(stderr, "[swap] %u wall %.4f\n", g_swaps,
                std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count());
        g_frameResolves = 0;
        DumpMemoryAtSwap();
        PokeMemoryAtSwap();
        EndFrameBuffers();
        PollWriteBacks();
        PollMemExports();
        TrimTextureCache();
        TrimResolvedViews();
        TrimRenderTargets();
        // H3_LOG_FPS: how many pipelines and shaders exist (creating them
        // stalls this thread).
        static const bool logCounts = EnvFlag("H3_LOG_FPS");
        if (logCounts && g_swaps % kCountLogInterval == 0)
            fprintf(stderr,
                "[render] frame %u: %zu pipelines, %zu shaders, %zu textures (%llu MB), %zu resolve views, %llu texture uploads (%llu MB) so far\n",
                g_swaps, PipelineCount(), ShaderCount(), TextureCount(), (unsigned long long)(TextureBytes() >> 20), ResolvedViewCount(),
                (unsigned long long)g_textureUploads, (unsigned long long)(g_textureUploadBytes >> 20));
        if (logCounts)
        {
            // Where video memory goes, to catch resources that pile up:
            // every kCountLogInterval frames, and whenever the total moved
            // by kVramLogStepBytes since the last line.
            // How much memory of the graphics card is in use, and for what?
            auto mb = [](const VideoMemoryUse& use) { return (unsigned long long)(use.bytes >> 20); };
            VideoMemoryUse targets = RenderTargetMemory(), resolved = ResolvedMemory(), views = ResolvedViewMemory(),
                           buffers = DrawBufferMemory(), uploads = UploadBufferMemory();
            uint64_t total = targets.bytes + resolved.bytes + views.bytes + TextureBytes() + buffers.bytes + uploads.bytes;
            static uint64_t loggedTotal = 0;
            // Write it down now and then, or at once when it has changed a lot
            uint64_t moved = total > loggedTotal ? total - loggedTotal : loggedTotal - total;
            if (g_swaps % kCountLogInterval == 0 || moved >= kVramLogStepBytes)
            {
                loggedTotal = total;
                fprintf(stderr,
                "[vram] frame %u: targets %zu (%llu MB), resolved %zu (%llu MB), views %zu (%llu MB), textures %zu (%llu MB), "
                "draw buffers %llu MB, upload buffers %zu (%llu MB)\n",
                g_swaps, targets.count, mb(targets), resolved.count, mb(resolved), views.count, mb(views), TextureCount(),
                    (unsigned long long)(TextureBytes() >> 20), mb(buffers), uploads.count, mb(uploads));
            }
        }
        if (logCounts && g_swaps % kCountLogInterval == 0)
        {
            // Per-frame averages since the last line, in host pixels.
            static const char* kNames[] = { "draw", "copy", "depth restore", "stencil restore", "blit" };
            static_assert(std::size(kNames) == size_t(PassKind::Count));
            fprintf(stderr, "[passes] frame %u, per frame:", g_swaps);
            for (size_t i = 0; i < size_t(PassKind::Count); i++)
            {
                fprintf(stderr, " %s %.1f (%.1f Mpx)", kNames[i], double(g_passCounters[i].passes) / kCountLogInterval,
                    double(g_passCounters[i].pixels) / kCountLogInterval / 1e6);
                g_passCounters[i] = {};
            }
            static uint64_t loggedSyncs = 0;
            static uint64_t loggedSubmits = 0;
            static double loggedWait = 0;
            static uint64_t loggedStaged = 0, loggedIndices = 0, loggedResident = 0;
            fprintf(stderr, " memexport syncs %.1f submits %.1f frame-fence wait %.2f ms staged %.1f MB vertices %.1f MB indices %.2f MB resident\n",
                double(g_memExportSyncs - loggedSyncs) / kCountLogInterval, double(g_submits - loggedSubmits) / kCountLogInterval,
                (g_frameWaitSeconds - loggedWait) * 1000.0 / kCountLogInterval, double(g_stagedBytes - loggedStaged) / kCountLogInterval / (1 << 20),
                double(g_stagedIndexBytes - loggedIndices) / kCountLogInterval / (1 << 20),
                double(g_residentBytes - loggedResident) / kCountLogInterval / (1 << 20));
            loggedResident = g_residentBytes;
            loggedStaged = g_stagedBytes;
            loggedIndices = g_stagedIndexBytes;
            loggedSubmits = g_submits;
            loggedWait = g_frameWaitSeconds;
            loggedSyncs = g_memExportSyncs;
        }
        DumpFrameAtSwap(frontbuffer, frame.texture, frame.width, frame.height, frameFormat);

        // The picture is complete: finish what belongs to it, and send it to the graphics card
        EndFrameQueries();
        PollOcclusionQueries();
        ForgetLastLevel();
        FenceMemExports();
        SubmitFrame();
        // From now on this is the one that the window shows
        if (frame.texture)
        {
            std::lock_guard lock(g_frameMutex);
            frame.serial = g_frame.serial + 1;
            g_frame = frame;
        }
        else
        {
            static bool logged = false;
            if (!logged)
            {
                logged = true;
                fprintf(stderr, "[render] nothing resolved at the front buffer %08X yet\n", frontbuffer);
            }
        }
    }

    // An occlusion query result the game will read (queries.cpp).
    bool OnOcclusionReport(uint32_t address)
    {
        if (!g_enabled)
            return false;
        internal::OnOcclusionReport(address);
        return true;
    }

    // A fence the guest waits on (see DeferFenceWrite).
    bool OnFenceWrite(uint32_t address, uint32_t swapped)
    {
        return g_enabled && internal::DeferFenceWrite(address, swapped);
    }

    // Lets fences that were waiting on GPU work complete.
    void OnCommandProcessorIdle()
    {
        if (g_enabled)
            internal::PollDeferredFenceWrites();
    }

    // False until the first frame is presented.
    bool AcquireFrame(Frame& frame)
    {
        std::lock_guard lock(g_frameMutex);
        if (!g_frame.texture)
            return false;
        frame = g_frame;
        return true;
    }
}
