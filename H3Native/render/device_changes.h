// What several functions do before they let the graphics chip draw: send it everything that has changed, and the command to draw.
//
//   using namespace h3::native::render;   inside an anonymous namespace of the .cpp file
//
// The game keeps a copy of all the chip's settings in its own memory (the "device"). When it changes one, it only sets a bit. The bits
// are in five groups of 64: +0 and +8 rows of numbers for the shaders (the small programs of the chip), +16 shaders, depths and colors,
// +24 textures, +32 the rest.

#pragma once

#include "objects/call_helpers.h"

#include <cstdint>
#include <initializer_list>

PPC_EXTERN_FUNC(sub_8214EEA0);  // device_write_register_groups
PPC_EXTERN_FUNC(sub_8214F000);  // device_send_shaders
PPC_EXTERN_FUNC(sub_8214FC08);  // device_write_changed_registers
PPC_EXTERN_FUNC(sub_8214FCC8);  // device_send_texture_settings
PPC_EXTERN_FUNC(sub_8214FE28);  // device_send_extra_constants
PPC_EXTERN_FUNC(sub_82169B30);  // device_send_depth_settings
PPC_EXTERN_FUNC(sub_825A3B00);

namespace h3::native::render
{
    namespace helpers = h3::native::objects::call_helpers;

    // Sends those of `number` settings that have changed.
    //   changed: one bit for each setting, the last one at bit `lowest`; command: the first one's number for the chip;
    //   values: where the settings begin in the device. True if there were any
    inline bool SendChanged(PPCContext& ctx, uint8_t* base, uint32_t device, uint64_t changed, uint32_t lowest, uint32_t number,
                            uint32_t command, uint32_t values)
    {
        // The called function wants the bits at the top of the register
        const uint64_t bits = (changed >> lowest) << (64 - number);
        if (bits == 0)
            return false;
        Call(ctx, base, sub_8214FC08, device, Whole{bits}, command, device + values);
        return true;
    }

    // The five groups of bits
    struct DeviceChanges
    {
        uint64_t vertexRows, pixelRows, settings, textures, rest;
    };
    inline DeviceChanges AllChanges(uint32_t device)
    {
        using namespace helpers;
        return {Load64(device), Load64(device + 8), Load64(device + 16), Load64(device + 24), Load64(device + 32)};
    }

    // Sends these changes. Where there were some, no bit of that group stays
    inline void SendChanges(PPCContext& ctx, uint8_t* base, uint32_t device, const DeviceChanges& changes)
    {
        using namespace helpers;
        constexpr uint32_t kVertexNumbers = 16384, kPixelNumbers = 17408;
        constexpr uint64_t kShaderBits = 0x001E0000, kNoLongerValid = 0xFFFFFFFFFF000000;
        const auto [vertexRows, pixelRows, settingsBefore, textures, rest] = changes;
        uint64_t settings = settingsBefore;
        if (vertexRows != 0)
        {
            Call(ctx, base, sub_8214EEA0, device, Whole{vertexRows}, kVertexNumbers, device + 1920);
            Store64(device, 0);
        }
        if (pixelRows != 0)
        {
            Call(ctx, base, sub_8214EEA0, device, Whole{pixelRows}, kPixelNumbers, device + 6016);
            Store64(device + 8, 0);
        }
        if (settings != 0)
        {
            // Sending the shaders can change more settings
            if ((settings & kShaderBits) != 0)
            {
                Call(ctx, base, sub_8214F000, device, Whole{settings});
                settings = ctx.r3.u64;
            }
            // Some of the depth's settings need something special (+40 says which)
            if ((Load64(device + 40) & settings) != 0)
            {
                Call(ctx, base, sub_82169B30, device, Whole{settings}, objects::Load32(device + 10560));
                settings = ctx.r3.u64;
            }
            SendChanged(ctx, base, device, settings, 0, 12, 8704, 10548);
            SendChanged(ctx, base, device, settings, 12, 5, 8576, 10528);
            SendChanged(ctx, base, device, settings, 42, 16, 8192, 10368);
            SendChanged(ctx, base, device, settings, 21, 21, 8448, 10444);
            Store64(device + 16, 0);
        }
        if (textures != 0)
        {
            if (uint32_t(textures) != 0)
                Call(ctx, base, sub_8214FCC8, device, Whole{textures << 32});
            SendChanged(ctx, base, device, textures, 34, 21, 8832, 10596);
            Store64(device + 24, 0);
        }
        if (rest != 0)
        {
            SendChanged(ctx, base, device, rest, 0, 38, 8960, 10680);
            SendChanged(ctx, base, device, rest, 38, 8, 9088, 10832);
            if (const uint64_t rows = (rest >> 49 & 63) << 58; rows != 0)
                Call(ctx, base, sub_8214FE28, device, Whole{rows});
            if ((rest >> 56 & 1) != 0)
                Call(ctx, base, sub_8214FC08, device, Whole{kNoLongerValid}, 18688u, device + 10112);
            Store64(device + 32, 0);
        }
    }

    // Sends everything that has changed since the last time, and clears the bits
    inline void SendAllChanges(PPCContext& ctx, uint8_t* base, uint32_t device)
    {
        SendChanges(ctx, base, device, AllChanges(device));
    }

    // A word of a drawing command: may the chip skip what is hidden? (+12179: how many settings speak against it)
    inline uint32_t SkipWord(uint32_t device)
    {
        const uint32_t against = objects::Load8(device + 12179);
        return (objects::Load8(device + 12114 + against) | (against != 0 ? 0x100u : 0u)) & ~0xC0u;
    }

    // Does the chip have to write down whether anything of what it draws was visible? The game remembers where these commands are, to
    // leave them out in the next pass if nothing was
    inline bool NotesVisible(uint32_t device) { return (objects::Load8(device + 10940) & 1) != 0; }

    // Takes a new note {where the command is, +4 the chip's answer} from the device's list. at: the last word before the command
    inline uint32_t TakeNote(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t at)
    {
        constexpr uint32_t kNotes = 13232, kNoteSize = 16;  // {.., +8 the next free note, +12 their end}
        uint32_t note = objects::Load32(device + kNotes + 8);
        if (note + kNoteSize > objects::Load32(device + kNotes + 12))
            note = Call(ctx, base, sub_825A3B00, device + kNotes);
        helpers::Store32(note, at);
        helpers::Store32(device + kNotes + 8, note + kNoteSize);
        return note;
    }

    inline constexpr uint32_t kSetPieces = 0xC0006000, kAllPieces = 0xFFFFFFFF, kFirstPiece = 0x80000000;  // for which parts of the picture
    inline constexpr uint32_t kWriteAddress = 0xC0015A01, kWriteNote = 0xC0004601;

    // Writes words behind the last one, at `at`, and gives where that is now
    inline uint32_t PutWords(uint32_t at, std::initializer_list<uint32_t> words)
    {
        for (const uint32_t word : words)
            helpers::Store32(at += 4, word);
        return at;
    }
    // The commands behind what has a note: write the answer into it
    inline uint32_t PutNoteEnd(uint32_t at, uint32_t note)
    {
        return PutWords(at, {kSetPieces, kFirstPiece, kWriteAddress, 26, helpers::ChipPlace(note + 4) | 1, kWriteNote, 25});
    }

    // Writes a command that draws, with a note around it if there has to be one
    inline uint32_t PutDrawCommand(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t at, std::initializer_list<uint32_t> command)
    {
        if (!NotesVisible(device))
            return PutWords(at, command);
        const uint32_t note = TakeNote(ctx, base, device, at);
        return PutNoteEnd(PutWords(PutWords(at, {kSetPieces, kAllPieces}), command), note);
    }

    // Writes the command to draw some corners behind the last command, at `at`, and gives where that is now.
    //   shape: what the corners form; result: what the original leaves in r3
    inline uint32_t PutDraw(PPCContext& ctx, uint8_t* base, uint32_t device, uint32_t at, uint32_t shape, uint32_t corners,
                            uint32_t& result)
    {
        constexpr uint32_t kDraw = 0xC0012201, kInOrder = 0x80;  // "in order": there is no list that says which corners to take
        if (NotesVisible(device))
            result = kFirstPiece;
        return PutDrawCommand(ctx, base, device, at, {kDraw, SkipWord(device), corners << 16 | (shape & 63) | kInOrder});
    }
}
