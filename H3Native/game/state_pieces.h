// Memory for the parts of the game's state.
//
// The program keeps its changing state in four blocks of memory (see vars::kHeldStates). Each part of the game asks for a piece of one of them
// when the program starts. A thread that wants to use a block opens it as a whole: then it sees the block at an address of its own, and for
// each piece a function is called that notes in the thread's list of addresses (tls::) where the piece lies for this thread. So several
// threads can use the state at different times, and it can be saved and loaded in one go.

#pragma once

#include "game/game_state_layout.h"
#include "game_function.h"
#include "objects/call_helpers.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(821D5BE0, shared_buffer_add_part);
H3_GAME_FUNCTION(821EC830, data_array_connect);

namespace h3::native::game::state_pieces
{
    // One of the four blocks: its list of pieces, where each of them begins in the block (24 bytes for each piece), and where in the thread's
    // list of addresses the block's own address is
    struct StateBlock
    {
        uint32_t pieces, places, ofThread;
    };
    inline constexpr StateBlock kSharedBlock = {vars::kSharedStatePart, vars::kSharedStatePlaces, tls::kSharedState};
    inline constexpr StateBlock kDrawBlock = {vars::kDrawStatePart, vars::kDrawStatePlaces, tls::kDrawState};
    inline constexpr StateBlock kGameBlock = {vars::kMappingStatePart, vars::kMappingStatePlaces, tls::kGameState};
    inline constexpr StateBlock kDecalBlock = {0x8294D724, 0x8294D7A0, tls::kDecalState};

    inline constexpr uint32_t kNoSecondName = 0x820009C0;  // an empty text

    // Where this thread sees a piece
    inline uint32_t PlaceOfPiece(const PPCContext& ctx, const StateBlock& block, uint32_t piece)
    {
        constexpr uint32_t kPieceBytes = 24;
        return objects::Load32(block.places + piece * kPieceBytes) + objects::TlsSlot(ctx, block.ofThread);
    }

    // Tells the owner of a piece {.., +4 which piece it is, +8 which thread has asked for it}
    inline void NotePiece(const PPCContext& ctx, uint32_t owner, uint32_t piece)
    {
        objects::call_helpers::Store32(owner + 4, piece);
        objects::call_helpers::Store32(owner + 8, objects::TlsSlot(ctx, tls::kThreadIndex));
    }

    // Takes a piece for a table (see cseries/data_array.cpp), and connects the table with it. This thread has the block open already, so that
    // is done here; for each thread that opens the block later, onOpen does the same.
    //   table: where in the thread's list the table's address is; onOpen: the address of a function (see game_state_connect.cpp)
    // Gives where this thread sees the piece
    inline uint32_t TakeStateTable(PPCContext& ctx, uint8_t* base, const StateBlock& block, uint32_t owner, uint32_t name, uint32_t bytes,
        uint32_t table, uint32_t onOpen)
    {
        const uint32_t piece = Call(ctx, base, shared_buffer_add_part, block.pieces, name, kNoSecondName, bytes, 0u, onOpen, 0u, 0u);
        Call(ctx, base, data_array_connect, objects::Load32(ctx.r13.u32) + table, PlaceOfPiece(ctx, block, piece));
        NotePiece(ctx, owner, piece);
        return PlaceOfPiece(ctx, block, piece);
    }

    // The same for memory that isn't a table: only its address is noted in the thread's list.
    //   secondName: a text; alignment: the piece begins at a multiple of this power of two; onMerge and onClear: two more functions, or 0
    inline uint32_t TakeStatePiece(PPCContext& ctx, uint8_t* base, const StateBlock& block, uint32_t owner, uint32_t name, uint32_t secondName,
        uint32_t bytes, uint32_t slot, uint32_t onOpen, uint32_t alignment = 0, uint32_t onMerge = 0,
        uint32_t onClear = 0)
    {
        const uint32_t piece = Call(ctx, base, shared_buffer_add_part, block.pieces, name, secondName, bytes, alignment, onOpen, onMerge, onClear);
        objects::call_helpers::Store32(objects::Load32(ctx.r13.u32) + slot, PlaceOfPiece(ctx, block, piece));
        NotePiece(ctx, owner, piece);
        return PlaceOfPiece(ctx, block, piece);
    }
}
