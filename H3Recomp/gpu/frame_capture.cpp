// In short: For finding faults: writes everything that is drawn in one picture into a text file.
//
// H3_GPU_CAPTURE: a text log of one frame's GPU work (frame_capture.h).

#include "gpu/frame_capture.h"
#include "config/env.h"

#include "gpu/command_processor.h"
#include "gpu/registers.h"
#include "gpu/texture.h"
#include "memory.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

namespace h3::gpu::capture
{
    namespace
    {
        // Hotkey captures (RequestCapture): the request flag (set from the
        // window thread), and the frame and folder of the latest one.
        std::atomic<bool> g_requested{ false };
        std::atomic<bool> g_requestedDeep{ false };
        // A requested capture hasn't finished its frame yet (Busy).
        std::atomic<bool> g_busy{ false };
        // RequestSnapshot's tag + 1, until the game hands over its next frame (0: none asked for).
        std::atomic<uint32_t> g_snapshotAsked{ 0 };
        // The same, once that frame has arrived at the command processor and is about to be shown.
        std::atomic<uint32_t> g_snapshotRequest{ 0 };
        bool g_deep = false;  // the current hotkey capture is deep
        uint32_t g_hotkeyFrame = 0;
        std::string g_hotkeyDirectory;

        // The swap number H3_GPU_CAPTURE names, or the hotkey's (0: capture
        // off).
        uint32_t TargetFrame()
        {
            static uint32_t frame = []
            {
                const char* value = EnvString("H3_GPU_CAPTURE");
                return value ? uint32_t(strtoul(value, nullptr, 0)) : 0u;
            }();
            return frame ? frame : g_hotkeyFrame;
        }

        uint32_t g_frame = 0;  // swaps seen so far
        FILE* g_out = nullptr;
        uint32_t g_draws = 0;
        uint32_t g_vertexShader = 0, g_pixelShader = 0;

        // The capture file while the target frame runs, else null.
        FILE* Out()
        {
            if (TargetFrame() == 0 || g_frame + 1 != TargetFrame())
                return nullptr;
            if (!g_out)
            {
                g_out = fopen(CapturePath("gpu_capture.txt").c_str(), "w");
                if (g_out)
                    fprintf(g_out, "frame %u\n", TargetFrame());
            }
            return g_out;
        }

        // A register's bits as a float.
        float RegFloat(uint32_t index)
        {
            uint32_t bits = ReadRegister(index);
            float value;
            memcpy(&value, &bits, sizeof(value));
            return value;
        }

        // Name of an RB_MODECONTROL EDRAM mode, for the log.
        const char* EdramModeName(uint32_t mode)
        {
            switch (mode)
            {
            case kEdramModeNone: return "none";
            case kEdramModeColorDepth: return "color+depth";
            case kEdramModeDepthOnly: return "depth-only";
            case kEdramModeCopy: return "copy";
            default: return "?";
            }
        }
    }

    // A shader was loaded (type 0 vertex, 1 pixel): remembered for the next
    // draw's line, and its microcode saved once per capture.
    void OnShaderLoad(uint32_t type, uint32_t guestAddress, uint32_t dwords)
    {
        (type == 0 ? g_vertexShader : g_pixelShader) = guestAddress;
        FILE* out = Out();
        if (!out)
            return;

        // The microcode itself (big-endian dwords, as in guest memory), once
        // per distinct shader, for working on the shader translator offline.
        if (guestAddress == 0 || dwords == 0)
            return;
        const uint8_t* code = GuestPtr<uint8_t>(guestAddress);
        uint64_t hash = 0xCBF29CE484222325ull;  // FNV-1a
        for (uint32_t i = 0; i < dwords * 4; i++)
            hash = (hash ^ code[i]) * 0x100000001B3ull;
        std::filesystem::create_directories(CapturePath("gpu_shaders"));
        char name[64];
        snprintf(name, sizeof(name), "gpu_shaders/%s_%016llx.bin", type == 0 ? "vs" : "ps", (unsigned long long)hash);
        std::string path = CapturePath(name);
        fprintf(out, "  %s shader at %08X, %u dwords (%s)\n", type == 0 ? "vertex" : "pixel", guestAddress, dwords, name);
        if (!std::filesystem::exists(path))
            if (FILE* file = fopen(path.c_str(), "wb"))
            {
                fwrite(code, 4, dwords, file);
                fclose(file);
            }
    }

    // A draw: one block in gpu_capture.txt with everything that decides how
    // it renders (targets, scissor, shaders, constants, textures, blend,
    // depth state, vertex and index data).
    void OnDraw(uint32_t initiator, uint32_t indexBase, uint32_t indexWords)
    {
        // Only when somebody wants a list of this picture
        FILE* out = Out();
        if (!out)
            return;

        // What is drawn, how much of it, and to where
        uint32_t mode = ReadRegister(kRegRbModeControl) & 7;
        uint32_t surfaceInfo = ReadRegister(kRegRbSurfaceInfo);
        uint32_t tl = ReadRegister(kRegPaScWindowScissorTl), br = ReadRegister(kRegPaScWindowScissorBr);
        fprintf(out, "draw #%u prim %u src %u indices %u index %08X+%u edram %s pitch %u msaa %u scissor %u,%u-%u,%u\n",
            g_draws++, initiator & 0x3F, (initiator >> 6) & 3, initiator >> 16, indexBase, indexWords,
            EdramModeName(mode), surfaceInfo & 0x3FFF, (surfaceInfo >> 16) & 3, tl & 0x7FFF, (tl >> 16) & 0x7FFF,
            br & 0x7FFF, (br >> 16) & 0x7FFF);

        // This one doesn't draw but copies the picture to the memory
        if (mode == kEdramModeCopy)
        {
            uint32_t control = ReadRegister(kRegRbCopyControl);
            uint32_t destInfo = ReadRegister(kRegRbCopyDestInfo);
            uint32_t destPitch = ReadRegister(kRegRbCopyDestPitch);
            fprintf(out,
                "  resolve src %u sample select %u (color info %08X depth info %08X) clear color %u depth %u command %u -> %08X pitch %u "
                "height %u format %u endian %u | clear %08X%08X depth clear %08X\n",
                control & 7, (control >> 4) & 7, ReadRegister(kRegRbColorInfo), ReadRegister(kRegRbDepthInfo), (control >> 8) & 1,
                (control >> 9) & 1, (control >> 20) & 3, ReadRegister(kRegRbCopyDestBase), destPitch & 0x3FFF,
                (destPitch >> 16) & 0x3FFF, (destInfo >> 7) & 0x3F, destInfo & 7, ReadRegister(kRegRbColorClear),
                ReadRegister(kRegRbColorClearLo), ReadRegister(kRegRbDepthClear));
            return;
        }

        // Small auto-indexed draws (UI quads): vertex fetch constant 95's
        // data as floats (byte-swapped).
        if (((initiator >> 6) & 3) == 2 && (initiator >> 16) <= 6)
        {
            uint32_t w0 = ReadRegister(kRegShaderConstantFetch + 95 * 2), w1 = ReadRegister(kRegShaderConstantFetch + 95 * 2 + 1);
            uint32_t dwords = std::min((w1 >> 2) & 0xFFFFFF, 32u);
            if ((w0 & 3) == 3 && (w0 & ~3u) != 0)
            {
                const uint32_t* data = GuestPtr<uint32_t>(PhysicalToGuest(w0 & ~3u));
                fprintf(out, "  vertices");
                for (uint32_t i = 0; i < dwords; i++)
                {
                    uint32_t raw = __builtin_bswap32(data[i]);
                    float f;
                    memcpy(&f, &raw, 4);
                    if (f == f && std::fabs(f) < 1e6f)
                        fprintf(out, " %g", f);
                    else
                        fprintf(out, " #%08X", raw);
                }
                fprintf(out, "\n");
            }
        }
        // Which shaders, and how the graphics chip is set
        fprintf(out, "  vs %08X ps %08X program cntl %08X color info %08X depth info %08X modecontrol %08X\n",
            g_vertexShader, g_pixelShader, ReadRegister(kRegSqProgramCntl), ReadRegister(kRegRbColorInfo),
            ReadRegister(kRegRbDepthInfo), ReadRegister(kRegRbModeControl));
        fprintf(out, "  color1 %08X color2 %08X color3 %08X surface %08X\n", ReadRegister(kRegRbColor1Info), ReadRegister(kRegRbColor2Info),
            ReadRegister(kRegRbColor3Info), ReadRegister(kRegRbSurfaceInfo));
        fprintf(out, "  window offset %08X mode cntl %08X vte cntl %08X depthcontrol %08X colormask %08X blend %08X stencil %08X\n",
            ReadRegister(kRegPaScWindowOffset), ReadRegister(0x2205), ReadRegister(0x2206), ReadRegister(0x2200),
            ReadRegister(0x2104), ReadRegister(0x2201), ReadRegister(0x210D));  // 0x210D: RB_STENCILREFMASK
        fprintf(out, "  blend1-3 %08X %08X %08X colorcontrol %08X vs const %08X ps const %08X\n", ReadRegister(0x2209),
            ReadRegister(0x220A), ReadRegister(0x220B), ReadRegister(0x2202), ReadRegister(0x2307),
            ReadRegister(0x2308));  // RB_BLENDCONTROL1-3, RB_COLORCONTROL, SQ_VS_CONST, SQ_PS_CONST
        fprintf(out, "  viewport scale %g,%g,%g offset %g,%g,%g\n", RegFloat(kRegPaClVportXScale),
            RegFloat(kRegPaClVportYScale), RegFloat(kRegPaClVportZScale), RegFloat(kRegPaClVportXOffset),
            RegFloat(kRegPaClVportYOffset), RegFloat(kRegPaClVportZOffset));
        fprintf(out, "  poly offset front %g,%g back %g,%g\n", RegFloat(kRegPaSuPolyOffsetFrontScale),
            RegFloat(kRegPaSuPolyOffsetFrontOffset), RegFloat(kRegPaSuPolyOffsetBackScale), RegFloat(kRegPaSuPolyOffsetBackOffset));
        // Boolean constants (8 words: vertex 0-127, pixel 128-255).
        fprintf(out, "  bools");
        for (uint32_t i = 0; i < 8; i++)
            fprintf(out, " %08X", ReadRegister(kRegShaderConstantBool + i));
        fprintf(out, "\n");
        // Pixel shader constants c0-c31 and c255 (ALU constants 256 on).
        fprintf(out, "  ps constants");
        for (uint32_t c : { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u, 18u, 19u, 20u, 21u, 22u, 23u, 24u, 25u, 26u, 27u, 28u, 29u, 30u, 31u, 255u })
            fprintf(out, " c%u(%g %g %g %g)", c, RegFloat(kRegShaderConstantAlu + (256 + c) * 4), RegFloat(kRegShaderConstantAlu + (256 + c) * 4 + 1),
                RegFloat(kRegShaderConstantAlu + (256 + c) * 4 + 2), RegFloat(kRegShaderConstantAlu + (256 + c) * 4 + 3));
        // The rest (c32-c254) where not all zero.
        for (uint32_t c = 32; c < 255; c++)
        {
            uint32_t r = kRegShaderConstantAlu + (256 + c) * 4;
            if (ReadRegister(r) | ReadRegister(r + 1) | ReadRegister(r + 2) | ReadRegister(r + 3))
                fprintf(out, " c%u(%g %g %g %g)", c, RegFloat(r), RegFloat(r + 1), RegFloat(r + 2), RegFloat(r + 3));
        }
        fprintf(out, "\n");
        // Vertex float constants (c0-c255) where not all zero.
        fprintf(out, "  vs constants");
        for (uint32_t c = 0; c < 256; c++)
        {
            uint32_t r = kRegShaderConstantAlu + c * 4;
            if (ReadRegister(r) | ReadRegister(r + 1) | ReadRegister(r + 2) | ReadRegister(r + 3))
                fprintf(out, " c%u(%g %g %g %g)", c, RegFloat(r), RegFloat(r + 1), RegFloat(r + 2), RegFloat(r + 3));
        }
        fprintf(out, "\n");
        // Texture fetch constants of type texture:
        // slot:base:format:signs:exp:size:dimension (t = tiled, p = packed
        // mips):mip levels@mip address:swizzle (x/y/z/w, 0, 1):c<clamp x,
        // y, z> (0 wrap, 1 mirror, 2 clamp, 3 mirror once, 4-7 half
        // border / border variants).
        fprintf(out, "  textures");
        // Every texture that is set: where it is, how large, and how it is read
        for (uint32_t t = 0; t < 32; t++)
        {
            uint32_t w0 = ReadRegister(kRegShaderConstantFetch + t * 6), w1 = ReadRegister(kRegShaderConstantFetch + t * 6 + 1);
            uint32_t w3 = ReadRegister(kRegShaderConstantFetch + t * 6 + 3);
            if ((w0 & 3) != 2 || (w1 & 0xFFFFF000) == 0)
                continue;
            // Take its six numbers apart
            uint32_t words[6];
            for (uint32_t i = 0; i < 6; i++)
                words[i] = ReadRegister(kRegShaderConstantFetch + t * 6 + i);
            texture::FetchConstant fetch = texture::ParseFetchConstant(words);
            char swizzle[5] = {};
            for (uint32_t i = 0; i < 4; i++)
                swizzle[i] = "xyzw01??"[(fetch.swizzle >> (3 * i)) & 7];
            fprintf(out, " %u:%08X:%u:%02X:%d:%ux%u:d%u%s%s:m%u-%u@%08X:%s:c%u%u%u", t, w1 & 0xFFFFF000, w1 & 0x3F, (w0 >> 2) & 0xFF,
                int32_t(w3 << 13) >> 26, fetch.width, fetch.height, fetch.dimension, fetch.tiled ? "t" : "", fetch.packedMips ? "p" : "",
                fetch.mipMin, fetch.mipMax, fetch.mipAddress, swizzle, fetch.clampX, fetch.clampY, fetch.clampZ);
        }
        fprintf(out, "\n");
    }

    // Predicated tiling's bin mask/select (which tile the next draws are for).
    void OnBinState(uint64_t mask, uint64_t select)
    {
        if (FILE* out = Out())
            fprintf(out, "  bin mask %016llX select %016llX\n", (unsigned long long)mask, (unsigned long long)select);
    }

    // A packet the predication skipped (drawn for another tile).
    void OnPredicatedSkip(uint32_t opcode)
    {
        if (FILE* out = Out())
            fprintf(out, "  skipped predicated opcode %02X\n", opcode);
    }

    // Logs the render state register writes worth seeing in a capture
    // (depth, blend, alpha test) and, with H3_CAPTURE_PS_CONST, one pixel
    // shader constant's writes.
    void OnRegisterWrite(uint32_t index, uint32_t value)
    {
        // RB_DEPTHCONTROL..RB_BLENDCONTROL3, RB_ALPHA_REF.
        if ((index >= 0x2200 && index <= 0x220B) || index == 0x210E)
            if (FILE* out = Out())
                fprintf(out, "  reg %04X = %08X\n", index, value);
        // H3_CAPTURE_PS_CONST=<n>: also every write to pixel shader float
        // constant c<n> (which draws set it, which inherit it).
        static const uint32_t psConst = EnvNumber("H3_CAPTURE_PS_CONST", ~0u);
        if (psConst < 256 && (index - (kRegShaderConstantAlu + (256 + psConst) * 4)) < 4)
            if (FILE* out = Out())
            {
                float f;
                memcpy(&f, &value, sizeof(f));
                fprintf(out, "  ps c%u.%c = %g\n", psConst, "xyzw"[index & 3], f);
            }
    }

    // An occlusion query result write (how many samples passed).
    void OnZpd(uint32_t initiator, uint32_t address)
    {
        if (FILE* out = Out())
            fprintf(out, "  zpd (occlusion query report) initiator %08X -> %08X, after %u draws\n", initiator, address, g_draws);
    }

    // The frame ended: closes the capture file once the target frame is done,
    // and starts a requested capture at the next frame.
    void OnSwap(uint32_t frame)
    {
        g_frame = frame;
        if (g_out && g_frame >= TargetFrame())
        {
            fprintf(g_out, "swap (%u draws)\n", g_draws);
            fclose(g_out);
            g_out = nullptr;
            fprintf(stderr, "[gpu] wrote %s (frame %u)\n", CapturePath("gpu_capture.txt").c_str(), TargetFrame());
        }
        // H3_CAPTURE_AT=<frame>[,<frame>...]: the same capture from a
        // script (each frame its own capture folder).
        static const std::vector<uint32_t> captureAt = [] {
            std::vector<uint32_t> frames;
            const char* text = EnvString("H3_CAPTURE_AT");
            for (char* p = const_cast<char*>(text); p && *p;)
            {
                frames.push_back(uint32_t(strtoul(p, &p, 0)));
                if (*p == ',')
                    p++;
                else
                    break;
            }
            return frames;
        }();
        if (std::find(captureAt.begin(), captureAt.end(), frame + 1) != captureAt.end())
        {
            static const bool deep = EnvFlag("H3_CAPTURE_DEEP");  // as F10
            g_requestedDeep = deep;
            g_requested = true;
        }
        if (g_hotkeyFrame && frame == g_hotkeyFrame && !g_requested)
            g_busy = false;
        // A hotkey request: capture the frame starting now, in a new folder.
        if (g_requested.exchange(false) && !g_out)
        {
            g_deep = g_requestedDeep.exchange(false);
            constexpr int kMaxCaptures = 1000;
            for (int n = 1; n < kMaxCaptures; n++)
            {
                char directory[64];
                snprintf(directory, sizeof(directory), "captures/capture_%03d", n);
                if (!std::filesystem::exists(directory))
                {
                    std::filesystem::create_directories(directory);
                    g_hotkeyDirectory = directory;
                    break;
                }
            }
            g_hotkeyFrame = frame + 1;
            fprintf(stderr, "[gpu] capturing frame %u into %s\n", g_hotkeyFrame, g_hotkeyDirectory.c_str());
        }
    }

    // True from F9/F10 until the capture's frame is written.
    bool Busy()
    {
        return g_busy;
    }

    // F9 (deep = F10): asks for a capture of the next frame; the command
    // processor picks the request up at the next swap.
    void RequestCapture(bool deep)
    {
        g_busy = true;
        if (deep)
            g_requestedDeep = true;
        g_requested = true;
    }

    // Asks for a screenshot of the next frame that the game hands over (stored as tag + 1 so
    // 0 can mean "none").
    void RequestSnapshot(uint32_t tag)
    {
        g_snapshotAsked = tag + 1;
    }

    // VdSwap: the request that belongs to the frame being handed over, for its packet (0: none).
    uint32_t TakeSnapshotForPacket()
    {
        return g_snapshotAsked.exchange(0);
    }

    // The command processor has reached that packet: the frame shown next is the one to save.
    void SnapshotFromPacket(uint32_t request)
    {
        if (request != 0)
            g_snapshotRequest = request;
    }

    // The presenting code: takes a pending screenshot request, if any.
    bool TakeSnapshotRequest(uint32_t& tag)
    {
        uint32_t request = g_snapshotRequest.exchange(0);
        tag = request - 1;
        return request != 0;
    }

    // Whether the capture in progress is a deep one (F10).
    bool HotkeyDeep()
    {
        return g_deep;
    }

    // The frame the hotkey capture is for (0: none).
    uint32_t HotkeyFrame()
    {
        return g_hotkeyFrame;
    }

    // The capture's folder (captures/capture_<n>), or "" outside a capture.
    const std::string& HotkeyDirectory()
    {
        return g_hotkeyDirectory;
    }

    // name inside the capture's folder (or as is outside a capture).
    std::string CapturePath(const std::string& name)
    {
        return g_hotkeyDirectory.empty() ? name : g_hotkeyDirectory + "/" + name;
    }
}
