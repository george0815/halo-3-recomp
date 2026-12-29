// Functions that take the places in the game state for effects, weather, sounds and film scenes, and clear them for a new level.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(8219C848, sound_memory_take);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EFD58, game_get_content_name);
H3_GAME_FUNCTION(821F0370, map_get_ready_state);
H3_GAME_FUNCTION(8223C898, effect_lightprobes_take_state);
H3_GAME_FUNCTION(8223C970, effect_counts_take_state);
H3_GAME_FUNCTION(8223CA48, effect_messages_take_state);
H3_GAME_FUNCTION(8223D268, weather_clusters_changed);
H3_GAME_FUNCTION(8223E1A0, deterministic_game_sound_take_state);
H3_GAME_FUNCTION(8223E2F8, game_sound_player_effects_take_state);
H3_GAME_FUNCTION(8223F258, player_effects_take_state);
H3_GAME_FUNCTION(822415E8, cinematic_globals_take_state);
H3_GAME_FUNCTION(822416C0, cinematic_scene_take_state);
H3_GAME_FUNCTION(82241798, cinematic_lights_take_state);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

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
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kSameSoundsNow = 0x828C403C;  // which memory is used for the sounds that are the same on all consoles
    constexpr uint32_t kSameSoundsOwn = 0x828C4040;  // the memory for them that isn't in the game state
}

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(82235724, effects_do_nothing_1, {
    return ctx.r3.u32;
})

// Does nothing.
//   Out: r3 as it was
H3_REPLACE_INT(8223C52C, effects_do_nothing_2, {
    return ctx.r3.u32;
})

// Takes a piece of the game state for the table of effects that run, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C598, effect_table_take_state, {
    constexpr uint32_t kGameStateConnectEffect = 0x82232CA0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kEffects, kGameStateConnectEffect);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223C638, effect_table_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kEffects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of the steps of effects, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C658, effect_events_take_state, {
    constexpr uint32_t kGameStateConnectEffectEvent = 0x82232CB8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kEffectEvents, kGameStateConnectEffectEvent);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223C6F8, effect_events_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kEffectEvents + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of the places of effects, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C718, effect_locations_take_state, {
    constexpr uint32_t kGameStateConnectEffectLocation = 0x82232CD0;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kEffectLocations, kGameStateConnectEffectLocation);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223C7B8, effect_locations_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kEffectLocations + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes a piece of the game state for the table of points on surfaces where effects begin, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C7D8, effect_geometry_samples_take_state, {
    constexpr uint32_t kGameStateConnectEffectGeometrySample = 0x82232CE8;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kEffectSamples, kGameStateConnectEffectGeometrySample);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223C878, effect_geometry_samples_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kEffectSamples + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes a piece of the game state for the light that falls on effects.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C898, effect_lightprobes_take_state, {
    constexpr uint32_t kGameStateSetEffectLightprobes = 0x82232D00;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kDrawBlock, owner, name, secondName, bytes, tls::kEffectLightprobes, kGameStateSetEffectLightprobes);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C938, effect_lightprobes_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, effect_lightprobes_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223C950, effect_lightprobes_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kEffectLightprobes + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 2u, piece);
})

// Takes a piece of the game state for the counters of the effects.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223C970, effect_counts_take_state, {
    constexpr uint32_t kGameStateSetEffectCounts = 0x82232D10;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kEffectCounts, kGameStateSetEffectCounts);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223CA10, effect_counts_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, effect_counts_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223CA28, effect_counts_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kEffectCounts + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for the list of messages about effects.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//        r7 alignment: it begins at a multiple of this power of two
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223CA48, effect_messages_take_state, {
    constexpr uint32_t kGameStateSetEffectMessagingQueue = 0x82232D20, kDamageNotesExchange = 0x8223C530;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32, alignment = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kEffectMessages, kGameStateSetEffectMessagingQueue, alignment,
        kDamageNotesExchange);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223CAE8, effect_messages_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, effect_messages_take_state, out, name, kPlace, size, 0u);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223CB00, effect_messages_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kEffectMessages + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Works out how strongly gravity pulls at things and at small particles in one tick, from the numbers of the physics.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(8223CDA0, particle_gravity_initialize_for_new_map, {
    constexpr uint32_t kGravityInOneTick = 0x82058728, kGravityOfThings = 0x827E88B4;  // 118613.3; where the first answer goes
    ppc::FlushModeOff flushModeOff(ctx);
    // {gravity, +4 the factor for things, +8 the one for small particles, ..}
    const uint32_t constants = TlsSlot(ctx, tls::kPhysicsConstants);
    const double things = Real(constants + 4), inOneTick = Real(kGravityInOneTick);
    StoreFloat(kParticleGravity, Single(Real(constants + 8) * inOneTick));
    StoreFloat(kGravityOfThings, Single(things * inOneTick));
    return ctx.r3.u32;
})

// Notes that no weather falls in any room yet.
//   Out: r3 = the address of the list
H3_REPLACE_INT(8223D1F8, weather_initialize_for_new_map, {
    const uint32_t rooms = TlsSlot(ctx, tls::kRasterizerGameStates) + 8;
    Call(ctx, base, memory_fill, rooms, kNone, 512u);
    return rooms;
})

// Finds out anew which weather falls in the rooms of the level.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223D218, weather_initialize_for_new_structure_bsp, {
    GuestFrame frame(ctx, base, 528);
    Call(ctx, base, memory_fill, frame.Address(0), 0u, 512u);
    return Call(ctx, base, weather_clusters_changed, frame.Address(0), TlsSlot(ctx, kGame) + 0xFA38, 1u);
})

// Makes the table for 64 effects on the whole picture.
//   Out: r3 = the table
H3_REPLACE_INT(8223D590, screen_effects_initialize, {
    constexpr uint32_t kName = 0x8203E9A4, kOwner = 0x82783194;  // "screen_effect"; who has the memory for it
    constexpr uint32_t kMostEffects = 64, kEffectBytes = 44;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Call(ctx, base, data_make, kName, kMostEffects, kEffectBytes, 0u, kOwner);
    // This thread finds the table in its list from now on
    Store32(Load32(ctx.r13.u32) + tls::kScreenEffects, table);
    return table;
})

// Clears the table of effects on the whole picture.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(8223D5D8, screen_effects_initialize_for_new_map, {
    Store8(TlsSlot(ctx, tls::kScreenEffects) + 41, 1);
    return Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kScreenEffects));
})

// Notes that the table of effects on the whole picture doesn't belong to a level any more.
//   Out: r3 as it was
H3_REPLACE_INT(8223D5F0, screen_effects_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kScreenEffects) + 41, 0);
    return ctx.r3.u32;
})

// Throws the table of effects on the whole picture away.
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223D608, screen_effects_dispose, {
    GuestFrame frame(ctx, base, 32);
    if (TlsSlot(ctx, tls::kScreenEffects) == 0)
        return TlsSlot(ctx, tls::kScreenEffects);
    const uint32_t done = Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kScreenEffects));
    Store32(tls::kScreenEffects + Load32(ctx.r13.u32), 0);
    return done;
})

// Takes a piece of the game state for the table of effects on the whole picture, and connects the table with it.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223DB48, screen_effects_take_state, {
    constexpr uint32_t kGameStateConnectScreenEffect = 0x8223D578;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kGameBlock, owner, name, bytes, tls::kScreenEffects, kGameStateConnectScreenEffect);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223DBE8, screen_effects_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    Store32(tls::kScreenEffects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, Load32(taken + 4));
})

// Takes the memory for sounds that must be the same on all consoles: once in the game state, and once beside it.
//   Out: r3 = the second one
H3_REPLACE_INT(8223DC18, deterministic_game_sound_initialize, {
    constexpr uint32_t kNoName = 0x820009C0, kPieceName = 0x8203E9B4, kPieceHandle = 0x827831A0;
    GuestFrame frame(ctx, base, 16);
    // Once in the game state (4,864 bytes): the memory for multiplayer, where all consoles must agree
    const uint32_t shared = Call(ctx, base, deterministic_game_sound_take_state, kPieceHandle, kPieceName, 0u, 4864u);
    Store32(tls::kSoundDeterministic + Load32(ctx.r13.u32), shared);
    // And once in the memory for sounds: that one is for games on a single console
    const uint32_t own = Call(ctx, base, sound_memory_take, kNoName, 0u, 4864u);
    Store32(kSameSoundsOwn, own);
    // Until a level says otherwise, the console's own memory is used
    Store32(kSameSoundsNow, own);
    return own;
})

// Forgets where the memory for these sounds is.
//   Out: r3 as it was
H3_REPLACE_INT(8223DC88, deterministic_game_sound_dispose, {
    Store32(kSameSoundsOwn, 0);
    Store32(tls::kSoundDeterministic + Load32(ctx.r13.u32), 0);
    Store32(kSameSoundsNow, 0);
    return ctx.r3.u32;
})

// Chooses the memory for these sounds and clears it: a multiplayer game uses the one in the game state.
//   Out: r3 = the memory
H3_REPLACE_INT(8223DCB0, deterministic_game_sound_initialize_for_new_map, {
    // What kind of game is it? 1 is the campaign, 2 a multiplayer game
    // Kind of game 2 is a multiplayer game
    if (Load32(TlsSlot(ctx, kGame) + 16) == 2)
    {
        Store32(kSameSoundsNow, TlsSlot(ctx, tls::kSoundDeterministic));
        // Begin with everything 0
        Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kSoundDeterministic), 0u, 4864u);
        return TlsSlot(ctx, tls::kSoundDeterministic);
    }
    // In all other games nobody has to agree, so the console's own memory is enough
    const uint32_t own = Load32(kSameSoundsOwn);
    Store32(kSameSoundsNow, own);
    Call(ctx, base, memory_fill, own, 0u, 4864u);
    return own;
})

// Takes a piece of the game state for sounds that are the same on all consoles.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223E1A0, deterministic_game_sound_take_state, {
    constexpr uint32_t kGameStateSetTls720 = 0x8223DC08;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSoundDeterministic, kGameStateSetTls720);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223E240, deterministic_game_sound_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, deterministic_game_sound_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223E258, deterministic_game_sound_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kSoundDeterministic + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for how the sound of each player is changed.
//   Out: r3 = where it is
H3_REPLACE_INT(8223E288, game_sound_player_effects_initialize, {
    constexpr uint32_t kName = 0x8203E9E0, kOwner = 0x827831AC;  // "game sound player effects globals"; who has the memory for it
    constexpr uint32_t kBytes = 40;
    GuestFrame frame(ctx, base, 16);
    const uint32_t effects = Call(ctx, base, game_sound_player_effects_take_state, kOwner, kName, 0u, kBytes);
    // This thread finds it in its list from now on
    Store32(Load32(ctx.r13.u32) + tls::kSoundPlayerEffects, effects);
    return effects;
})

// Clears how the sound of each player is changed, for example when the player is badly hurt.
//   Out: r3 as it was
H3_REPLACE_INT(8223E2D0, game_sound_player_effects_initialize_for_new_map, {
    // Clear 10 words
    SetToZero(TlsSlot(ctx, tls::kSoundPlayerEffects), 40);
    return ctx.r3.u32;
})

// Takes a piece of the game state for how the sound of each player is changed.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223E2F8, game_sound_player_effects_take_state, {
    constexpr uint32_t kGameStateSetGameSoundPlayerEffectsGlobals = 0x8223E278;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kSoundPlayerEffects,
        kGameStateSetGameSoundPlayerEffectsGlobals);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223E398, game_sound_player_effects_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_sound_player_effects_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223E3B0, game_sound_player_effects_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kSoundPlayerEffects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, piece);
})

// Takes a piece of the game state for how the picture of each player is shaken and colored.
//   Out: r3 = where it is
H3_REPLACE_INT(8223E3E0, player_effects_initialize, {
    constexpr uint32_t kName = 0x8203EA0C, kOwner = 0x827831C4;  // "player effects"; who has the memory for it
    constexpr uint32_t kBytes = 708;
    GuestFrame frame(ctx, base, 16);
    const uint32_t effects = Call(ctx, base, player_effects_take_state, kOwner, kName, 0u, kBytes);
    // This thread finds it in its list from now on
    Store32(Load32(ctx.r13.u32) + tls::kPlayerEffects, effects);
    return effects;
})

// Clears how the picture of each player is shaken and colored.
//   Out: r3 = where the state is
// (name unconfirmed)
H3_REPLACE_INT(8223E428, player_effects_initialize_for_new_map, {
    constexpr uint32_t kStartStrength = 0x8203ACB4, kStartSecond = 0x8203ACB8, kStartThird = 0x8203ACBC, kFadeSecond = 0x827EA8D8,
        kFadeThird = 0x827EA8DC;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    // 708 bytes for all players together; +4 is NONE while no fade runs, +44 is the tick of the last change
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kPlayerEffects), 0u, 708u);
    Store16(TlsSlot(ctx, tls::kPlayerEffects) + 4, kNone);
    Store32(TlsSlot(ctx, tls::kPlayerEffects) + 44, Load32(TlsSlot(ctx, kGameTime) + 12));
    // Three numbers of the fade that covers the whole picture go back to their values at the start
    const uint32_t secondNumber = Load32(kStartSecond);
    const uint32_t thirdNumber = Load32(kStartThird);
    Store32(kNoFade, Load32(kStartStrength));
    Store32(kFadeSecond, secondNumber);
    Store32(kFadeThird, thirdNumber);
    return TlsSlot(ctx, tls::kPlayerEffects);
})

// Takes a piece of the game state for how the picture of each player is shaken and colored.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223F258, player_effects_take_state, {
    constexpr uint32_t kGameStateSetPlayerEffects = 0x8223E3D0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kPlayerEffects, kGameStateSetPlayerEffects);
})

// The same without a second name.
//   In:  r3 out: gets which piece, and which thread took it
//        r4 size: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(8223F2F8, player_effects_take_state_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t out = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, player_effects_take_state, out, name, kPlace, size);
})

// Gives that piece of the game state back.
//   In:  r3 taken: what the function above wrote
//   Out: r3 = what the last function leaves
H3_REPLACE_INT(8223F310, player_effects_give_state_back, {
    const uint32_t taken = ctx.r3.u32;
    const uint32_t piece = Load32(taken + 4);
    Store32(tls::kPlayerEffects + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, piece);
})

// Takes three pieces of the game state for film scenes, and clears them.
//   Out: r3 = where the third one is
H3_REPLACE_INT(8223F360, cinematics_initialize, {
    constexpr uint32_t kSceneName = 0x8203EA24, kLightsName = 0x8203EA3C, kGlobalsName = 0x8203EA54, kGlobalsHandle = 0x827831DC,
        kSceneHandle = 0x827831E8, kLightsHandle = 0x827831F4;
    GuestFrame frame(ctx, base, 32);
    // What is going on at the moment: whether a scene runs, whether it can be skipped ("cinematic globals")
    const uint32_t state = Call(ctx, base, cinematic_globals_take_state, kGlobalsHandle, kGlobalsName, 0u, 60u);
    Store32(Load32(ctx.r13.u32) + tls::kCinematics, state);
    // Begin with everything 0
    Call(ctx, base, memory_fill, state, 0u, 60u);
    // The scene that plays, with the things in it ("cinematic new globals")
    const uint32_t scene = Call(ctx, base, cinematic_scene_take_state, kSceneHandle, kSceneName, 0u, 8248u);
    Store32(Load32(ctx.r13.u32) + tls::kCinematicNow, scene);
    Call(ctx, base, memory_fill, scene, 0u, 8248u);
    // The lights that a scene brings along ("cinematic light globals")
    const uint32_t lights = Call(ctx, base, cinematic_lights_take_state, kLightsHandle, kLightsName, 0u, 0xB188u);
    Store32(Load32(ctx.r13.u32) + tls::kCinematicLights, lights);
    Call(ctx, base, memory_fill, lights, 0u, 0xB188u);
    // NONE in both: no scene, and no part of it
    Store32(TlsSlot(ctx, tls::kCinematicNow), kNone);
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 4, kNone);
    return lights;
})

// Clears everything about film scenes for a new level.
//   Out: r3 = where the things of a scene are
H3_REPLACE_INT(8223F448, cinematics_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    // The same three pieces as in cinematics_initialize
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kCinematics), 0u, 60u);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kCinematicNow), 0u, 8248u);
    Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kCinematicLights), 0u, 0xB188u);
    // Nothing is noted yet in any of the 6 places
    FillWords(TlsSlot(ctx, tls::kCinematics) + 8, kNone, 6);
    // No scene runs, and no part of one
    Store32(TlsSlot(ctx, tls::kCinematicNow), kNone);
    Store32(TlsSlot(ctx, tls::kCinematicNow) + 4, kNone);
    return TlsSlot(ctx, tls::kCinematicLights);
})

// Notes that no film scene runs any more.
//   Out: r3 as it was
H3_REPLACE_INT(8223F4D0, cinematics_dispose_from_old_map, {
    Store8(TlsSlot(ctx, tls::kCinematics) + 5, 0);
    Store8(TlsSlot(ctx, tls::kCinematics) + 46, 0);
    return ctx.r3.u32;
})

// Tells whether a film scene that covers the end of a level may be skipped: the next level must be loaded, and no other player may be
// needed.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8223F8C0, cinematic_level_may_be_skipped, {
    constexpr uint32_t kMayBeSkipped = 6, kCoversLoading = 46;        // (bytes) of the scene that plays
    constexpr uint32_t kNeverSkipped = 1 << 10;                       // a bit of the level
    constexpr int32_t kNotBegun = 1;                           // states of the next level
    constexpr uint32_t kIsLoading = 4;
    GuestFrame frame(ctx, base, 272);
    const uint32_t scene = TlsSlot(ctx, tls::kCinematics), mayBeSkipped = Load8(scene + kMayBeSkipped);
    if (mayBeSkipped == 0 || Load8(scene + kCoversLoading) == 0)
        return mayBeSkipped;
    // Do other consoles take part? In the state of the players: +8 one bit for each console, +116 the number of this one
    const uint32_t kind = Load8(TlsSlot(ctx, kGame) + 20), players = TlsSlot(ctx, tls::kPlayersGlobals), own = Load32(players + 116);
    const bool isOverNetwork = kind >= h3::native::simulation::kSynchronousClient && kind <= h3::native::simulation::kHost;
    if (isOverNetwork && own != kNone && (Load32(players + 8) & ~ShiftBit(own)) != 0)
        // With others: only if the level doesn't forbid it
        return (Load16(Load32(kScenario) + 2) & kNeverSkipped) == 0 ? 1 : 0;
    // Alone: only when the next level is there
    const uint32_t name = frame.Address(0);
    Call(ctx, base, game_get_content_name, name);
    if (Load8(name) == 0)
        return 1;
    const uint32_t state = Call(ctx, base, map_get_ready_state, kNone, name);
    return int32_t(state) > kNotBegun && state != kIsLoading ? 1 : 0;
})

// Hands the things that hang at one point of an object over to another object.
//   In:  r3 from: the object that has them
//        r4 marker: the point where they hang
//        r5 markerTo: the point at the other object
//        r6 to: the other object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223FE10, cinematic_move_attached_objects, {
    const uint32_t from = ctx.r3.u32, marker = ctx.r4.u32, markerTo = ctx.r5.u32, to = ctx.r6.u32;
    GuestFrame frame(ctx, base, 208);
    if (from == kNone)
        return from;
    // Exactly one point must have this name. The answer begins with the bone (a part of the body) to which it belongs
    const uint32_t point = frame.Address(0), pointCount = Call(ctx, base, object_markers_get, from, marker, point, 1u, 0u);
    if (int16_t(pointCount) != 1)
        return pointCount;
    const uint32_t bone = SignedShort(point);
    // The first object that hangs on this one; each leads to the next
    const uint32_t firstChild = Load32(Data(ctx, from) + 12);
    // Each walk through the objects has a number. An object that was visited is marked with it, so that none comes twice, even though the lists
    // change
    // on the way. Each thread has marks of its own {(byte) a walk goes on, +4 its number, +8 the mark of each object}
    constexpr uint32_t kBytesOfThread = 0x4008;
    const uint32_t marks = kClusterWalkRuns + TlsSlot(ctx, tls::kThreadIndex) * kBytesOfThread;
    Store8(marks, 1);
    Store32(marks + 4, Load32(marks + 4) + 1);
    const auto WasVisited = [&](uint32_t object) {
        const uint32_t markAt = marks + 8 + (object & 0xFFFF) * 4, walk = Load32(marks + 4), lastWalk = Load32(markAt);
        Store32(markAt, walk);
        return lastWalk == walk;
    };
    uint32_t result = pointCount, next = kNone;
    for (uint32_t child = firstChild; child != kNone; child = next)
    {
        // Read the next one first: this object may be in another list afterwards
        const uint32_t childData = Data(ctx, child);
        next = Load32(childData + 8);
        if (WasVisited(child) || Signed8(Load8(childData + 20)) != bone)
            continue;
        // It hangs at the right part of the body: take it off here, and hang it on the other object
        Call(ctx, base, objects_detach, child);
        result = Call(ctx, base, object_attach_to_marker, from, markerTo, child, to);
    }
    Store8(kClusterWalkRuns + TlsSlot(ctx, tls::kThreadIndex) * kBytesOfThread, 0);
    return result;
})

// Tells whether a film scene runs in which the players can't do anything.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82240050, cinematic_scene_stops_players, {
    const uint32_t isInScene = TlsSlot(ctx, tls::kCinematics) != 0 ? uint32_t(Load8(TlsSlot(ctx, tls::kCinematics) + 5)) : 0;
    if (!True(isInScene))
        return 0;
    if (TlsSlot(ctx, tls::kCinematicNow) == 0)
        return 0;
    const uint32_t scene = Load32(TlsSlot(ctx, tls::kCinematicNow));
    if (scene == kNone)
        return 0;
    return ((SignedShort(TagData(scene) + 40) - 2) != 0 ? 1u : 0u);
})
