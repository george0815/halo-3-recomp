// The stores in which the graphics chip moves particles, trails and beams of light on its own: which values each one holds, how they are
// described to the chip, and their part of a saved game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82145C50, graphics_resource_lock_all);
H3_GAME_FUNCTION(82145FA0, vertex_buffer_unlock_memory);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82447C70, table2d_get_element);
H3_GAME_FUNCTION(824491C8, vertex_buffer_describe);
H3_GAME_FUNCTION(8245A2D0, corner_buffer_make);
H3_GAME_FUNCTION(8245F2E0, shader_tables_choose);
H3_GAME_FUNCTION(8245F390, particle_state_layout_construct);
H3_GAME_FUNCTION(8245FE40, particle_gpu_tables_make);
H3_GAME_FUNCTION(82460108, particle_shaders_choose);
H3_GAME_FUNCTION(82460210, effect_shader_find);
H3_GAME_FUNCTION(82460408, particle_constants_find);
H3_GAME_FUNCTION(82461070, contrail_tables_choose);
H3_GAME_FUNCTION(82461120, trail_state_layout_construct);
H3_GAME_FUNCTION(82462118, trail_gpu_tables_make);
H3_GAME_FUNCTION(824623E0, trail_shaders_choose);
H3_GAME_FUNCTION(82462640, trail_constants_find);
H3_GAME_FUNCTION(824640E0, light_volume_constants_find);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kTrailConstantNeeds = 0x82024C70;
    constexpr uint32_t kTrailConstantNames = 0x82024C80;
    constexpr uint32_t kParticleConstantNeeds = 0x82024CD0;
    constexpr uint32_t kParticleConstantNames = 0x82024CE4;
    constexpr uint32_t kStoreKind1 = 0x8204B89C;  // the functions of each kind of store
    constexpr uint32_t kStoreKind2 = 0x8204B8B0;
    constexpr uint32_t kStoreKind3 = 0x8204B8C4;
    constexpr uint32_t kStoreKind4 = 0x8204B8D8;
    constexpr uint32_t kStoreKind5 = 0x8204B8EC;
    constexpr uint32_t kStoreKind6 = 0x8204B900;
    constexpr uint32_t kStoreKind7 = 0x8204B914;
    constexpr uint32_t kStoreKind8 = 0x8204B928;
    constexpr uint32_t kParticleShader = 0x827BE7F8;
    constexpr uint32_t kParticleShaderNumber = 0x827BE820;
    constexpr uint32_t kParticleConstants = 0x827BE828;
    constexpr uint32_t kParticleWay = 0x827BE880;
    constexpr uint32_t kParticleShader2 = 0x827BE884;
    constexpr uint32_t kTrailShader = 0x827BE9E0;
    constexpr uint32_t kTrailShaderNumber = 0x827BEA08;
    constexpr uint32_t kTrailWay = 0x827BEA5C;
    constexpr uint32_t kTrailShader2 = 0x827BEA60;
    constexpr uint32_t kLightShaderNumber = 0x827BF420;
    constexpr uint32_t kLightConstants = 0x827BF428;
    constexpr uint32_t kLightWay = 0x827BF48C;
    constexpr uint32_t kLightShader = 0x827BF490;

    // One of the stores that hold the state of particles or trails on the graphics chip: the functions for its kind of numbers, and which value
    // it holds, counted in two steps: the group, and the place in the group
    struct StoreOfState
    {
        uint32_t functions, group, place;
    };

    // Fills in the list of the stores: {where the list begins, +4 the address of each store, .., the stores, 40 bytes each}
    template <uint32_t count>
    void DescribeStores(uint32_t layout, uint32_t storesOffset, const StoreOfState (&stores)[count])
    {
        Store32(layout, layout + 4);
        for (uint32_t index = 0; index < count; ++index)
        {
            const uint32_t at = layout + storesOffset + index * 40;
            Store32(at, stores[index].functions);
            Store32(at + 4, stores[index].group);
            Store32(at + 8, stores[index].place);
            Store32(layout + 4 + index * 4, at);
        }
    }

    // One buffer: {.., +1 (byte) how large an entry is, +2 (2 bytes) how many entries, +4 the buffer, .., +40 where it lies in the memory, +44 to
    // +52 for its size}. Makes it, and notes where it lies
    void MakeStoreBuffer(PPCContext& ctx, uint8_t* base, uint32_t head)
    {
        Call(ctx, base, corner_buffer_make, head, Load32(head + 44), Load32(head + 52) * Load32(head + 48));
        // Without a graphics device, or without entries, there is nothing
        const auto HasMemory = [&] { return Load32(kGraphicsDevice) != 0 && Load16(head + 2) != 0; };
        // Only a thread that draws has to lock the memory first
        const auto Draws = [&] { return TlsSlot(ctx, tls::kDrawState) != 0; };
        uint32_t memory = 0;
        if (HasMemory())
        {
            const uint32_t count = Load16(head + 2), buffer = Load32(head + 4);
            memory = Draws() ? Call(ctx, base, graphics_resource_lock_all, buffer, 0u, Load8(head + 1) * count, 0u) : Load32(buffer + 24) & ~3u;
        }
        Store32(head + 40, memory);
        // Let the graphics chip use it again
        if (HasMemory() && Draws())
            Call(ctx, base, vertex_buffer_unlock_memory, Load32(head + 4));
    }
    // Finds for each constant of a shader the place where it goes.
    //   constants: {the list of the shader, .., +12 (byte) whether any is needed, .., +16 for each constant {2 words that say where it goes, +8
    // (byte)
    //   whether it is needed}}; list: the constants that the shader has {how many, +4 {name, the place} ..}
    void FindConstants(uint32_t constants, uint32_t list, uint32_t names, uint32_t needs, uint32_t count)
    {
        constexpr uint32_t kConstantBytes = 12, kKnownBytes = 8;
        Store32(constants, list);
        for (uint32_t constant = 0; constant < count; ++constant)
        {
            const uint32_t entry = constants + 16 + constant * kConstantBytes, shaderList = Load32(constants), knownCount = Load32(shaderList);
            // Look for its name in the shader
            for (uint32_t i = 0; int32_t(i) < int32_t(knownCount); ++i)
            {
                const uint32_t known = Load32(shaderList + 4) + i * kKnownBytes;
                if (Load32(known) == Load32(names + constant * 4))
                {
                    Copy(entry, known, kKnownBytes);
                    break;
                }
            }
            // Must it be there? And is there any that must?
            const uint32_t isNeeded = Load8(needs + constant);
            Store8(entry + 8, isNeeded);
            Store8(constants + 12, Load8(constants + 12) != 0 || isNeeded != 0 ? 1 : 0);
        }
    }
}

// Sets up the list that says which eleven stores the state of a particle consists of, and which kind of numbers each holds.
//   In:  r3 layout: filled in here
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(8245F390, particle_state_layout_construct, {
    static constexpr StoreOfState kStores[11] = {{kStoreKind1, 0, 1}, {kStoreKind2, 0, 2}, {kStoreKind3, 0, 3}, {kStoreKind3, 0, 4},
        {kStoreKind3, 3, 2}, {kStoreKind2, 3, 3}, {kStoreKind6, 3, 4}, {kStoreKind5, 3, 5}, {kStoreKind8, 4, 1}, {kStoreKind7, 8, 0},
        {kStoreKind7, 8, 1}};
    DescribeStores(ctx.r3.u32, 400, kStores);
    return ctx.r3.u32;
})

// Finds the shaders with which the graphics chip moves and draws particles, and their constants.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245F5B8, particle_shaders_find, {
    GuestFrame frame(ctx, base, 16);
    // First which shaders this kind of graphics needs, then the one that moves the particles
    Call(ctx, base, particle_shaders_choose);
    Call(ctx, base, effect_shader_find, kParticleShader);
    // All shaders of the game are in one list of the "rasterizer globals", 32 bytes each
    const uint32_t rasterizerTag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t shaders = Load32(rasterizerData + 60);
    const uint32_t shaderNumber = Load32(kParticleShaderNumber);
    const uint32_t shaderOffset = shaderNumber << 5;
    const uint32_t shaderEntry = shaderOffset + shaders;
    Store32(kParticleUpdateEntry, shaderEntry);
    // +12 is the shader's tag. It has a table of programs, by the way the corners are given; the constants begin at +40
    const uint32_t element = Call(ctx, base, table2d_get_element, TagData(Load32(shaderEntry + 12)), Load32(kParticleWay), 0u);
    const uint32_t constants = element == 0 ? 0 : element + 40;
    // Where each constant goes
    Call(ctx, base, particle_constants_find, kParticleConstants, constants);
    // And the one that draws them
    Call(ctx, base, effect_shader_find, kParticleShader2);
    return kParticleShader2;
})

// Gives the number 1713062. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC30, number_get_1713062, {
    return 0x1A23A6;
})

// Gives the number 1712992. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC40, number_get_1712992, {
    return 0x1A2360;
})

// Gives the number 1712218. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC58, number_get_1712218, {
    return 0x1A205A;
})

// Gives the number 2892377. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC68, number_get_2892377, {
    return 0x2C2259;
})

// Gives the number 2891865. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC78, number_get_2891865, {
    return 0x2C2059;
})

// Gives the number 2892639. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC88, number_get_2892639, {
    return 0x2C235F;
})

// Gives the number 1583238. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FC98, number_get_1583238, {
    return 0x182886;
})

// Gives the number 17. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FCA8, number_get_17, {
    return 17;
})

// Gives the number 2761095. Several lists of functions use it, for sizes and the like.
//   Out: r3 = the number
H3_REPLACE_INT(8245FCB0, number_get_2761095, {
    return 0x2A2187;
})

// Connects the list of the particle systems that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8245FCC0, particle_gpu_systems_connect_memory, {
    constexpr uint32_t kGameStateConnectTls420 = 0x8245F250;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticleGpu, kGameStateConnectTls420);
})

// Gives back the part of the memory that a saved game keeps for the list of the particle systems that the graphics chip moves.
//   In:  r3 part: +4 its number
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245FD60, particle_gpu_systems_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kParticleGpu + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Connects the list of the rows of particles that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8245FD80, particle_gpu_rows_connect_memory, {
    constexpr uint32_t kGameStateConnectTls464 = 0x8245F2C8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kParticleGpuRows, kGameStateConnectTls464);
})

// Gives back the part of the memory that a saved game keeps for the list of the rows of particles that the graphics chip moves.
//   In:  r3 part: +4 its number
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8245FE20, particle_gpu_rows_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kParticleGpuRows + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Takes a piece of the memory for drawing for the tables of the particles that the graphics chip moves.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8245FE40, particle_gpu_tables_make, {
    constexpr uint32_t kShaderTablesChoose = 0x8245F2E0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kDrawBlock.pieces, name, secondName, bytes, alignment, kShaderTablesChoose, 0u,
        0u);
    // Let the tables be used from now on
    Call(ctx, base, shader_tables_choose, PlaceOfPiece(ctx, kDrawBlock, piece));
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kDrawBlock, piece);
})

// Makes the part of the memory that a saved game keeps for the tables of the particles that the graphics chip moves, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(8245FEC8, particle_gpu_tables_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, particle_gpu_tables_make, part, kind, kPlace, size, 0u);
})

// Makes the buffers in which the graphics chip keeps the state of particles, and those from which it reads new ones.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8245FEE0, particle_buffers_make, {
    constexpr uint32_t kStores = 0x8313D470, kStoreCount = 2, kStoreBytes = 1072, kNewOnes = 60;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kStoreCount; ++i)
    {
        // First the buffer for the state, then the one with the new particles
        const uint32_t store = kStores + i * kStoreBytes;
        MakeStoreBuffer(ctx, base, store);
        MakeStoreBuffer(ctx, base, store + kNewOnes);
    }
    return 0;
})

// Sets up the description of the stores for particles: their state, and the numbers of those that are new.
//   In:  r3 state: filled in here
//   Out: r3 = the same as r3 before
// (name unconfirmed)
H3_REPLACE_INT(82460078, particle_state_construct, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, particle_state_layout_construct, state);
    // Two stores: the one at +896 says of which kind it is (4), how many numbers it has and how it is counted
    Store32(state + 848, state + 852);
    Store32(state + 896, kStoreKind4);
    Store32(state + 904, 1);
    Store32(state + 900, 3);
    // The list of their addresses has only one entry
    const uint32_t numbers = state + 896;
    Store32(state + 852, numbers);
    // Which register of the shader each of them takes (16 and 17), and for how many particles (576)
    Store32(state + 988, 16);
    Store32(state + 992, 576);
    Store32(state + 996, 1);
    Store32(state + 1048, 17);
    Store32(state + 1052, 576);
    Store32(state + 1056, 1);
    return state;
})

// Finds the shader for an effect that the graphics chip computes, and its constants.
//   In:  r3 shader: +0 its number; +4 its entry and +8 its constants go here
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82460210, effect_shader_find, {
    const uint32_t shader = ctx.r3.u32;
    // All shaders of the game are in one list of the "rasterizer globals", 32 bytes each
    const uint32_t rasterizerTag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t number = Load32(shader);
    const uint32_t shaders = Load32(rasterizerData + 60);
    const uint32_t entryOffset = number << 5;
    const uint32_t entry = entryOffset + shaders;
    Store32(shader + 4, entry + 16);
    const uint32_t definition = TagData(Load32(entry + 28));
    uint32_t constants = 0;
    // Has it a program at all?
    if (int32_t(Load32(definition + 4)) > 0)
    {
        // The tag has a list of ways (2 bytes each: the first program and how many) and a list of programs (80 bytes each)
        const uint32_t ways = Load32(definition + 8);
        if (Load8(ways + 1) != 0)
        {
            const uint32_t programNumber = Load8(ways);
            const uint32_t programs = Load32(definition + 24);
            const uint32_t fourTimes = std::rotl(programNumber, 2);
            const uint32_t fiveTimes = programNumber + fourTimes;
            const uint32_t programOffset = fiveTimes << 4;
            const uint32_t program = programOffset + programs;
            constants = program == 0 ? 0 : program + 40;
        }
    }
    Store32(shader + 8, constants);
    return ctx.r3.u32;
})

// Finds for each of the six constants of the particle shader the place where it goes.
//   In:  r3 constants: +0 the list of the shader, +12 whether any is needed; the places go to +16
//        r4 list: the constants that the shader has, with their names
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82460408, particle_constants_find, {
    constexpr uint32_t kConstants = 6;
    FindConstants(ctx.r3.u32, ctx.r4.u32, kParticleConstantNames, kParticleConstantNeeds, kConstants);
    return 0;
})

// Notes how many steps a store and its row have, 16 values for each.
//   In:  r3 store
//        r4 valueCount
//        r5 rowValueCount
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(824604E0, gpu_store_set_steps_16, {
    const uint32_t store = ctx.r3.u32, valueCount = ctx.r4.u32, rowValueCount = ctx.r5.u32;
    Store32(store + 32, valueCount >> 4);
    Store32(store + 36, rowValueCount >> 4);
    return ctx.r3.u32;
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824604F8, gpu_store_describe_kind1, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        7u, 38u, 2u);
})

// Notes how many steps a store and its row have, 8 values for each.
//   In:  r3 store
//        r4 valueCount
//        r5 rowValueCount
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(82460528, gpu_store_set_steps_8, {
    const uint32_t store = ctx.r3.u32, valueCount = ctx.r4.u32, rowValueCount = ctx.r5.u32;
    Store32(store + 32, valueCount >> 3);
    Store32(store + 36, rowValueCount >> 3);
    return ctx.r3.u32;
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82460540, gpu_store_describe_kind2, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        7u, 32u, 1u);
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82460570, gpu_store_describe_kind3, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        0u, 26u, 1u);
})

// Notes how many steps a store and its row have, 4 values for each.
//   In:  r3 store
//        r4 valueCount
//        r5 rowValueCount
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(824605A0, gpu_store_set_steps_4, {
    const uint32_t store = ctx.r3.u32, valueCount = ctx.r4.u32, rowValueCount = ctx.r5.u32;
    Store32(store + 32, valueCount >> 2);
    Store32(store + 36, rowValueCount >> 2);
    return ctx.r3.u32;
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824605B8, gpu_store_describe_kind4, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        2u, 25u, 1u);
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824605E8, gpu_store_describe_kind5, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        0u, 25u, 1u);
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82460618, gpu_store_describe_kind6, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        7u, 31u, 1u);
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82460648, gpu_store_describe_kind8, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 1u,
        0u, 6u, 2u);
})

// Describes a store of values to the graphics chip: where it is, how long, and which kind of numbers it holds.
//   In:  r3 store: +12 its buffer, +16 the description, filled in here, +32 how many steps it has
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82460678, gpu_store_describe_kind7, {
    const uint32_t store = ctx.r3.u32;
    const uint32_t buffer = Load32(store + 12);
    return Call(ctx, base, vertex_buffer_describe, store + 16, buffer, (Load32(buffer + 52) * Load32(buffer + 48)) * Load32(store + 32), 0u,
        1u, 7u, 2u);
})

// Sets up the list that says which eight stores the state of a trail consists of, and which kind of numbers each holds.
//   In:  r3 layout: filled in here
//   Out: r3 as it was
// (name unconfirmed)
H3_REPLACE_INT(82461120, trail_state_layout_construct, {
    static constexpr StoreOfState kStores[8] = {{kStoreKind1, 0, 0}, {kStoreKind2, 0, 1}, {kStoreKind3, 0, 2}, {kStoreKind2, 3, 0},
        {kStoreKind3, 3, 2}, {kStoreKind6, 3, 3}, {kStoreKind7, 8, 0}, {kStoreKind7, 8, 1}};
    DescribeStores(ctx.r3.u32, 304, kStores);
    return ctx.r3.u32;
})

// Finds the shaders with which the graphics chip moves and draws trails, and their constants.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824614B0, trail_shaders_find, {
    GuestFrame frame(ctx, base, 16);
    // First which shaders this kind of graphics needs, then the one that moves the trails
    Call(ctx, base, trail_shaders_choose);
    Call(ctx, base, effect_shader_find, kTrailShader);
    // All shaders of the game are in one list of the "rasterizer globals", 32 bytes each
    const uint32_t rasterizerTag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t shaders = Load32(rasterizerData + 60);
    const uint32_t shaderNumber = Load32(kTrailShaderNumber);
    const uint32_t shaderOffset = shaderNumber << 5;
    const uint32_t shaderEntry = shaderOffset + shaders;
    Store32(kTrailUpdateEntry, shaderEntry);
    // +12 is the shader's tag. It has a table of programs, by the way the corners are given; the constants begin at +40
    const uint32_t element = Call(ctx, base, table2d_get_element, TagData(Load32(shaderEntry + 12)), Load32(kTrailWay), 0u);
    const uint32_t constants = element == 0 ? 0 : element + 40;
    // Where each constant goes
    Call(ctx, base, trail_constants_find, kTrailConstants, constants);
    // And the one that draws them
    Call(ctx, base, effect_shader_find, kTrailShader2);
    return kTrailShader2;
})

// Connects the list of the trails that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82461F98, trail_gpu_systems_connect_memory, {
    constexpr uint32_t kGameStateConnectContrailGpu = 0x82460FE0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrailGpu, kGameStateConnectContrailGpu);
})

// Gives back the part of the memory that a saved game keeps for the list of the trails that the graphics chip moves.
//   In:  r3 part: +4 its number
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(82462038, trail_gpu_systems_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kContrailGpu + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Connects the list of the rows of trails that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82462058, trail_gpu_rows_connect_memory, {
    constexpr uint32_t kGameStateConnectTls544 = 0x82461058;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kContrailGpuRows, kGameStateConnectTls544);
})

// Gives back the part of the memory that a saved game keeps for the list of the rows of trails that the graphics chip moves.
//   In:  r3 part: +4 its number
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824620F8, trail_gpu_rows_disconnect_memory, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kContrailGpuRows + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, Load32(part + 4));
})

// Takes a piece of the memory for drawing for the tables of the trails that the graphics chip moves.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82462118, trail_gpu_tables_make, {
    constexpr uint32_t kContrailTablesChoose = 0x82461070;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t piece = Call(ctx, base, shared_buffer_add_part, kDrawBlock.pieces, name, secondName, bytes, alignment, kContrailTablesChoose, 0u,
        0u);
    // Let the tables be used from now on
    Call(ctx, base, contrail_tables_choose, PlaceOfPiece(ctx, kDrawBlock, piece));
    NotePiece(ctx, owner, piece);
    return PlaceOfPiece(ctx, kDrawBlock, piece);
})

// Makes the part of the memory that a saved game keeps for the tables of the trails that the graphics chip moves, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 kind
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(824621A0, trail_gpu_tables_make_by_size, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, kind = ctx.r5.u32;
    return Call(ctx, base, trail_gpu_tables_make, part, kind, kPlace, size, 0u);
})

// Makes the buffers in which the graphics chip keeps the state of trails, and those from which it reads new ones.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824621B8, trail_buffers_make, {
    constexpr uint32_t kStores = 0x8313DF50, kStoreCount = 2, kStoreBytes = 848, kNewOnes = 60;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < kStoreCount; ++i)
    {
        // First the buffer for the state, then the one with the new trails
        const uint32_t store = kStores + i * kStoreBytes;
        MakeStoreBuffer(ctx, base, store);
        MakeStoreBuffer(ctx, base, store + kNewOnes);
    }
    return 0;
})

// Sets up the description of the stores for trails: their state, and the numbers of those that are new.
//   In:  r3 state: filled in here
//   Out: r3 = the same as r3 before
// (name unconfirmed)
H3_REPLACE_INT(82462350, trail_state_construct, {
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, trail_state_layout_construct, state);
    // Two stores: the one at +672 says of which kind it is (4), how many numbers it has and how it is counted
    Store32(state + 624, state + 628);
    Store32(state + 672, kStoreKind4);
    Store32(state + 680, 1);
    Store32(state + 676, 3);
    // The list of their addresses has only one entry
    const uint32_t numbers = state + 672;
    Store32(state + 628, numbers);
    // Which register of the shader each of them takes (18 and 17), and for how many points (256)
    Store32(state + 764, 18);
    Store32(state + 768, 256);
    Store32(state + 772, 1);
    Store32(state + 824, 17);
    Store32(state + 828, 256);
    Store32(state + 832, 1);
    return state;
})

// Finds for each of the five constants of the trail shader the place where it goes.
//   In:  r3 constants: +0 the list of the shader, +12 whether any is needed; the places go to +16
//        r4 list: the constants that the shader has, with their names
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82462640, trail_constants_find, {
    constexpr uint32_t kConstants = 5;
    FindConstants(ctx.r3.u32, ctx.r4.u32, kTrailConstantNames, kTrailConstantNeeds, kConstants);
    return 0;
})

// Finds the shaders with which the graphics chip draws beams of light, and their constants.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82463AF0, light_volume_shaders_find, {
    GuestFrame frame(ctx, base, 16);
    // All shaders of the game are in one list of the "rasterizer globals", 32 bytes each
    const uint32_t rasterizerTag = Load32(Load32(kGameGlobalsTag) + 1272);
    const uint32_t rasterizerData = rasterizerTag != kNone ? TagData(rasterizerTag) : 0;
    const uint32_t shaders = Load32(rasterizerData + 60);
    const uint32_t shaderNumber = Load32(kLightShaderNumber);
    const uint32_t shaderOffset = shaderNumber << 5;
    const uint32_t shaderEntry = shaderOffset + shaders;
    Store32(kLightVolumeUpdateEntry, shaderEntry);
    // +12 is the shader's tag. It has a table of programs, by the way the corners are given; the constants begin at +40
    const uint32_t element = Call(ctx, base, table2d_get_element, TagData(Load32(shaderEntry + 12)), Load32(kLightWay), 0u);
    const uint32_t constants = element == 0 ? 0 : element + 40;
    // Where each constant goes
    Call(ctx, base, light_volume_constants_find, kLightConstants, constants);
    // And the one that draws them
    Call(ctx, base, effect_shader_find, kLightShader);
    return kLightShader;
})

// Connects the list of the beams of light that the graphics chip moves with the memory that a saved game keeps.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82463D58, light_volume_gpu_connect_memory, {
    constexpr uint32_t kGameStateConnectLightVolumeGpu = 0x82463810;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kDrawBlock, owner, name, bytes, tls::kLightVolumeGpu, kGameStateConnectLightVolumeGpu);
})
