// Small functions from many places: players, teams, controllers, file names, the graphics device and object physics.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "interface/widget_kinds.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"

#include <cstdint>
#include <optional>

namespace widgets = h3::native::interface::widgets;  // the kinds of the parts of a menu page
namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82088DF8, upload_buffer_end_use);
H3_GAME_FUNCTION(82088EF8, resource_list_release);
H3_GAME_FUNCTION(8208A4C8, user_is_signed_in);
H3_GAME_FUNCTION(8208A588, controller_get_sign_in_state);
H3_GAME_FUNCTION(8208AA70, network_get_cable_state);
H3_GAME_FUNCTION(8208B288, menu_page_find_for_controller);
H3_GAME_FUNCTION(8208E2A8, music_game_may_play);
H3_GAME_FUNCTION(8208FCD0, string_begins_with);
H3_GAME_FUNCTION(8208FD80, string_copy_part);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(82112470, object_is_affected_by_phantom_volumes);
H3_GAME_FUNCTION(82147618, device_begin_command_part);
H3_GAME_FUNCTION(82189498, text_drawer_prepare);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821BB730, object_physics_body_create);
H3_GAME_FUNCTION(821BB950, object_and_attached_create_bodies);
H3_GAME_FUNCTION(82278020, game_engine_teams_are_enemies);
H3_GAME_FUNCTION(8248BFA0, widget_find_child);
H3_GAME_FUNCTION(8254CA40, squad_update_state);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load8;
    using objects::Load16;
    using objects::Load32;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kZero = 0x8202251C;  // 0.0
    constexpr uint32_t kOne = 0x820221FC;  // 1.0

    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    void Store8(uint32_t address, uint32_t value) { h3::GuestRef<uint8_t>(address) = uint8_t(value); }
    void Store32(uint32_t address, uint32_t value) { h3::GuestRef<uint32_t>(address) = value; }
    bool Truth(uint32_t result) { return (result & 0xFF) != 0; }  // a returned bool
}

// Counts the players who are in the game.
//   In:  nothing
//   Out: r3 = how many
// (name unconfirmed)
H3_REPLACE_INT(82098870, players_count_active, {
    GuestFrame buffer(ctx, base, 32);
    // Set up a cursor over all players on the stack
    uint32_t iterator = buffer.Address(4), count = 0;
    Store32(iterator, objects::TlsSlot(ctx, tls::kPlayers));
    Store32(iterator + 4, kNone);
    Store32(iterator + 8, kNone);
    while (uint32_t player = Call(ctx, base, data_iterator_next, iterator))
        // Flag 1 on and flag 2 off: is in the game and hasn't left
        if ((Load32(player + 4) & 3) == 1)
            count++;
    return count;
})

// Sets up a new list of objects to draw.
//   In:  r3 the list's memory
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82192118, render_object_list_constructor, {
    uint32_t list = ctx.r3.u32;
    // First the general kind of list; then the address of this kind's functions (its C++ vtable). That is how C++
    // builds objects
    Call(ctx, base, text_drawer_prepare, list);
    Store32(list, 0x8204AE74);  // its functions
    // Everything starts empty
    for (uint32_t offset : { 256u, 260u, 264u, 268u, 284u, 288u, 2084u })
        Store32(list + offset, 0);
    Store8(list + 276, 0);
    Store32(list + 272, Load32(kOne));
    Store32(list + 280, kNone);
    // The entries themselves
    Call(ctx, base, memory_fill, list + 292, 0u, 1792u);
    return list;
})

// Tells whether this console can use the online service: its network cable is plugged in, somebody is signed in to the service, and the
// service has answered.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208A9D8, console_is_online, {
    bool online = Call(ctx, base, network_get_cable_state) != 0, signedIn = Load8(kMenuMessages + 204) != 0;
    // Is anybody signed in? State 2 is signed in to Xbox Live
    for (uint32_t i = 0; !signedIn && i < 4; i++)
        signedIn = Call(ctx, base, controller_get_sign_in_state, i) == 2;
    return online && signedIn && Load8(0x828086B6) != 0 ? 1 : 0;
})

// Makes a file's path short enough to show: without its first 8 letters when it begins in a certain way.
//   In:  r3 path; r4 where to put it (80 letters at most)
//   Out: r3 is what the last copy left
// (name unconfirmed)
H3_REPLACE_INT(8208FC38, path_make_short, {
    uint32_t path = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame buffer(ctx, base, 544);
    uint32_t text = buffer.Address(0), copy = buffer.Address(256);
    Call(ctx, base, csstrncpy, text, path, 256u);
    // A copy can be cut off, so put a 0 at its end
    Store8(text + 255, 0);
    // It begins with it: copy what comes after the 8 letters
    if (Truth(Call(ctx, base, string_begins_with, text, 0x82000E0Cu)))
    {
        Call(ctx, base, csstrncpy, copy, path, 256u);
        Store8(copy + 255, 0);
        uint32_t length = Call(ctx, base, string_length_256, text);
        Call(ctx, base, string_copy_part, copy, 8u, length - 8, text);
    }
    uint32_t result = Call(ctx, base, csstrncpy, out, text, 80u);
    Store8(out + 79, 0);
    return result;
})

// Whether two teams fight each other.
//   In:  r3 and r4 the teams
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8209C9F8, teams_are_enemies, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    uint32_t mode = Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 16);
    // In multiplayer the kind of game decides
    if (mode == 2)
        return Call(ctx, base, game_engine_teams_are_enemies, a, b);
    // One's own team never is
    if (a == b)
        return 0;
    // Outside the campaign, or for teams the campaign doesn't know, everybody else is
    if (mode != 1 || a > 15 || b > 15)
        return 1;
    // In the campaign there is a table with one bit for each pair of 16 teams. The bit says that they are friends,
    // so turn it round (^ 1)
    uint32_t bit = a * 16 + b;
    return (Load32(objects::TlsSlot(ctx, tls::kAllegiances) + (bit / 32 + 89) * 4) >> (bit % 32) & 1) ^ 1;
})

// Lets new characters appear for each squad that is waiting for them.
//   In:  nothing
//   Out: r3 is what the last call left
// (name unconfirmed)
H3_REPLACE_INT(820A9A98, squads_update_spawning, {
    uint32_t result = ctx.r3.u32;
    // The AI is switched off
    if (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return result;
    GuestFrame buffer(ctx, base, 64);
    // Set up a cursor over all squads on the stack
    uint32_t iterator = buffer.Address(4);
    Store32(iterator, objects::TlsSlot(ctx, tls::kSquads));
    Store32(iterator + 4, kNone);
    Store32(iterator + 8, kNone);
    // Ask again each time: something in the loop can switch the AI off
    while (Load8(objects::TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        uint32_t squad = Call(ctx, base, data_iterator_next, iterator);
        result = Load32(iterator + 4) & 0xFFFF;
        if (squad == 0)
            break;
        // This squad is waiting
        if ((Load16(squad + 2) & 0x100) != 0)
            result = Call(ctx, base, squad_update_state, result);
    }
    return result;
})

// Puts an object into the physics simulation (again).
//   In:  r3 object; r4 1 for all that is attached to it as well; r5 1 to do it even when the object isn't active
//   Out: r3 is what the last function left, or as it came
// (name unconfirmed)
H3_REPLACE_INT(821BBD00, object_reconnect_physics, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object);
    bool tree = Truth(ctx.r4.u32);
    // It isn't active
    if (!Truth(ctx.r5.u32) && (Load8(header + 2) & 1) == 0)
        return object;
    // Does this kind of object take part in physics at all?
    uint32_t isAffectedByPhantomVolumes = Call(ctx, base, object_is_affected_by_phantom_volumes, object, Load32(Load32(header + 12)));
    if (!Truth(isAffectedByPhantomVolumes))
        return isAffectedByPhantomVolumes;
    return tree ? Call(ctx, base, object_and_attached_create_bodies, object) : Call(ctx, base, object_physics_body_create, object);
})

// Finds the user who plays with a controller.
//   In:  r3 controller, or NONE
//   Out: r3 = the user's number, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8208B0E8, signed_in_user_find, {
    uint32_t controller = ctx.r3.u32;
    for (uint32_t i = 0; controller != kNone && i < 4; i++)
    {
        // Four users with 2512 bytes each
        uint32_t user = kConsoleUsers + i * 2512;
        // Is there anybody?
        bool present = Truth(Call(ctx, base, user_is_signed_in, user)) || (Load16(user) & 4) != 0;
        if (present && uint32_t(Short(user + 2)) == controller)
            return i;
    }
    return kNone;
})

// Whether the player hears their own music, which they have chosen in the console's menu. The game must be silent with its own music then.
//   In:  nothing
//   Out: r3 = 1 if the system says that the game has no right to play music (and none of the game's short films runs), else 0
// (name unconfirmed)
H3_REPLACE_INT(8208E208, user_plays_own_music, {
    GuestFrame buffer(ctx, base, 32);
    Store32(buffer.Address(0), 0);
    if (Call(ctx, base, music_game_may_play, buffer.Address(0)) != 0 || Load32(buffer.Address(0)) != 0)
        return 0;
    // While one of the game's short films runs (both flags are set), its sound goes first
    return Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0 ? 0 : 1;
})

// Tells the GPU how to store depth for a format.
// Commands for the GPU are written one after another into a buffer; +48 of the device is where the next one goes.
//   In:  r3 device; r4 format
//   Out: r3 = the device, or what sub_82147618<D3D_Kick> left
// (name unconfirmed)
H3_REPLACE_INT(82193660, device_write_depth_state, {
    uint32_t device = ctx.r3.u32, out = Load32(device + 48), result = device;
    bool special = ctx.r4.u32 == 0x28280136;
    // The buffer is full: hand it to the GPU and start a new one
    if (out > Load32(device + 56))
        out = result = Call(ctx, base, device_begin_command_part, device);
    // A command (0xC0022100) that changes some bits of register 6209 (`and` with the first number, then `or`), and a
    // plain write to register 6448
    for (uint32_t word : { 0xC0022100u, 6209u, uint32_t(-1793), special ? 0x100u : 0u, 6448u, special ? 3u : 0u })
        Store32(out += 4, word);
    Store32(device + 48, out);
    return result;
})

// Gives back what a thread used for reading resources.
//   In:  r3 state (1 while it is held)
//   Out: r3 is what the last function left; the state is 0
// (name unconfirmed)
H3_REPLACE_INT(82088D50, thread_scratch_release, {
    uint32_t state = ctx.r3.u32;
    if (Load32(state) != 1)
        return state;
    // Every thread has 256 bytes of its own
    uint32_t result = Call(ctx, base, memory_fill, kStructureTable + objects::TlsSlot(ctx, tls::kThreadIndex) * 256, 0u, 256u);
    uint32_t globals = Load32(kResourceStore + 8);
    // There is a cache: give the entry back that this thread held
    if (Load32(globals + 40) != kNone)
    {
        uint32_t cache = globals + 0x30000 - 20448, entry = Call(ctx, base, upload_buffer_end_use, cache, 0u);
        result = Call(ctx, base, resource_list_release, Load32(cache + 100), entry);
    }
    Store32(state, 0);
    return result;
})

// Whether an object can be put back to where it started.
//   In:  r3 object
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821BA488, object_can_be_reset, {
    uint32_t object = ctx.r3.u32, header = Header(ctx, object), type = Load8(header + 3);
    // Only bipeds, vehicles and crates
    if (type != 0 && type != 1 && type != 12)
        return 0;
    // A biped with flag 4 has to pass one more test
    if (type == 0 && (Load32(Load32(header + 12) + 276) & 4) != 0)
        return uint16_t(Call(ctx, base, unit_state_ask_at_32, object)) == 0 ? 1 : 0;
    return 1;
})

// Reads a player's setting from the menus and keeps it for the game.
//   In:  r3 player 0 to 3, or 255 for the one place all share
//   Out: r3 is what the last function left; the setting at 0x828C4934, 4 bytes for each
// (name unconfirmed: that it is the look setting is a guess)
H3_REPLACE_INT(8208B1E0, controller_update_look_setting, {
    uint32_t user = ctx.r3.u32, value = Load32(kZero);
    if (user > 3 && user != 255)
        return user;
    // Find the player's menu, then the widget 669 in it, and take its value. Without them it is 0
    uint32_t foundForController = Call(ctx, base, menu_page_find_for_controller, user);
    if (foundForController != 0)
        foundForController = Call(ctx, base, widget_find_child, foundForController, widgets::kText, names::kTitle);
    if (foundForController != 0)
        value = Load32(foundForController + 112);
    Store32(0x828C4934 + (user == 255 ? 4 : user) * 4, value);
    return foundForController;
})
