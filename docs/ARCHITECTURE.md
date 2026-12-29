---
title: Architecture
nav_order: 4
---

# Architecture

This document is the map of the project: what the pieces are, how they talk
to each other, and where to start reading. Each source file also starts with
a comment describing its own job.

## Overview

![How the pieces fit together](assets/architecture.svg)

Halo 3 is an Xbox 360 game: PowerPC code (`default.xex`) running on the
360's kernel, talking to the Xenos GPU and the XMA audio hardware. This
project turns the game's PowerPC code into C++ ahead of time (*static
recompilation*) and supplies everything around it on the PC:

```
             build time                               run time
 default.xex ──XenonRecomp──▶ H3RecompLib/ppc/*.cpp ─┐
 (your dump)                  (recompiled game code)  │   links into
                                                      ▼
                                   ┌────────── H3Recomp (the executable) ──────────┐
                                   │ recompiled game code                           │
                                   │   │ calls kernel exports (imports)             │
                                   │   ▼                                            │
                                   │ kernel/  (high-level emulation of the 360 OS)  │
                                   │   │ GPU ring buffer      │ audio frames         │
                                   │   ▼                      ▼                      │
                                   │ gpu/ (Xenos → Vulkan)   apu/ (XAudio, XMA)      │
                                   │   │                      │                      │
                                   │   ▼                      ▼                      │
                                   │ video/window (SDL3)     SDL3 audio              │
                                   └────────────────────────────────────────────────┘
```

None of the game's code or data is in the repository: you supply it in
`private/` (see [Dumping](DUMPING.html)), and everything derived from it
(the recompiled C++, shader caches) stays on your machine.

## Directory layout

| Path | What lives there |
|---|---|
| `H3Recomp/` | The executable: runtime, kernel, GPU, audio, input, window |
| `H3Recomp/kernel/` | The 360 kernel (`xboxkrnl`) and system library (`xam`) exports the game imports, plus threads, kernel objects, file system and module loading |
| `H3Recomp/gpu/` | Xenos GPU: the command processor (reads the game's GPU commands) and the renderer (draws them with SDL_GPU / Vulkan) |
| `H3Recomp/gpu/renderer/` | The renderer's internals, split by job (shaders, pipelines and their background creation, copies, render targets, resolves, textures, draws, memory export, debug dumps); `renderer/internal.h` explains the split |
| `H3Recomp/gpu/shader/` | Xenos shader microcode → GLSL translator |
| `H3Recomp/apu/` | Audio: the XAudio render driver (output) and the XMA hardware decoder |
| `H3Recomp/input/` | XInput emulation from keyboard, mouse and gamepads |
| `H3Recomp/video/` | The SDL window, presentation, event loop |
| `H3Recomp/hooks/` | Hooks on specific game functions: what can't run as recompiled (fibers, XMA registers), the 60 Hz fixes, mouse look, the menu cursor, PC text, FOV and the other PC options |
| `H3Recomp/net/` | System link: the games' datagrams tunnelled through one UDP port (`link.cpp`), under the kernel's virtual sockets (`kernel/xnet.cpp`) |
| `H3Recomp/debug/` | Optional debugging tools (profiler, write watch, tracing) |
| `H3Recomp/config/` | Runtime settings: `settings.h` (the launcher's `settings.ini`, shared with the launcher as the `H3Config` library) and `env.h` (the `H3_*` environment switches) |
| `H3Launcher/` | The Qt launcher: installs the game (runs `h3setup`), edits `settings.ini`, starts the game; draws its menus with the game's own font (`halo_font.h` decodes `font_package.bin`) |
| `H3Native/` | On the branch `native-port`: all functions of Halo 3's own code, rewritten as C++ that people can read ([its guide](https://github.com/george0815/halo-3-recomp/blob/native-port/H3Native/README.md)). One folder for each part of the game (`ai/`, `objects/`, `units/`, `game/`, `interface/`, `render/`, `sound/`, `effects/`, ...), `types/` for names and layouts. They still work on the console's memory layout. `cache/` and `tags/` can already read the map files in the PC's layout. Every function can be switched back to its recompiled original (`H3_ORIGINAL`) and compared with it while the game runs (`H3_LIVE_CHECK`) |
| `H3RecompLib/` | Build glue for the recompiled code: recompiler configs, generated sources (ignored) |
| `tools/` | `h3setup` (the ISO tool, [ISO_TOOL](ISO_TOOL.html)), pipeline scripts (recompile, FFmpeg build), XEX inspector, shader test tool, `h3tags` (cache file lister), `shaders/` (the shipped shader manifest), `films/` (film replay tests), `tagdefs/` (tag layouts from H3EK), release packaging |
| `thirdparty/XenonRecomp/` | The recompiler (submodule, with local patches) |
| `docs/` | This site: guides, this file, the roadmap, the dumping guide |

## How a frame of the game runs

1. **Boot** (`H3Recomp/main.cpp`): read `settings.ini` (written by the
   launcher), reserve the 4 GiB guest address space (`memory.cpp`), open the
   window, start the GPU and XMA workers, load the
   XEX (`kernel/modules.cpp`), then run the game's entry point `_xstart` on
   a thread of its own. The host main thread runs the SDL event loop.
2. **Game code** is the recompiled C++. Every guest function is a C++
   function `sub_XXXXXXXX(PPCContext& ctx, uint8_t* base)`; `ctx` holds the
   PowerPC registers and `base` is the start of guest memory. Guest pointers
   are 32-bit offsets from `base` (`GuestPtr`, `GuestRef` in `memory.h`),
   and guest data is big-endian (`be<T>`).
3. **Kernel calls**: the game imports functions from the 360's kernel. Each
   import is a weak stub in the generated `import_stubs.cpp`; the files in
   `kernel/` override the ones we implement with `PPC_FUNC(__imp__Name)`.
   Unimplemented ones log once and return 0 (`kernel/imports.cpp`).
4. **Threads** created by the game are host threads with guest state (KPCR,
   KTHREAD, stack, TLS; `kernel/thread.cpp`). Kernel objects (events,
   semaphores, mutants, timers, threads) and waits are in
   `kernel/objects.cpp`.
5. **Graphics**: the game's Direct3D library (compiled into the game) writes
   GPU commands (PM4 packets) into a ring buffer in memory.
   `gpu/command_processor.cpp` reads them on its own thread, like the real
   GPU front end: register writes, constant loads, fences, interrupts,
   draws and resolves. Draws and resolves go to the renderer
   (`gpu/renderer.h`, internals in `gpu/renderer/`), which translates shaders
   (`gpu/shader/`), decodes textures from guest memory (`gpu/texture.cpp`),
   and renders with SDL_GPU. On a swap the finished frame is handed to the
   window (`video/window.cpp`).
6. **Audio**: the game mixes audio itself and hands 5.1 frames to the
   XAudio render driver (`apu/audio_system.cpp`), which sends them to SDL.
   Compressed sounds and music are XMA: the game fills in hardware decoder
   contexts and the XMA decoder (`apu/xma_decoder.cpp`) decodes them with
   FFmpeg (built by `tools/build_ffmpeg.sh`).
7. **Input**: XInput calls read the state that `input/input.cpp` builds from
   SDL keyboard, mouse and gamepad events.

## Key concepts

- **Guest memory**: one 4 GiB host reservation. The 360's physical memory
  is visible at three addresses (0xA0000000, 0xC0000000, 0xE0000000); all
  three are mapped onto the same host memory (`memory.cpp`).
- **Big-endian**: the 360 is big-endian, x86 is little-endian. Anything read
  from guest memory as a multi-byte value goes through `be<T>` or a byte
  swap.
- **High-level emulation**: the kernel and hardware are not emulated at the
  register level; instead their behaviour as seen by the game is
  reimplemented (with Xenia's source as the reference).
- **Hooks**: when the recompiled version of a game function can't work on
  the PC (fibers that switch stacks, MMIO register writes), a host function
  replaces it (`hooks/`).
- **EDRAM**: Xenos renders into 10 MB of embedded memory, then *resolves*
  (copies) results to main memory. The renderer keeps render targets as host
  textures and resolves into host textures standing in for guest memory.
- **EDRAM aliasing**: the same EDRAM is drawn to in different formats.
  Halo rewrites its depth buffer by drawing depth bytes as color (and the
  stencil byte as red) at the depth buffer's base; the renderer turns those
  draws back into depth/stencil (`gpu/renderer/copy.cpp`), undoing the
  swapped 40-sample halves of EDRAM depth tiles.
- **Draw data**: draws are queued and recorded together when the render
  targets change (a *flush*, `gpu/renderer/draw.cpp`). Each draw's vertex
  data, converted indices and float constants are written straight into
  the frame's mapped upload buffers (`UploadStream`), and each flush
  uploads its part; vertex ranges that stay the same from frame to frame
  live in a resident buffer instead and are uploaded only when they
  change. Shaders read vertex data as storage buffers, and
  float constants from a per-flush storage buffer: the draw's first
  instance indexes a header with its vertex and pixel shader constant
  bases. Shaders without relative constant addressing get their constants
  renumbered densely (`ShaderInfo::compactConstants`).
- **Memory export**: vertex shaders can write guest memory (Halo's GPU
  particles, occlusion tests, water). They also run as compute shaders whose
  writes come back to guest memory a frame or two later
  (`gpu/renderer/memexport.cpp`). Independent dispatches are recorded in
  batches: one at a time, the ~120 tiny dispatches a frame cost ~9 ms of
  GPU time in pipeline drains.
- **Tessellation**: Halo's water is drawn as tessellated triangle patches;
  with no tessellator in SDL_GPU each patch becomes a uniform grid in the
  vertex shader (`kVertexMain` in `gpu/shader/translator.cpp`).
- **Shader cache**: each translated shader is compiled to SPIR-V once and
  kept in `shadercache/` (named by a hash of its GLSL), with
  `pipelines.txt`, the shaders and pipeline states this PC has used, which
  a background warm-up rebuilds at start (`gpu/renderer/pipelines.cpp`).
  The installer fills it ahead of the first start: every shader in the
  player's maps, plus the variants the game makes when it binds a shader,
  rebuilt from a shipped manifest of the changed bits
  (`gpu/renderer/precompile.cpp`, `assets/shaders/`).
- **Render scale**: render targets and resolved textures are
  `g_renderScale` times the guest's size (`gpu/renderer/internal.h`);
  everything that addresses them in guest pixels multiplies by it, shaders
  divide texture sizes by it (`xe_texture_scale`), and CPU write-backs are
  scaled down first.

## Debugging

Most tools are switched on with environment variables; the
[Debugging](debugging.html) page lists them all (`H3_GPU_CAPTURE`,
`H3_DUMP_FRAME`, `H3_LOG_FPS`, `H3_PROFILE`, `H3_WATCH_WRITES`,
`H3_AUDIO_DUMP`, ...), along with the switches that turn each fix off.

Performance ideas that haven't been tried yet are marked `// PERF:` in the
source.

## Where to start reading

1. `H3Recomp/main.cpp`: boot order.
2. `H3Recomp/memory.h`: guest memory and how guest pointers work.
3. `H3Recomp/kernel/xboxkrnl.cpp` and `kernel/imports.cpp`: how kernel
   exports are written.
4. `H3Recomp/gpu/command_processor.h` then `gpu/renderer.h`: the graphics
   pipeline.
5. `docs/ROADMAP.md`: what's done and what's next.
6. [Contributing](contributing.html): the conventions, and recipes for the
   common changes (a setting, a hook, a kernel call).
