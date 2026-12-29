// The terminals: the hidden screens in the campaign that tell a story. Each has a number, 1 to 7.
//
// These functions read the terminal's definition ("tag") from the copy that this project has unpacked into C++
// structures. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    constexpr uint32_t kPlayersGlobalsTerminalMask = 212;  // s16: a bit per terminal number - 1
    constexpr uint32_t kTerminalReals = 0x82024820;        // read-only real[7], one per terminal

    // The terminal number of a terminal object's definition, or nothing.
    std::optional<int32_t> TerminalNumber(const PPCContext& ctx, uint32_t object)
    {
        uint32_t definition = objects::ObjectDefinition(ctx, object);
        const host::device_terminal_tag* terminal =
            h3::native::tags::TagBySlotOf<host::device_terminal_tag>(definition & 0xFFFF);
        if (!terminal)
            return std::nullopt;
        return int32_t(terminal->device_terminal.terminal_number);
    }
}

// Whether the players haven't read a terminal yet.
//   In:  r3 terminal
//   Out: r3 = 1 or 0
// (name from the likely use of the set of bits at +212 of the players globals)
H3_REPLACE_INT(82365E38, terminal_is_unread, {
    std::optional<int32_t> number = TerminalNumber(ctx, ctx.r3.u32);
    if (!number)
        return std::nullopt;
    int32_t mask = objects::LoadS16(objects::TlsSlot(ctx, tls::kPlayersGlobals) + kPlayersGlobalsTerminalMask);
    // One bit for each terminal, beginning with number 1
    uint32_t bit = objects::ShiftBit(uint32_t(*number - 1));
    return (bit & uint32_t(mask)) == 0 ? 1u : 0u;
})

// Gives a number from a table with one entry for each of the seven terminals: 1.64, 3.68, 1.82, 5.53, 4.43, 15.76 and 1.82. What
// it is
// for isn't known.
//   In:  r3 {+6792 the terminal}
//   Out: f1 = the number
// (name unconfirmed)
H3_REPLACE_FLOAT(82495F20, terminal_get_number_real, {
    uint32_t object = objects::Load32(ctx.r3.u32 + 6792);
    std::optional<int32_t> number = TerminalNumber(ctx, object);
    if (!number)
        return std::nullopt;
    int32_t index = *number - 1;
    // Outside of 1 to 7 take the first
    if (index < 0 || index >= 7)
        index = 0;
    return objects::LoadFloat(kTerminalReals + uint32_t(index) * 4);
})

#endif
