// Writes the values of something that all consoles of a match share (a player, a match, a vehicle) into a packet: only those that have
// changed, and only as many as there is room for. In front of each value a bit says whether it is there.
//
// The three functions behind it: change_writer_begin (which values, and how many bits the rest of the packet needs), then for each value
// change_writer_begin_value and change_writer_end_value. The writer is 52 bytes on the stack; its word at +20 has a bit for each value that
// was really written.
#pragma once

#include "game_function.h"
#include "objects/call_helpers.h"

#include <cstdint>

H3_GAME_FUNCTION(82446EF8, change_writer_begin_value);
H3_GAME_FUNCTION(82446F80, change_writer_end_value);

namespace h3::native::game::change_writer
{
    // Writes one value.
    //   writer: see above; number: which value; name: the address of its name, for the game's own statistics
    //   write: writes the value itself; it is only called if the value has changed
    template <typename Write>
    void WriteValue(PPCContext& ctx, uint8_t* base, uint32_t writer, uint32_t number, uint32_t name, const Write& write)
    {
        if (uint8_t(Call(ctx, base, change_writer_begin_value, writer, number, name)) != 0)
            write();
        // If it didn't fit into the packet, this takes it out again
        Call(ctx, base, change_writer_end_value, writer);
    }
}
