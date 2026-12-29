// What the commands of the level scripts have in common.
//
// Halo's levels have scripts in a small language of their own ("HaloScript"): "make these enemies", "close that door", "is somebody in this
// area?". Each command of the language is one function of the game. They all look alike:
//
//   In:  r3 the command's number in the table of all commands; r4 the "thread" that runs the script; r5 1 when the command begins
//   Out: r3 is a leftover, which nobody uses
//
//   1. ScriptArguments gives the address of what the script has written behind the command: 4 bytes for each value. It gives 0 as long
//      as the thread still has to work them out; then the command is called again later.
//   2. The command does its work, mostly by calling one other function.
//   3. Answer gives a value back to the script, and lets it go on. Commands without a value answer with 0.
//
// Two groups of commands are for characters: "cs_.." is for the character that runs the script itself (a "command script"), "vs_.." for
// characters that a script has reserved for a scene.
#pragma once

#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return_value

namespace h3::native::scripts
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Written as the time when a thread goes on: it waits until its characters have done what they were told
    constexpr uint32_t kWaitsForCharacters = 0xFFFFFFFD;

    // Gives a value back to the script, which then goes on
    inline uint32_t Answer(PPCContext& ctx, uint8_t* base, uint32_t thread, uint32_t value)
    {
        return Call(ctx, base, sub_820AB8A0, thread, value);
    }

    // Values that are smaller than 4 bytes are at the beginning of the 4 bytes that a script gets
    inline uint32_t FlagAsWord(uint32_t flag) { return flag << 24; }
    inline uint32_t ShortAsWord(uint32_t number) { return number << 16; }
    inline uint32_t RealAsWord(double number) { return std::bit_cast<uint32_t>(float(number)); }

    // The data of a thread that runs a script {.., +8 when it goes on, .., +32 for which characters, ..}
    inline uint32_t ThreadData(const PPCContext& ctx, uint32_t thread) { return TlsElement(ctx, 108, thread, 1316); }

    // The data of a command script that a character runs {.., +36 what it is told to do, 44 bytes for each command, ..}
    inline uint32_t CommandScript(const PPCContext& ctx, uint32_t script) { return TlsElement(ctx, 148, script, 392); }
}
