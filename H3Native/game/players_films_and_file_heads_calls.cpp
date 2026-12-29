// Players and the characters that they move: getting one, losing it, coming back, who sits at which controller. Playing films of games:
// jumping to another moment, and what each viewer sees. Copying the game's memory, maps by name, and the heads of saved files.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"
#include "types/menu_names.h"
#include "types/simulation_kinds.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace menu = h3::native::menu;  // the game's own names of menus, their parts and texts
namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(82085690, device_is_busy_with);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(82089550, user_interface_shared_globals_get);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208DBD0, slot_list_find_last);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A4288, film_is_watched);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820D5C20, player_next_user_get);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820F5268, game_engine_is_running);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(82142468, thread_notes_clear);
H3_GAME_FUNCTION(82142720, graphics_chip_take);
H3_GAME_FUNCTION(82192420, graphics_chip_release);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(8219A840, game_description_clear);
H3_GAME_FUNCTION(8219BCB0, saved_game_make_code);
H3_GAME_FUNCTION(8219C388, big_buffer_get);
H3_GAME_FUNCTION(8219C418, packed_state_release);
H3_GAME_FUNCTION(8219C5D0, stored_game_load);
H3_GAME_FUNCTION(821AB1F0, string16_to_utf8);
H3_GAME_FUNCTION(821B7030, user_is_present);
H3_GAME_FUNCTION(821B7828, game_options_make_map_valid);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(821D91D0, player_set_unit);
H3_GAME_FUNCTION(821DA4A0, player_move_next_to);
H3_GAME_FUNCTION(821DF760, forge_player_let_go);
H3_GAME_FUNCTION(821E1010, saved_film_read_block_header);
H3_GAME_FUNCTION(821E1160, film_file_close);
H3_GAME_FUNCTION(821E1EC0, game_or_film_position_get);
H3_GAME_FUNCTION(821E20F0, cameras_restore);
H3_GAME_FUNCTION(821E2908, film_update_fast_forward);
H3_GAME_FUNCTION(821E3508, main_request_next_game);
H3_GAME_FUNCTION(821E35B0, level_begin);
H3_GAME_FUNCTION(821E3E38, level_end_and_change_memory);
H3_GAME_FUNCTION(821E3F70, memory_stage_push_twice);
H3_GAME_FUNCTION(821E45B0, game_options_make_for_menu);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E83E0, stored_kind_to_list_kind);
H3_GAME_FUNCTION(821E86B8, list_kind_to_rules_kind);
H3_GAME_FUNCTION(821E9240, stored_kind_get_group);
H3_GAME_FUNCTION(821EC740, datum_initialize);
H3_GAME_FUNCTION(821F7290, player_set_local_place);
H3_GAME_FUNCTION(821F7370, player_mapping_set_controller);
H3_GAME_FUNCTION(821F7478, player_mapping_set_unit);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821F7648, player_mapping_forget_player);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(822153B8, player_control_begin);
H3_GAME_FUNCTION(82232AB0, shared_list_clear_256);
H3_GAME_FUNCTION(8227BC80, spawn_note_death);
H3_GAME_FUNCTION(8227E688, film_read_state_of_game);
H3_GAME_FUNCTION(8227F938, film_jump_to);
H3_GAME_FUNCTION(8227FE30, film_find_jump_target);
H3_GAME_FUNCTION(82280198, note_list_find_before);
H3_GAME_FUNCTION(82281610, film_clip_forget);
H3_GAME_FUNCTION(823213C8, shared_list_clear_2048);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(8232DAE0, object_begin_disappearing);
H3_GAME_FUNCTION(8232DB50, unit_fade_restart);
H3_GAME_FUNCTION(8232EAD0, unit_release_from_vehicle);
H3_GAME_FUNCTION(82353218, object_set_model_state_tags);
H3_GAME_FUNCTION(823549A8, unit_begin_plain_task);
H3_GAME_FUNCTION(823BD2C8, simulation_set_next_step);
H3_GAME_FUNCTION(8246B000, game_stop_for_bad_disc);
H3_GAME_FUNCTION(82482B68, menu_message_post);
H3_GAME_FUNCTION(824834A0, progress_request_construct);
H3_GAME_FUNCTION(82484E90, menu_memory_allocate);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    namespace atomics = h3::native::cseries::atomics;
    using h3::native::CallIndirect;

    constexpr uint32_t kPlayerBytes = 880;
    constexpr uint32_t kMultiplayer = 2, kMainMenu = 3;  // kinds of games, at +16 of the game's state

    // Who plays on this console: {+0 (16 bits) how many of its players, +2 (16 bits) controllers in use, then lists of numbers, -1 for
    // none: +4 the player of each user, +20 the character of each user, +36 the player of each controller, +52 the controller of each
    // player, +116 the user of each player, .., +184 the character that each user sees through}
    constexpr uint32_t kUserPlayers = 4, kUserCharacters = 20, kControllerPlayers = 36, kPlayerControllers = 52, kPlayerUsers = 116;
    constexpr uint32_t kSeenThrough = 184, kUsers = 4;

    // What decides where each user looks from: 352 bytes for each {its functions, ..}
    constexpr uint32_t kDirectorBytes = 352, kForFilms = 1;

    constexpr uint32_t kFilmState = kFilm + 65536;          // {.., +520 where to jump, +528 which mark to jump to, +532 which one was
                                                            // reached, +536, +540 users who saw a change, .., +584, +588, +594 the menu
                                                            // shows}
    constexpr uint32_t kBuffer = kSavedGames + 0x20000 - 3224;  // memory for reading a stored state of the game
    constexpr uint32_t kStoredBytes = kSavedGames + 65536 + 62324;
    constexpr uint32_t kMapNamesLock = 22;
    constexpr uint32_t kSavingFile = 0x8203CBA0;  // names of the makers' files

    uint32_t Player(const PPCContext& ctx, uint32_t player) { return TlsElement(ctx, kPlayers, player, kPlayerBytes); }

    // Does this user watch a film, with somebody on the screen? Out: the address of what decides where they look from, or 0
    uint32_t FilmDirector(PPCContext& ctx, uint8_t* base, uint32_t user)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + kSeenThrough + user * 4) == kNone)
            return 0;
        const uint32_t director = TlsSlot(ctx, tls::kDirectors) + user * kDirectorBytes;
        return CallMethod(ctx, base, director, 0) == kForFilms ? director : 0;
    }

    // Before the game's memory is written over or copied: the thread that draws has to wait, and so do the graphics chip and others
    uint32_t StopDrawing(PPCContext& ctx, uint8_t* base, uint32_t line, uint32_t state)
    {
        const uint32_t taken = Call(ctx, base, graphics_chip_take, kSavingFile, line);
        const uint32_t device = Load32(kParticleFence);
        Store32(kStateIsChanging + 4, taken);
        Call(ctx, base, device_is_busy_with, device);
        Call(ctx, base, device_wait_for, device);
        atomics::Barrier();
        atomics::Exchange(base, kStateIsChanging, state);
        return Call(ctx, base, resource_loader_hold_for_thread);
    }
    // Everything in the game that wants to know about it is told
    void TellAll(PPCContext& ctx, uint8_t* base, uint32_t functions, uint32_t count, uint32_t how)
    {
        for (uint32_t i = 0; i < count; ++i)
            CallIndirect(ctx, base, Load32(functions + i * 4), how);
    }

    // Is a game going on, and not only begun?
    bool GameIsRunning(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }
}

// Stops everything that uses the game's memory, before the memory is copied to be saved.
//   In:  r3 bits that say why (0x100 without a code against damage, 0x200 the code isn't made here)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D67A0, game_memory_before_saving, {
    constexpr uint32_t kFunctions = 0x8274B120, kNoCode = 0x200;
    const uint32_t why = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scratch = frame.Address(0);
    // Nothing is drawn meanwhile, and all parts of the game are told (see the table of functions)
    Store32(scratch, StopDrawing(ctx, base, 219, 2));
    TellAll(ctx, base, kFunctions, 4, why);
    const uint32_t result = Call(ctx, base, thread_scratch_release, scratch);
    // The sounds stop, too; the thread for sounds looks at this number
    atomics::Exchange(base, kSoundsAreStopped, 1);
    // A stored game gets a code that shows later whether it was damaged
    return (why & kNoCode) != 0 ? result : Call(ctx, base, saved_game_make_code, why >> 8 & 1, 0u);
})

// Stops everything that uses the game's memory, before a saved state is loaded into it.
//   In:  r3 bits that say why
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D6948, game_memory_before_loading, {
    constexpr uint32_t kFunctions = 0x8274B13C, kNothing = 0xDDDDDDDD, kMemoryAt = kSavedGames + 65536 + 62304, kEnd = 65536 - 1664;
    const uint32_t why = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t scratch = frame.Address(0);
    // Nothing is drawn meanwhile, and all parts of the game are told (see the table of functions)
    Store32(scratch, StopDrawing(ctx, base, 308, 1));
    TellAll(ctx, base, kFunctions, 5, why);
    const uint32_t result = Call(ctx, base, thread_scratch_release, scratch);
    // The sounds stop, too; the thread for sounds looks at this number
    atomics::Exchange(base, kSoundsAreStopped, 1);
    // The old code against damage is no longer right
    const uint32_t code = Load32(kMemoryAt) + kEnd;
    for (uint32_t i = 0; i < 5; ++i)
        Store32(code + i * 4, kNothing);
    return result;
})

// Gives a player another character to move, or none.
//   In:  r3 player {.., +40 character, +44 the one before, .., +52, +56 .., +61, +62 bytes, +64 three numbers, .., +112 (byte) bits, ..,
//        +664, +666, .., +720 how the player looks}; r4 unit {.., +380 its player, +384 the player who had it before} or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D91D0, player_set_unit, {
    constexpr uint32_t kPlayerChanged = 0x4000, kFar = 0x82058620, kDeadBit = 2;  // 65536
    const uint32_t player = ctx.r3.u32, unit = ctx.r4.u32, entry = Player(ctx, player);
    const uint32_t old = Load32(entry + 40);
    if (old == unit)
        return player;
    // Take leave of the old one: it notes who had it before
    if (old != kNone)
    {
        const uint32_t oldData = Data(ctx, old);
        Call(ctx, base, player_mapping_set_unit, player, kNone);
        Store32(oldData + 380, kNone);
        Store32(oldData + 384, player);
        Call(ctx, base, object_changed, Load32(entry + 40), kPlayerChanged);
        Call(ctx, base, unit_update_held_flags, Load32(entry + 40), 0u);
        Store32(entry + 40, kNone);
    }

    // Forget what belonged to the character before
    Store32(entry + 52, 0);
    Store16(entry + 56, 0);
    Store16(entry + 664, 0);
    Store16(entry + 666, 0);
    for (uint32_t at = 64; at <= 72; at += 4)
        StoreFloat(entry + at, Real(kFar));
    if (unit == kNone)
        return ctx.r3.u32;

    // The new character knows its player now
    const uint32_t data = Data(ctx, unit);
    Store32(data + 380, player);
    Store32(data + 384, kNone);
    Call(ctx, base, object_changed, unit, kPlayerChanged);
    Call(ctx, base, unit_update_held_flags, unit, 1u);
    const uint32_t before = Load32(entry + 44);
    Store32(entry + 40, unit);
    if (before != kNone && before != unit)
    {
        // The body of the one before may disappear from now on
        const uint32_t body = Data(ctx, before);
        if ((Load8(body + 282) & kDeadBit) != 0)
            Store32(body + 288, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    Store32(entry + 44, kNone);
    Call(ctx, base, player_mapping_set_unit, player, unit);
    Call(ctx, base, object_set_model_state_tags, unit, uint32_t(Load8(entry + 112) & 1));
    // The rules of a match say how strong the player's shield is
    if (Call(ctx, base, multiplayer_engine_get) != 0)
    {
        Call(ctx, base, player_traits_get_shield_multiplier, entry + 720);
        StoreFloat(data + 252, ctx.f1.f64);
    }
    // What these two bytes are isn't known
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
    {
        Store8(entry + 61, 2);
        Store8(entry + 62, 2);
    }
    return ctx.r3.u32;
})

// Works out where the camera has to be that shows a player's character from outside: at the upper end of its body.
//   In:  r3 player; r4 where to put the place; r5 where to put the direction (level with the ground)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D9AA0, player_get_place_and_heading, {
    constexpr uint32_t kUsualHeight = 0x8203385C, kForward = 0x8203AACC;  // 0.2; {1, 0, 0}
    const uint32_t entry = Player(ctx, ctx.r3.u32), place = ctx.r4.u32, heading = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    Call(ctx, base, object_get_center_of_mass, Load32(entry + 40), place);
    Call(ctx, base, object_get_orientation, Load32(entry + 40), heading, 0u);
    StoreFloat(heading + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize_with_fallback, heading, kForward);

    // A biped's body is a pill (a cylinder with round ends): go up by its radius
    double height = Real(kUsualHeight);
    uint32_t result = Load32(entry + 40);
    if ((ShiftBit(Load8(ObjectEntry(ctx, result) + 3)) & 1) != 0)
    {
        const uint32_t radius = frame.Address(0), length = frame.Address(4);
        result = Call(ctx, base, biped_get_collision_pill, result, place, length, radius);
        height = Real(radius);
    }
    StoreFloat(place + 8, Single(Real(place + 8) + height));
    return result;
})

// Prepares a player for waiting to come back: takes the character away and starts everything anew that only lasts for one life.
//   In:  r3 player {.., +40 character, +44 the one before, .., +644 what the rules allow, +648 .., +748 to +756, .., +794 to +804}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D9C98, player_end_life, {
    constexpr uint32_t kLifeEnded = 232, kRules = 552;
    const uint32_t player = ctx.r3.u32, entry = Player(ctx, player);
    // It becomes the character before; the player has none now
    Store32(entry + 648, 0);
    Store32(entry + 44, Load32(entry + 40));
    Call(ctx, base, spawn_note_death, player);
    Call(ctx, base, forge_player_let_go, player);
    Call(ctx, base, player_set_unit, player, kNone);
    // In a match, what the player has picked up ends
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer)
    {
        const uint32_t same = Player(ctx, player);
        Store32(same + 748, 0);
        Store32(same + 752, 0);
        Store32(same + 756, 0);
        // The rules of this kind of game are told for each controller that moves the player
        if (EngineOfMatch(ctx) != 0 && player != kNone)
        {
            // A player is moved by one controller, or by two (somebody helps them)
            for (uint32_t controller = kNone;;)
            {
                controller = Call(ctx, base, player_next_user_get, player, controller);
                if (controller == kNone)
                    break;
                const uint32_t engine = Call(ctx, base, multiplayer_engine_get);
                CallMethod(ctx, base, engine, kLifeEnded, controller);
            }
        }
    }

    const uint32_t game = TlsSlot(ctx, kGame);
    // How long to wait and other counts begin at 0
    Store16(entry + 794, 0);
    Store16(entry + 796, 0);
    Store8(entry + 798, 0);
    Store32(entry + 804, 0);
    Store32(entry + 800, kNone);
    // A client doesn't decide what the player may do; it takes it from the rules at once
    if (Load8(game + 20) == simulation::kClient)
    {
        const uint32_t rules = Load32(game + 16) == kMultiplayer ? game + 16 + kRules : 0;
        Store32(entry + 644, Load8(rules + 267));
    }
    return ctx.r3.u32;
})

// Puts a player's character at another place, a little above the ground.
//   In:  r3 player; r4 passed on; r5 passed on; r6 the place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821DA3E0, player_place_unit, {
    constexpr uint32_t kAboveGround = 0x8275DD10, kLeavesSeat = 20;  // 0.0328
    const uint32_t player = ctx.r3.u32, target = ctx.r4.u32, onlyReachable = ctx.r5.u32, place = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t unit = Load32(Player(ctx, player) + 40);
    // Whoever sits in something gets out of it first
    if (Load32(Data(ctx, unit) + 16) != kNone)
        Call(ctx, base, unit_begin_plain_task, unit, kLeavesSeat);
    // The new place is a little higher, so that the feet aren't in the ground. (Aside it is moved by 0)
    const double above = Real(kAboveGround), aside = Single(above * Real(kZero));
    const uint32_t higher = frame.Address(0);
    const double x = Real(place), y = Real(place + 4), z = Real(place + 8);
    StoreFloat(higher + 8, Single(z + above));
    StoreFloat(higher, Single(aside + x));
    StoreFloat(higher + 4, Single(y + aside));
    return Call(ctx, base, player_move_next_to, player, target, higher, onlyReachable, 0u);
})

// Decides whether a player's character is hidden (active camouflage) and how well, from what they have picked up and the rules of the game.
//   In:  r3 player {.., +688 since when they are hidden, or 0, +692 for how many seconds, .., +740 (byte) what the rules say: 1 never, 2
//          badly, 3 well, 4 perfectly}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821DEBE8, player_update_camouflage, {
    constexpr uint32_t kBadly = 0x82022DC0, kWell = 0x82058670, kSeconds = 0x8202A1A4;  // 0.5; 0.67; 4
    constexpr uint32_t kIsHidden = 8, kWasHidden = 16, kHowWellChanged = 0x08000000;
    const uint32_t entry = Player(ctx, ctx.r3.u32), unit = Load32(entry + 40);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t bits = Load32(Data(ctx, unit) + 372);
    const bool wasHidden = (bits & kWasHidden) != 0, isHidden = (bits & (kIsHidden | kWasHidden)) != 0;
    double howWell = Real(kOne);
    bool hides = false, shows = false, atOnce = false;

    // What they have picked up lasts only for some time
    const int32_t since = int32_t(Load32(entry + 688));
    if (since > 0)
    {
        const uint32_t time = TlsSlot(ctx, kGameTime);
        const double ticks = ToReal(Load32(time + 12) - uint32_t(since));
        shows = !(Single(ticks * Real(time + 8)) < Real(entry + 692));
    }
    // In a match, the rules come before that
    if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && True(Call(ctx, base, game_engine_is_running)))
    {
        const bool mayHide = !isHidden || wasHidden;
        switch (Load8(entry + 740))
        {
        case 1:
            shows = shows || isHidden;
            break;
        case 2:
            hides = mayHide;
            howWell = Real(kBadly);
            shows = false;
            break;
        case 3:
            hides = mayHide;
            howWell = Real(kWell);
            shows = false;
            break;
        case 4:
            // This one can't be ended by shooting
            atOnce = true;
            hides = !isHidden || !wasHidden;
            shows = false;
            break;
        }
    }

    // It takes some seconds until nothing can be seen any more
    if (hides)
    {
        ctx.f1.f64 = Real(kSeconds);
        Call(ctx, base, object_begin_disappearing, unit, uint32_t(wasHidden), uint32_t(atOnce));
        const uint32_t now = Load32(entry + 40);
        StoreFloat(Data(ctx, now) + 860, howWell);
        return Call(ctx, base, object_changed, now, kHowWellChanged);
    }
    // And as long until it can be seen again
    if (shows)
    {
        ctx.f1.f64 = Real(kSeconds);
        return Call(ctx, base, unit_fade_restart, unit);
    }
    return ctx.r3.u32;
})

// Lets the players of a console that has joined the game move the characters that are there: finds for each of them the character with the
// same name, or the same controller, or any other.
//   In:  r3 the console's address (6 bytes); r4 16 members {+0 (byte) there, +1 (byte) moved by another console, +2 (16 bits) which user,
//        +4 which controller, .., +14 name (8 bytes)}, 296 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821DFAF0, players_assign_to_console, {
    constexpr uint32_t kIsConnected = kInputState + 18, kPlayerCount = 16, kMemberBytes = 296;
    const uint32_t address = ctx.r3.u32, members = ctx.r4.u32;
    GuestFrame frame(ctx, base, 512);
    // For each user of the new console: the controller, which player they get, and their name
    const uint32_t controllers = frame.Address(16), chosen = frame.Address(48), names = frame.Address(64);
    // For each player: the controller, the player's handle, and the name
    const uint32_t playerControllers = frame.Address(96), handles = frame.Address(160), playerNames = frame.Address(224);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        Store32(controllers + user * 4, kNone);
        Store32(chosen + user * 4, kNone);
        Store64(names + user * 8, 0);
    }
    int32_t found = 0;            // players who were on this console
    uint32_t players = 0;         // and which: a bit for each
    uint32_t consoleNumber = kNone;
    const auto CopyBytes = [](uint32_t to, uint32_t from, uint32_t count) {
        for (uint32_t i = 0; i < count; ++i)
            Store8(to + i, Load8(from + i));
    };
    // A place in the list of players, or 0 when nobody is there
    const auto PlayerAt = [&](uint32_t index) {
        const uint32_t table = TlsSlot(ctx, kPlayers);
        if (int32_t(index) >= int32_t(Load32(table + 56)))
            return 0u;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * index;
        return Load16(entry) == 0 ? 0u : entry;
    };

    // Which players are on this console? Take their users and controllers away
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t entry = PlayerAt(i);
        if (entry == 0)
        {
            Store32(handles + i * 4, kNone);
            Store32(playerControllers + i * 4, kNone);
            Store64(playerNames + i * 8, 0);
            continue;
        }
        const uint32_t handle = uint32_t(Load16(entry)) << 16 | i;
        uint32_t local = TlsSlot(ctx, tls::kPlayerMappingGlobals);
        const uint32_t userOf = kPlayerUsers + i * 4, controllerOf = kPlayerControllers + i * 4;
        if (Load32(local + userOf) != kNone)
        {
            Store32(handles + i * 4, handle);
            Store32(playerControllers + i * 4, Load32(local + controllerOf));
            CopyBytes(playerNames + i * 8, entry + 8, 8);
            ++found;
            players |= ShiftBit(i);
        }
        if (const uint32_t user = Load32(local + userOf); user != kNone)
        {
            if (Load32(local + kUserCharacters + user * 4) != kNone)
            {
                Call(ctx, base, player_control_begin, user, kNone);
                local = TlsSlot(ctx, tls::kPlayerMappingGlobals);
                Store32(local + kUserCharacters + user * 4, kNone);
            }
            Store32(local + kUserPlayers + user * 4, kNone);
            Store32(local + userOf, kNone);
            Store16(local, Load16(local) - 1);
        }
        if (const uint32_t controller = Load32(local + controllerOf); controller != kNone)
        {
            Store32(local + kControllerPlayers + controller * 4, kNone);
            Store32(local + controllerOf, kNone);
            Store16(local + 2, Load16(local + 2) - 1);
        }
        Call(ctx, base, player_mapping_forget_player, handle);
    }

    // None: take those of the console that the first player is on
    if (found == 0)
    {
        const uint32_t walk = frame.Address(32);
        BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
        if (True(Call(ctx, base, players_iterator_next_active, walk)))
            consoleNumber = uint32_t(Short(Load32(walk) + 26));
        for (uint32_t i = 0; consoleNumber != kNone && i < kPlayerCount; ++i)
        {
            const uint32_t entry = PlayerAt(i);
            if (entry == 0 || uint32_t(Short(entry + 26)) != consoleNumber)
                continue;
            Store32(playerControllers + i * 4, Load32(entry + 32));
            Store32(handles + i * 4, uint32_t(Load16(entry)) << 16 | i);
            CopyBytes(playerNames + i * 8, entry + 8, 8);
            ++found;
            players |= ShiftBit(i);
        }
    }

    // Who sits at the new console?
    uint32_t users = 0, usedControllers = 0;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        const uint32_t member = members + i * kMemberBytes;
        if (Load8(member) == 0 || Load8(member + 1) != 0)
            continue;
        const uint32_t user = uint32_t(Short(member + 2)), controller = Load32(member + 4);
        Store32(controllers + user * 4, controller);
        CopyBytes(names + user * 8, member + 14, 8);
        users |= ShiftBit(user);
        usedControllers |= ShiftBit(controller);
    }

    // Find a player for each: first by name, then by controller, then any
    enum : uint32_t { kByName, kByController, kAny, kWays };
    int32_t assigned = 0;
    uint32_t usersDone = 0, playersDone = 0;
    for (uint32_t way = 0; way < kWays; ++way)
    {
        for (uint32_t user = 0; user < kUsers; ++user)
        {
            const uint32_t userBit = ShiftBit(user), name = names + user * 8;
            if ((userBit & users) == 0 || (userBit & usersDone) != 0)
                continue;
            for (uint32_t i = 0; i < kPlayerCount; ++i)
            {
                if ((ShiftBit(i) & players) == 0 || (ShiftBit(i) & playersDone) != 0)
                    continue;
                if (way == kByName && Load64(playerNames + i * 8) != Load64(name))
                    continue;
                if (way == kByController && Load32(controllers + user * 4) != Load32(playerControllers + i * 4))
                    continue;
                Store32(chosen + user * 4, i);
                CopyBytes(name, playerNames + i * 8, 8);
                ++assigned;
                usersDone |= userBit;
                playersDone |= ShiftBit(i);
                break;
            }
        }
    }
    ctx.r3.u64 = kPlayerCount;

    // Players who are left over get users that nobody is yet, as long as there are any
    if (assigned < found)
    {
        for (uint32_t i = 0; i < kPlayerCount; ++i)
        {
            if ((ShiftBit(i) & players) == 0 || (ShiftBit(i) & playersDone) != 0)
                continue;
            uint32_t user = 0;
            while (user < kUsers && (ShiftBit(user) & users) != 0)
                ++user;
            if (user == kUsers)
                continue;
            // The controller they had, if it is plugged in; else any that is plugged in; else any
            uint32_t controller = kNone;
            for (int32_t tries = 0; tries < 3 && controller == kNone; ++tries)
            {
                for (uint32_t k = 0; k < kUsers && controller == kNone; ++k)
                {
                    const bool isFree = (ShiftBit(k) & usedControllers) == 0;
                    const bool isHis = tries >= 1 || k == Load32(playerControllers + i * 4);
                    if (isFree && isHis && (tries >= 2 || Load8(kIsConnected + k) != 0))
                        controller = k;
                }
            }
            Store32(controllers + user * 4, controller);
            CopyBytes(names + user * 8, playerNames + i * 8, 8);
            Store32(chosen + user * 4, i);
            playersDone |= ShiftBit(i);
            users |= ShiftBit(user);
            usersDone |= ShiftBit(user);
            usedControllers |= ShiftBit(controller);
        }
        ctx.r3.u64 = playerNames + kPlayerCount * 8;
    }

    // Note the console's address: {.., +12 the addresses of all consoles, 6 bytes each, +108 (byte) known, +109 this one's, +116 its
    // number}
    if (consoleNumber != kNone)
    {
        const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals);
        Store32(globals + 116, consoleNumber);
        Store8(globals + 108, 1);
    }
    const uint32_t globals = TlsSlot(ctx, tls::kPlayersGlobals);
    if (Load8(globals + 108) != 0)
    {
        Store8(globals + 108, 1);
        CopyBytes(globals + 109, address, 6);
        const uint32_t number = Load32(globals + 116);
        if (number != kNone)
        {
            CopyBytes(globals + (number + 2) * 6, address, 6);
            for (uint32_t i = 0; i < kPlayerCount; ++i)
            {
                const uint32_t entry = PlayerAt(i);
                if (entry != 0 && uint32_t(Short(entry + 26)) == Load32(globals + 116))
                    CopyBytes(entry + 20, globals + 109, 6);
            }
        }
    }

    // Connect users, controllers and players
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        if ((ShiftBit(user) & usersDone) == 0)
            continue;
        const uint32_t controller = Load32(controllers + user * 4), player = Load32(handles + Load32(chosen + user * 4) * 4);
        const uint32_t entry = Player(ctx, player);
        Store16(entry + 28, user);
        Store32(entry + 32, controller);
        Call(ctx, base, player_set_local_place, player, user);
        Call(ctx, base, player_mapping_set_controller, player, controller);
        Call(ctx, base, controller_set_player, user, player);
    }
    return ctx.r3.u32;
})

// When something changes at a vehicle or another thing that units sit in: tells each player's character that sits in it.
//   In:  r3 the vehicle {.., +12 the first thing in it, or -1}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E0738, vehicle_update_player_riders, {
    const uint32_t vehicle = ctx.r3.u32;
    // Nobody is in it
    if (vehicle == kNone || Load32(Data(ctx, vehicle) + 12) == kNone)
        return vehicle;
    GuestFrame frame(ctx, base, 48);
    const uint32_t walk = frame.Address(0);
    BeginTableSearch(walk + 4, TlsSlot(ctx, kPlayers));
    uint32_t result;
    // Only the characters of players count
    while (True(result = Call(ctx, base, players_iterator_next_active, walk)))
    {
        const uint32_t unit = Load32(Load32(walk) + 40);
        if (unit == kNone)
            continue;
        // In this vehicle, or in something that is itself in it (a turret on a vehicle)
        uint32_t seat = Load32(Data(ctx, unit) + 16);
        while (seat != kNone && seat != vehicle)
            seat = Load32(Data(ctx, seat) + 16);
        if (seat == vehicle)
            Call(ctx, base, unit_release_from_vehicle, unit);
    }
    return result;
})

// Notes where each viewer of a film looks from, to be able to go back there after a jump in the film.
//   In:  r3 where: for each of 4 users 128 bytes {the camera (112 bytes), +112 what kind, +116 which character, +120 (16 bits, as 32), +124
//        (byte) filled}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E1FE0, film_note_cameras, {
    constexpr uint32_t kCameraBytes = 968, kView = 272, kViewBytes = 112;
    const uint32_t notes = ctx.r3.u32;
    Call(ctx, base, memory_fill, notes, 0u, kUsers * 128);
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        // {.., +4 the camera (its first function says of what kind it is), .., +324 the time, +332 the character}
        const uint32_t director = FilmDirector(ctx, base, user);
        if (director == 0)
            continue;
        // {the camera, +112 its kind, +116 the character, +120, +124 (byte) there is something}
        const uint32_t note = notes + user * 128;
        Call(ctx, base, memory_copy, note, TlsSlot(ctx, tls::kObservers) + user * kCameraBytes + kView, kViewBytes);
        Store32(note + 112, CallMethod(ctx, base, director + 4, 0));
        Store32(note + 116, Load32(director + 332));
        Store8(note + 124, 1);
        Store32(note + 120, Load32(director + 324) & 0xFFFF);
    }
    return ctx.r3.u32;
})

// Loads the state of the game that a film begins with, or that is in it for jumping. When that fails the film ends.
//   Out: r3 is what graphics_chip_release leaves
// (name unconfirmed)
H3_REPLACE_INT(821E2780, film_load_state, {
    constexpr uint32_t kStateOfGame = 1;
    GuestFrame frame(ctx, base, 48);
    const uint32_t block = frame.Address(0), time = frame.Address(8);
    Store32(time, kNone);
    // Nobody else uses the graphics chip meanwhile, since the memory for its pictures changes, too
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    bool isLoaded = false;
    if (True(Call(ctx, base, saved_film_read_block_header, block)) && Load32(block) == kStateOfGame
        && True(Call(ctx, base, big_buffer_get, kBuffer)))
    {
        // Unpack it from the film into the buffer, and from there into the game's memory
        Store32(block, 0);
        const uint32_t size = Load32(kStoredBytes + 4), memory = Load32(kStoredBytes);
        if (True(Call(ctx, base, film_read_state_of_game, kFilm + 64, block, memory, size, block, time)))
        {
            Store32(kStoredBytes + 8, Load32(block));
            isLoaded = True(Call(ctx, base, stored_game_load, kBuffer));
        }
        // The game goes on from the moment to which the state belongs
        if (isLoaded && GameIsRunning(ctx))
        {
            const uint32_t menu = Load32(kSimulation + 20), now = Load32(time);
            Store8(menu + 53, 1);
            Call(ctx, base, simulation_set_next_step, menu, now, 1u);
        }
        Call(ctx, base, packed_state_release, kBuffer);
    }
    // Without a state there is nothing to show
    if (!isLoaded)
        Call(ctx, base, film_file_close);
    return Call(ctx, base, graphics_chip_release, taken);
})

// Theater mode, in each tick: does the jumps in the film that were asked for.
//   In:  r3 where to put (byte) 1 when the film has just been loaded anew
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E2B20, film_update_jumps, {
    // {.., +568 what was noted about cameras, .., +1080 for which moment, .., +1404 where the change of rounds or levels is}
    constexpr uint32_t kChange = kClipFile + 65536, kLoaded = 5, kAfterLoad = 6, kJumped = 15;
    const uint32_t isNew = ctx.r3.u32;
    const uint32_t goal = Load32(kFilmState + 520);
    if (goal != kNone && int32_t(goal) <= int32_t(Load32(kFilmTick)))
    {
        // It is at the goal or behind it: go back to the mark before
        const uint32_t mark = Call(ctx, base, note_list_find_before, kFilmStates + 4, goal, 0u);
        if (mark != kNone)
            Call(ctx, base, film_jump_to, mark);
        if (True(Call(ctx, base, film_is_watched)))
        {
            const uint32_t step = Load32(kChange + 1404);
            if (step == kLoaded)
            {
                Store32(kChange + 1404, kAfterLoad);
            }
            else if (step == kJumped && Load32(kFilmTick) == Load32(kChange + 1080))
            {
                // Put the cameras back to where they were
                Call(ctx, base, cameras_restore, kChange + 568);
                Call(ctx, base, film_clip_forget);
                Store8(isNew, 1);
            }
        }
        Call(ctx, base, film_update_fast_forward, Load32(kFilmTick));
    }
    else if (const uint32_t steps = Load32(kFilmState + 528); steps != 0)
    {
        // So many marks forward or back
        const uint32_t mark = Call(ctx, base, film_find_jump_target, steps);
        if (mark != kNone)
            Call(ctx, base, film_jump_to, mark);
    }
    else
    {
        // To the beginning, or to a certain mark
        const uint32_t mark = Load32(kFilmState + 532);
        ctx.r3.u64 = 0;
        if (mark != kNone)
        {
            if (mark == 0)
                Store32(kFilmState + 540, 0);
            const bool exists = Load8(kFilmStates + mark * 24 + 27) != 0;
            if ((!exists || !True(Call(ctx, base, film_jump_to, mark))) && Load8(kFilmState + 584) == 0)
            {
                // That failed: the film is over, and why
                Store8(kFilmState + 584, 1);
                Store32(kFilmState + 588, 13);
            }
        }
    }

    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t director = FilmDirector(ctx, base, user);
        if (director == 0)
            continue;
        Store8(director + 344, 0);
        const uint32_t directors = TlsSlot(ctx, tls::kDirectors);
        StoreFloat(directors + 1460, ppc::Neg(Real(kFilmFadeInTime)));
        StoreFloat(directors + 1464, ppc::Neg(Real(kFilmFadeInTime)));
    }
    Store32(kFilmState + 528, 0);
    Store32(kFilmState + 532, kNone);
    return ctx.r3.u32;
})

// Theater mode: shows a message for as long as the film runs forward to the moment that the viewer has asked for, and takes it away after.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E2F00, film_show_jump_message, {
    constexpr uint32_t kLayer = 4, kIsShown = kFilmState + 594, kClose = 192;
    bool isJumping = false;
    // Is there a moment to which it goes, and is it still ahead?
    if (True(Call(ctx, base, game_is_playback)))
    {
        const uint32_t goal = Call(ctx, base, game_or_film_position_get);
        isJumping = goal != kNone && int32_t(Load32(kFilmTick)) < int32_t(goal);
    }
    const bool isShown = Load8(kIsShown) != 0;
    if (isJumping == isShown)
        return ctx.r3.u32;

    // The message is a small screen of its own
    const uint32_t screen = Call(ctx, base, slot_list_find_last, vars::kMenus, kLayer, menu::kInProgressMiniMe);
    if (!isJumping)
    {
        if (screen != 0)
            CallMethod(ctx, base, screen, kClose, 0u, 1u);
        Store8(kIsShown, 0);
        return ctx.r3.u32;
    }
    if (screen != 0)
        return screen;
    // Ask for a new one. It says "preparing a clip"
    const uint32_t memory = Call(ctx, base, menu_memory_allocate, 72u);
    if (memory == 0)
        return 0u;
    const uint32_t message = Call(ctx, base, progress_request_construct, memory, menu::kInProgressMiniMe, 255u, kLayer,
        menu::kFilmSnippetPreparingTitle, menu::kFilmSnippetPreparingMessage);
    if (message == 0)
        return 0u;
    Call(ctx, base, menu_message_post, message);
    Store8(kIsShown, 1);
    return ctx.r3.u32;
})

// Theater mode, after a jump: gives each viewer who hasn't got one yet a camera that flies freely.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E3138, film_begin_free_cameras, {
    constexpr uint32_t kFreeCamera = 7, kUsersDone = kFilmState + 540;
    // Nothing to do without a jump
    if (Load32(kFilmState + 536) == kNone)
        return ctx.r3.u32;
    for (uint32_t user = 0; user < kUsers; ++user)
    {
        const uint32_t director = FilmDirector(ctx, base, user);
        // One bit for each viewer who is done
        if (director == 0 || (Load32(kUsersDone) & ShiftBit(user)) != 0)
            continue;
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, director_set_camera, director, kFreeCamera, ctx.r5.u32, 0u);
        Store32(kUsersDone, Load32(kUsersDone) | ShiftBit(user));
    }
    return ctx.r3.u32;
})

// Begins with the main menu: prepares the threads, and loads the map that the menu is in.
//   Out: r3 is what graphics_chip_release leaves
// (name unconfirmed)
H3_REPLACE_INT(821E4320, main_begin_menu, {
    constexpr uint32_t kIsBeginning = 0x8319A3F4;
    GuestFrame frame(ctx, base, 63616 - 80);
    const uint32_t taken = Call(ctx, base, graphics_chip_take);
    Call(ctx, base, shared_list_clear_2048, TlsSlot(ctx, tls::kObjectMessages));
    Call(ctx, base, thread_notes_clear, 0u);
    Call(ctx, base, shared_list_clear_256, TlsSlot(ctx, tls::kDecalMessages));
    Call(ctx, base, level_end_and_change_memory, 0u);
    if (Load8(kIsBeginning) == 0)
    {
        // The description of a game takes 63 KB
        const uint32_t game = frame.Address(0);
        Call(ctx, base, game_description_clear, game);
        Store8(kIsBeginning, 1);
        Call(ctx, base, game_options_make_for_menu, game);
        Call(ctx, base, level_begin, game);
        Store8(kIsBeginning, 0);
    }
    else
    {
        // Loading the menu has led here again, so there is something wrong with it
        Call(ctx, base, memory_stage_push_twice);
        Store8(kMainRequests + 2, 1);
        Call(ctx, base, game_stop_for_bad_disc);
    }
    return Call(ctx, base, graphics_chip_release, taken);
})

// Asks for going to the main menu. If its map runs already, there is nowhere to go; then only the time is noted.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E4640, main_request_menu, {
    GuestFrame frame(ctx, base, 63600 - 80);
    // It was asked for already
    if (Load8(kMainRequests + 2) != 0)
        return ctx.r3.u32;
    const uint32_t mayAsk = Call(ctx, base, game_in_progress);
    // The main menu is there: it counts as if somebody had just pressed a button
    if (True(mayAsk) && Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu)
    {
        const uint32_t request = Load32(kMenuState + 8);
        atomics::Barrier();
        atomics::Exchange(base, kMenuState + 12, request);
        return mayAsk;
    }
    // Otherwise: the menu is a level, too, so describe a game with it and begin that
    const uint32_t game = frame.Address(0);
    Call(ctx, base, game_description_clear, game);
    Call(ctx, base, game_options_make_for_menu, game);
    Call(ctx, base, game_options_make_map_valid, game);
    return Call(ctx, base, main_request_next_game, game);
})

// Finds the campaign that a map belongs to, by a part of the name of the map's file.
//   In:  r3 a text
//   Out: r3 = the campaign's number, or -1
// (name unconfirmed)
H3_REPLACE_INT(821E53F0, campaign_find_by_map_name, {
    constexpr uint32_t kLockBytes = 36, kMostMaps = 64, kFileName = 328;
    const uint32_t text = ctx.r3.u32;
    // The list of campaigns isn't loaded yet
    if (Load8(kCampaigns + 1794) == 0)
        return kNone;
    GuestFrame frame(ctx, base, 1024 - 80);
    // New maps can come at any time, so nobody else may change the lists meanwhile
    Call(ctx, base, lock_take, kMapNamesLock);
    const uint32_t search = frame.Address(4), map = frame.Address(16);
    BeginTableSearch(search, Load32(kCampaigns));
    uint32_t result = kNone;
    for (uint32_t campaign = Call(ctx, base, data_iterator_next, search); campaign != 0 && result == kNone;
        campaign = Call(ctx, base, data_iterator_next, search))
    {
        // {.., +4 its number, .., +392 its maps}
        for (uint32_t i = 0; i < kMostMaps; ++i)
        {
            const uint32_t id = Load32(campaign + 392 + i * 4);
            // The end of its list
            if (id == kNone)
                break;
            if (!True(Call(ctx, base, level_table_find, Load32(kCampaigns + 4), id, map)))
                continue;
            // Is the text a part of the file's name?
            if (Call(ctx, base, csstrstr, map + kFileName, text) != 0)
            {
                result = Load32(campaign + 4);
                break;
            }
        }
    }
    // Let the lock go: count its depth down and tell the console
    const uint32_t lock = kLocks + kMapNamesLock * kLockBytes;
    atomics::Add(base, lock + 8, -1);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
    return result;
})

// Gives the name of a map's file.
//   In:  r3 which campaign, or -1 for the maps of multiplayer; r4 the map's number; r5 where to put the text; r6 for how many letters
//   Out: r3 = r5
// (name unconfirmed)
H3_REPLACE_INT(821E5A18, map_get_file_name, {
    constexpr uint32_t kMainMenu = 0x10231971, kFileName = 328;
    const uint32_t campaign = ctx.r3.u32, map = ctx.r4.u32, text = ctx.r5.u32, size = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    // New maps can come at any time, so nobody else may change the lists meanwhile
    Call(ctx, base, lock_take, kMapNamesLock);
    Store8(text, 0);
    // The menu has its name in another place
    uint32_t name = kCampaigns + 344;
    if (map != kMainMenu)
    {
        // There are two lists: one of campaign maps and one of maps for matches
        const uint32_t search = frame.Address(4);
        BeginTableSearch(search, Load32(kCampaigns + (campaign == kNone ? 12 : 4)));
        uint32_t entry;
        do
            entry = Call(ctx, base, data_iterator_next, search);
        while (entry != 0 && Load32(entry + 4) != map);
        name = entry == 0 ? 0 : entry + kFileName;
    }
    if (name != 0)
    {
        Call(ctx, base, csstrncpy, text, name, size);
        Store8(text + size - 1, 0);
    }
    Call(ctx, base, lock_release, kMapNamesLock);
    return text;
})

// Fills the head of a file that players can save and share: a film, a picture, a changed map, rules of a game.
//   In:  r3 where to put the head {+0 number (64 bits), +8 name (16 letters), +40 description, +168 author (16 letters of 8 bits), +184
//        kind, +188 (byte) the author is online, +192 the author's number, +200 size, +208 when, .., +220, +224, +232 none, ..}; r4 which
//        user, 0 to 3, or -1; r5 kind; r6 name; r7 description; r8 number (64 bits), when the file comes with the game, or 0; r9 size (64
//        bits)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E8A58, saved_file_make_head, {
    constexpr uint32_t kHeadBytes = 248, kUserBytes = 2512, kOnlineName = 2448, kEmpty = 0x82000A74;
    constexpr uint32_t kAccounts = kOwnReports + 256, kAccountBytes = 392, kMakersName = 0x1022F, kNameLetters = 16, kHasPlace = 4;
    const uint32_t head = ctx.r3.u32, which = ctx.r4.u32, kind = ctx.r5.u32, name = ctx.r6.u32, description = ctx.r7.u32;
    const uint64_t number = ctx.r8.u64, size = ctx.r9.u64;
    GuestFrame frame(ctx, base, 2224 - 80);
    // Room for a name with 1024 letters
    const uint32_t makers = frame.Address(0);
    Call(ctx, base, memory_fill, head, 0u, kHeadBytes);
    // 2512 bytes for each user of the console
    const uint32_t user = which <= 3 ? kConsoleUsers + which * kUserBytes : 0;
    Store16(makers, 0);

    // Who made it?
    uint32_t author = kEmpty, isOnline = 0;
    uint64_t account = 0;
    if (number == 0)
    {
        // A file without a number is by the makers of the game; their name is one of the game's texts
        Store16(makers, 0);
        const uint32_t texts = Call(ctx, base, user_interface_shared_globals_get);
        if (texts != 0 && Load32(texts + 28) != kNone && True(Call(ctx, base, text_list_read, Load32(texts + 28), kMakersName, makers)))
            author = makers;
    }
    else if (user != 0 && True(Call(ctx, base, user_is_present, user)))
    {
        if (True(Call(ctx, base, local_user_is_online, user)))
            author = user + kOnlineName;
        const int32_t controller = Short(user + 2);
        if (controller >= 0 && controller < 4)
            account = Load64(kAccounts + uint32_t(controller) * kAccountBytes);
        isOnline = Call(ctx, base, local_user_is_online, user);
    }

    Store64(head, number);
    // The name has at most 16 letters, with its end
    const uint32_t nameAt = head + 8;
    for (uint32_t i = 0; i < kNameLetters; ++i)
    {
        const uint32_t letter = Load16(name + i * 2);
        Store16(nameAt + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(nameAt + (kNameLetters - 1) * 2, 0);
    Call(ctx, base, string16_to_utf8, description, head + 40, 128u);

    // The author's name has only simple letters; any other becomes a question mark
    for (uint32_t i = 0; i < kNameLetters; ++i)
    {
        const uint32_t letter = Load16(author + i * 2);
        Store8(head + 168 + i, i == kNameLetters - 1 ? 0 : letter > 127 ? '?' : letter);
        if (letter == 0)
            break;
    }
    Store32(head + 184, kind);
    Store8(head + 188, isOnline);
    Store64(head + 192, account);
    Store64(head + 200, size);
    // When it was made, and the numbers that nothing is known about yet
    Call(ctx, base, time_get_seconds, 0u);  // the time now
    Store64(head + 208, ctx.r3.u64);
    Store32(head + 216, 0);
    Store32(head + 228, 0);
    Store16(head + 238, 0);
    Store64(head + 240, 0);
    Store32(head + 220, kNone);
    Store32(head + 224, kNone);
    Store32(head + 232, kNone);
    Store16(head + 236, 0xFFFF);
    // Rules of a match: note which kind of match
    uint32_t result = Call(ctx, base, stored_kind_get_group, kind);
    if (result == kHasPlace)
    {
        result = Call(ctx, base, list_kind_to_rules_kind, Call(ctx, base, stored_kind_to_list_kind, kind));
        Store32(head + 228, result);
    }
    return result;
})

// Takes a certain place in a table, if it is free (on a console that joins a game everything has to be at the same place as on the others).
//   In:  r3 table {.., +32 how many places, +36 how large each, .., +56 how many are looked at, +60 how many are taken, .., +68 the
//        entries, +72 a bit for each place}; r4 which place
//   Out: r3 = the handle of the new entry, or -1
// (name unconfirmed)
H3_REPLACE_INT(821EC680, data_new_at_index, {
    const uint32_t table = ctx.r3.u32, index = ctx.r4.u32;
    if (int32_t(index) < 0 || int32_t(index) >= int32_t(Load32(table + 32)))
        return kNone;
    const uint32_t entry = Load32(table + 36) * index + Load32(table + 68);
    // Somebody has the place already: its first number isn't 0
    if (Load16(entry) != 0)
        return kNone;
    // Mark it as taken; 32 places in each word
    const uint32_t bits = Load32(table + 72) + (index >> 5) * 4;
    Store32(bits, Load32(bits) | ShiftBit(index & 31));
    Store32(table + 60, Load32(table + 60) + 1);
    if (int32_t(index) >= int32_t(Load32(table + 56)))
        Store32(table + 56, index + 1);
    Call(ctx, base, datum_initialize, table, entry);
    // The handle has the entry's own number above, which is different each time that a place is used again
    return uint32_t(Load16(entry)) << 16 | index;
})
