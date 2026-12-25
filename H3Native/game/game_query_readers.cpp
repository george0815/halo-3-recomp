// Small questions about the game: players, teams, saved films, sounds, resources and text (docs/ROADMAP.md 6.3).
//
// Almost everything here only reads. Several look at the "multiplayer engine", the part of the game that keeps
// the rules and the score (game state slot 100); it only exists while a multiplayer game runs.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_82098308);  // simulation_is_active
PPC_EXTERN_FUNC(sub_820A4288);  // game_is_single_player_mode
PPC_EXTERN_FUNC(sub_820A67D8);  // request_is_pending
PPC_EXTERN_FUNC(sub_8211A438);  // tan: tangent
PPC_EXTERN_FUNC(sub_8221C388);  // map_variant_object_definition_get
PPC_EXTERN_FUNC(sub_8231C7E0);  // object_try_and_get_2
PPC_EXTERN_FUNC(sub_82277EE8);  // engine_has_teams

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kCache = 0x8274B898;  // +8 leads to what is known about the loaded file

    // Bits are kept 32 to a word: index >> 5 is the word, index & 31 the bit in it
    bool BitAt(uint32_t bits, uint32_t index) { return (Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0; }
    uint32_t Player(const PPCContext& ctx, uint32_t player)
    {
        return Load32(objects::TlsSlot(ctx, 96) + 68) + (player & 0xFFFF) * 880;
    }
    // The multiplayer game's data while one of the ten kinds of games is going on, or else 0
    uint32_t Engine(const PPCContext& ctx)
    {
        uint32_t engine = objects::TlsSlot(ctx, 100);
        // The state says which kind of multiplayer game runs (1 to 10). Each kind has an entry in a table
        int32_t state = int32_t(Load32(engine + 81228));
        return state >= 1 && state <= 10 && Load32(0x827C5F00 + uint32_t(state) * 4) != 0 ? engine : 0;
    }
    // Whether what happens in this game counts
    bool GameCounts(const PPCContext& ctx)
    {
        uint32_t globals = objects::TlsSlot(ctx, 128);
        // Slot 128 is the game globals: +1 loaded, +0 still loading, +16 the kind of game, +21 the kind of map
        return globals != 0 && Load8(globals + 63520) != 0 && Load8(globals) == 0 && Load8(globals + 1) != 0
            && Load32(globals + 16) != 3 && Load8(globals + 21) != 3;
    }
    bool ResultIsUsable(uint32_t result)  // 821EE9B0
    {
        uint32_t handle = Load32(result + 112), state = Load32(result + 104);
        // Neither 0 nor NONE, and in a state that has a result
        return handle != 0 && handle != kNone && (state == 1 || state == 2);
    }
    // A list's end (+128 from 0 to 15, +132 against the count at +64).
    bool SetIteratorInside(uint32_t iterator)
    {
        // There are 16 sets. How many bits each has is kept after their 16 addresses, so at (set + 16) * 4
        int32_t set = int32_t(Load32(iterator + 128));
        return set < 16 && int32_t(Load32(iterator + 132)) < int32_t(Load32(iterator + uint32_t(set + 16) * 4));
    }
    // An entry's handle in a list of 88-byte elements: the first or second index of its pair (16 bytes, +20), NONE
    // for -1.
    uint32_t PairHandle(const PPCContext& ctx, uint32_t which)
    {
        uint32_t list = Load32(ctx.r3.u32);
        // Entries are 16 bytes and start with two 16-bit indices; `which` says which of them
        int32_t index = Short(Load32(list + 20) + ctx.r4.u32 * 16 + which * 2);
        if (index == -1)
            return kNone;
        // The original takes the difference of two element addresses.
        // An odd calculation, and the comment above it says why. The result is the number of elements from this one
        // to the end of the list
        int32_t bytes = int32_t((Load32(list + 8) - uint32_t(index)) * 88);
        return uint32_t(bytes / 88) << 16 | uint32_t(index);
    }
}

// Tells whether a character takes twice the width of a letter, as Korean, Chinese and Japanese ones do.
//   In:  r3 the character
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821AB5C0, character_is_wide, {
    int32_t c = ctx.r3.s32;
    return (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3000 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF)
            || ctx.r3.u32 - 0xFF00 <= 220
        ? 1u
        : 0u;
})

// Finds where the data of a sound that is playing starts.
//   In:  r3 playback {+36 its table, +42 which of its own entries}
//   Out: r3 = the data of the entry marked 'play' in the table, else of its own entry
// (name unconfirmed)
H3_REPLACE_INT(821B1B68, sound_playback_data_get, {
    // The playback's table has a list of {name, value} pairs
    uint32_t table = Load32(ctx.r3.u32 + 36), entries = Load32(table + 12), list = Load32(table + 20), found = kNone;
    for (int32_t i = 0; i < int32_t(Load32(table + 16)); i++)
        // 0x706C6179 is the letters "play" as one number
        if (Load32(list + uint32_t(i) * 8) == 0x706C6179)
            found = Load32(list + uint32_t(i) * 8 + 4);
    // That pair's value says which entry to use (8 bytes each, the address at +4)
    uint32_t data = found != kNone ? Load32(entries + uint32_t(int32_t(int16_t(uint16_t(found))) * 8) + 4) : 0;
    // Its data starts at +12. Without a "play" pair (or without data), use the playback's own entry, at +40
    return data != 0 ? data + 12 : Load32(entries + uint32_t(Short(ctx.r3.u32 + 42) * 8) + 4) + 40;
})

// Tells whether a resource (a texture, sound or model part loaded from disc) must stay in memory now.
//   In:  r3 cache; r5 which resource
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B2790, cache_resource_is_locked, { return BitAt(ctx.r3.u32 + 164496, ctx.r5.u32 & 0xFFFF) ? 1u : 0u; })

// Tells whether a resource is in memory and not locked.
//   In:  r3 cache; r5 which resource
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B27C8, cache_resource_is_ready, {
    uint32_t index = ctx.r5.u32 & 0xFFFF;
    return !BitAt(ctx.r3.u32 + 164496, index) && BitAt(ctx.r3.u32 + 168592, index) ? 1u : 0u;
})

// Gives the first element of one of the cache's lists.
//   In:  r3 cache; r4 which list: NONE is the first one, 0 to 2 the ones after it; anything else the last one
//   Out: r3 = the element's address
// (name unconfirmed)
H3_REPLACE_INT(821B3368, cache_list_first_get, {
    // Adding 1 makes NONE (-1) list 0
    uint32_t cache = ctx.r3.u32, list = ctx.r4.u32 + 1;
    // The lists' first handles are together at +176316 (44079 * 4); the last one is somewhere else, at +80
    uint32_t handle = ctx.r4.u32 == uint32_t(-2) || list == 4 ? Load32(cache + 80) : Load32(cache + (list + 44079) * 4);
    // Elements are 28 bytes; the low 16 bits of a handle are its place
    return Load32(Load32(cache + 176336) + 68) + (handle & 0xFFFF) * 28;
})

// Copies where a resource is stored in the map file.
//   In:  r3 cache; r4 the resource
//   Out: r5 64 bytes; r3 = 1, or 0 when it isn't in this map file (it is in a shared one, or has no place)
// (name unconfirmed)
H3_REPLACE_STORES(821B3498, cache_resource_location_get, {
    // Ask for the resource's record
    uint32_t out = ctx.r5.u32, resource = Call(ctx, base, sub_8221C388, Load32(ctx.r3.u32 + 4), ctx.r4.u32);
    // It is in another map file, shared by several maps, or its place isn't known
    if (Load16(resource + 86) != 0xFFFF || (Load8(resource + 2) & 1) == 0)
        return 0;
    // Copy the 64 bytes that say where it is
    for (uint32_t i = 0; i < 64; i += 4)
        stores.Store32(out + i, Load32(resource + 20 + i));
    return 1;
})

// Tells whether a tag's resource is in memory.
//   In:  r3 the resource's handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B4308, tag_resource_is_loaded, {
    return ctx.r3.u32 != kNone && BitAt(Load32(kCache + 8) + 172692, ctx.r3.u32 & 0xFFFF) ? 1u : 0u;
})

// Finds how far along a path it goes through a plane (an endless flat surface).
//   In:  r3 where the path starts; r4 its direction; r5 plane {+0 the direction it faces, +12 its distance}
//   Out: f1 how many times the direction; 0 when the path runs along the plane and never meets it
// (name unconfirmed)
H3_REPLACE_FLOAT(821B6F48, ray_plane_intersection, {
    // Do the maths as the game's normal code does: keep very small numbers instead of making them 0
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = ctx.r3.u32, direction = ctx.r4.u32, plane = ctx.r5.u32;
    // The dot product with the plane's direction, added up in the original's order (z, y, x)
    auto dot = [&](uint32_t v) {
        return Single(Real(v) * Real(plane) + Single(Real(v + 4) * Real(plane + 4) + Single(Real(v + 8) * Real(plane + 8))));
    };
    // How fast the path moves toward the plane. 0: it runs along the plane
    double along = dot(direction);
    if (along == 0.0)
        return 0.0f;
    // The distance that is still to go, divided by that speed
    double far = -Single(Single(dot(point) - Real(plane + 12)) / along);
    if (std::isnan(far))
        return std::nullopt;  // "Not a number" (NaN) has to go the same way here as on the console
    return float(far);
})

// Whether somebody plays with one of the four controllers of this console: with a profile that is signed in, or as a guest.
//   In:  r3 user (0x831401E8, 2512 bytes for each controller) {+0 bits: 4 a guest}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B7030, user_is_present, {
    uint32_t user = ctx.r3.u32;
    return (Call(ctx, base, sub_8208A4C8, user) & 0xFF) != 0 || (Load16(user) & 4) != 0 ? 1u : 0u;
})

// Gives which item of a list is chosen.
//   In:  r3 list {+12 the choice, +36 how many items}
//   Out: r3 = the item, or NONE when there is no such item
// (name unconfirmed)
H3_REPLACE_INT(821BA838, list_selected_index_get, {
    // -1 means nothing is chosen
    int32_t index = Byte(ctx.r3.u32 + 12);
    return index >= 0 && index < int32_t(Load32(ctx.r3.u32 + 36)) ? uint32_t(index) : kNone;
})

// Finds a text by its string id (the number the game uses in place of a name).
//   In:  r3 table {+0 entries {id, where in the texts}, +4 all the texts, +8 how many}; r4 the id; r5 and r6 the
//        first entry to look at and how many
//   Out: r3 = the text's address, or that of an empty text
// (name unconfirmed)
H3_REPLACE_INT(821BFDB0, string_table_find, {
    uint32_t table = ctx.r3.u32;
    int32_t end = int32_t(ctx.r5.u32 + ctx.r6.u32);
    // Look through the entries one by one (8 bytes each: id, then where the text starts)
    for (int32_t i = ctx.r5.s32; i < end; i++)
        if (i >= 0 && i < int32_t(Load32(table + 8)) && Load32(Load32(table) + uint32_t(i) * 8) == ctx.r4.u32)
            return Load32(table + 4) + Load32(Load32(table) + uint32_t(i) * 8 + 4);
    // Not found: the address of a text without any characters
    return 0x820009C0;  // an empty text
})

// Tells whether either of two values in the players globals (+152 and +153) is set (not 255).
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed: "signed in users" is a guess)
H3_REPLACE_INT(821DC410, users_any_signed, { return Load16(objects::TlsSlot(ctx, 124) + 152) != 0xFFFF ? 1u : 0u; })

// Tells whether an object still exists and is one of the kinds wanted.
//   In:  r4 the kinds, one bit per object type; r5 reference {+4 the object's handle}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821DDD78, reference_object_is_type, {
    uint32_t object = Load32(ctx.r5.u32 + 4), types = ctx.r4.u32;
    // Does the object still exist?
    if (Call(ctx, base, sub_8231C7E0, object, kNone) == 0)
        // Turn its type into a single bit, and see if that is one of the wanted ones
        return 0;
    return (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & types) != 0 ? 1u : 0u;
})

// Gives the handle of the saved film (theater mode), or 0 when the game isn't in the right mode for one.
//   In:  r3 passed along
// (name unconfirmed)
H3_REPLACE_INT(821E1E68, saved_film_handle_get, {
    return (Call(ctx, base, sub_820A4288, ctx.r3.u32) & 0xFF) != 0 ? Load32(0x827833D8 + 0x1057C) : 0u;
})

// Tells whether a saved film has nothing more to play.
//   In:  r3 passed along
//   Out: r3 = 1 when the last tick was reached, or when reading the film ended or failed
// (name unconfirmed)
H3_REPLACE_INT(821E2A68, saved_film_is_at_end, {
    constexpr uint32_t kFilm = 0x8294E3B0;  // the film that is recorded or played
    // Where in the film we are
    int32_t tick = int32_t(Load32(kFilm - 4));
    // Already handled, or no game is running
    if (Load8(kFilm + 0x10202) != 0 || (Call(ctx, base, sub_82098308, ctx.r3.u32) & 0xFF) == 0)
        return 0;
    // The film's last tick, or one of two signs that nothing more can be read
    uint32_t end = Load32(kFilm + 0x10208);
    return (end != kNone && int32_t(end) <= tick) || Load32(kFilm + 0x10210) != 0 || Load32(kFilm + 0x10214) != kNone ? 1u : 0u;
})

// Tells whether a memory record belongs to a pool that is in use.
// Memory that isn't in use is filled with 0xCACACACA, so finding that means there is no pool.
//   In:  r3 record {+0 which pool, 0 to 3}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821E5090, allocation_is_live, {
    uint32_t kind = Load32(ctx.r3.u32);
    return kind <= 3 && Load32(0x82F03A58 + kind * 40 + 4) != 0xCACACACA ? 1u : 0u;
})

// Tells whether the result of an online request can be used: it has a handle and is in state 1 or 2.
//   In:  r3 result {+104 state, +112 handle}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821EE9B0, session_result_is_usable, { return ResultIsUsable(ctx.r3.u32) ? 1u : 0u; })

// Gives what an online request resulted in.
//   In:  r3 result
//   Out: r3 = its +120, or NONE while there is none
// (name unconfirmed)
H3_REPLACE_INT(821EE928, session_result_get, {
    uint32_t result = ctx.r3.u32;
    // The online system is in a state where there are no results
    if (Load32(0x82949ACC + 12) == 1)
        return kNone;
    return (Call(ctx, base, sub_820A67D8, result) & 0xFF) != 0 || ResultIsUsable(result) ? Load32(result + 120) : kNone;
})

// Compares a key with a range, for searching in a sorted table of ranges.
//   In:  r3 the key; r4 range {first, last}
//   Out: r3 = -1 when the key is before it, 0 when it is in it, 1 when it is after it
// (name unconfirmed)
H3_REPLACE_INT(821F2650, key_compare_range, {
    return ctx.r3.u32 < Load32(ctx.r4.u32) ? kNone : ctx.r3.u32 > Load32(ctx.r4.u32 + 4) ? 1u : 0u;
})

// Whether no map is copied to the hard disk now, from three settings.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F39B8, map_copy_is_off, {
    constexpr uint32_t kFlags = 0x828A1EAF;  // settings of the copying
    return Load8(kFlags + 199) != 0 || (Load8(kFlags) != 0 && Load8(kFlags - 2) == 0) ? 1u : 0u;
})

// Tells whether something done in the background, such as reading a file, is over: finished, stopped or failed.
//   In:  r4 the task's handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F6230, async_task_is_done, {
    // Find the task: 40 bytes each, by the low 16 bits of the handle
    uint32_t task = Load32(Load32(0x827E3634) + 68) + (ctx.r4.u32 & 0xFFFF) * 40;
    // Loading the bytes +2 and +3 together tells whether either is set (stopped, failed); state 2 is finished
    return Load16(task + 2) != 0 || Load32(task + 28) == 2 ? 1u : 0u;
})

// Goes through the players at this console (up to four), one each call.
//   In:  r3 the one before, or NONE to begin
//   Out: r3 = the next one, or NONE when there are no more
// (name unconfirmed)
H3_REPLACE_INT(821F7410, user_next_active_get, {
    // Start at the first, or one past the one before
    for (int32_t i = ctx.r3.u32 == kNone ? 0 : ctx.r3.s32 + 1; i < 4; i++)
        // Each has a word in the player mapping globals (slot 216, from +4 on). NONE: nobody is playing there
        if (Load32(objects::TlsSlot(ctx, 216) + uint32_t(i + 1) * 4) != kNone)
            return uint32_t(i);
    return kNone;
})

// Finds a sound that is already playing from the same source.
//   In:  r3 source; r4 sound
//   Out: r3 = its handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821F9C00, playing_sound_find, {
    // Go through every sound that is playing (292 bytes each)
    uint32_t array = Load32(0x827E3650), handle = kNone;  // the sounds that play, 292 bytes each
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t sound = Load32(array + 68) + (handle & 0xFFFF) * 292;
        // Same source and same sound: this is it
        if (Load32(sound + 4) == ctx.r3.u32 && Load32(sound + 8) == ctx.r4.u32)
            break;
    }
    return handle;
})

// Finds the entry in TLS slot 4 (object looping sounds) with flag 0x20 that belongs to an owner.
//   In:  r3 the owner
//   Out: r3 = its handle, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82200528, effect_link_find, {
    // Go through every entry of the table (28 bytes each)
    uint32_t array = objects::TlsSlot(ctx, 4), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t link = Load32(array + 68) + (handle & 0xFFFF) * 28;
        // The right owner, and flag 0x20 on
        if (Load32(link + 12) == ctx.r3.u32 && (Load16(link + 4) & 0x20) != 0)
            break;
    }
    return handle;
})

// Tells whether an object is attached, directly or through others, to a machine with flag 4 (+352).
//   In:  r3 object handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82200498, object_root_is_flagged_machine, {
    uint32_t object = ctx.r3.u32, root = object;
    if (object == kNone)
        return std::nullopt;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        // A chain this long must go around in a circle: let the original function handle it
        if (steps > 256)
            return std::nullopt;
        // +16 is the object this one is attached to. The last one in the chain is attached to nothing
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    // Object type 6 is a machine
    return Load8(Header(ctx, root) + 3) == 6 && (Load32(Data(ctx, root) + 352) & 4) != 0 ? 1u : 0u;
})

// Gives a player's team, in games that have teams.
//   In:  r3 player handle
//   Out: r3 = the team, or NONE when there are none
// (name unconfirmed)
H3_REPLACE_INT(82201440, player_get_team_screen, {
    uint32_t player = ctx.r3.u32;
    // No teams in this game, or no player
    if ((Call(ctx, base, sub_820807A0, player) & 0xFF) != 0 || (Call(ctx, base, sub_82277EE8) & 0xFF) == 0 || player == kNone)
        return kNone;
    // +312 is the player's team
    return Load32(Player(ctx, player) + 312);
})

// Gives how far the corner of the screen is from the camera's eye, on the plane where the picture starts.
// Anything closer to the camera than this could be cut open by the edge of the view.
//   In:  f1 and f2 the fields of view (the angles the camera sees), in radians
//   Out: f1 the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(822043F0, frustum_corner_distance, {
    ppc::FlushModeOff flushModeOff(ctx);
    double other = ctx.f1.f64;
    // Half the angle: the tangent tells how far the edge of the view is from its middle, one unit in front of the
    // eye
    auto tangent = [&](double angle) {
        // The game's own tangent function takes its number in f1 and answers there
        ctx.f1.f64 = Single(angle * 0.5);
        Call(ctx, base, sub_8211A438, ctx.r3.u32);
        return Single(ctx.f1.f64);
    };
    // The original asks for the second angle first
    double b = tangent(ctx.f2.f64), a = tangent(other);
    // Pythagoras with the two edges and the 1 in front. Then times the real distance of that plane
    double square = Single(Single(a * a + Single(b * b)) + 1.0);
    return float(Single(Single(std::sqrt(square)) * Real(0x8273A240)));
})

// Tells whether a player is dead and may come back now, or has flag 8 on.
//   In:  r3 player handle
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822071F0, player_is_waiting, {
    // +40 is the player's unit; NONE means dead. +632 is how long until it may come back
    uint32_t player = Player(ctx, ctx.r3.u32);
    return (Load32(player + 40) == kNone && int32_t(Load32(player + 632)) <= 0) || (Load32(player + 4) & 8) != 0 ? 1u : 0u;
})

// Whether a player has infinite ammunition, by the rules of a multiplayer game.
//   In:  r3 player {+734 that rule: 1 no, 2 yes}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82208008, player_has_infinite_ammo,
    // Only while a multiplayer game runs
    { return Engine(ctx) != 0 && Load8(Player(ctx, ctx.r3.u32) + 734) == 2 ? 1u : 0u; })

// Tells whether the multiplayer engine has something in its list of 512 handles.
//   In:  r3 the handle
//   Out: r3 = 1 or 0
// (name unconfirmed: probably objects the map placed)
H3_REPLACE_INT(82208550, engine_list_contains, {
    // The list has 512 places of 12 bytes, each starting with a handle
    uint32_t list = objects::TlsSlot(ctx, 100) + 75064;
    for (uint32_t i = 0; ctx.r3.u32 != kNone && i < 512; i++)
        if (Load32(list + i * 12) == ctx.r3.u32)
            return 1;
    return 0;
})

// Tells whether a multiplayer game has exactly one round and meets one of two other conditions.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed: what the conditions are isn't known)
H3_REPLACE_INT(822085C8, engine_round_counts, {
    // Only while a multiplayer game runs, with exactly one round (+57608)
    uint32_t engine = Engine(ctx);
    if (engine == 0 || Load16(engine + 57608) != 1)
        return 0;
    return Load8(objects::TlsSlot(ctx, 128) + 20) == 4 || Load32(engine + 81212) == 1 ? 1u : 0u;
})

// Finds one of the multiplayer engine's records by its number.
//   In:  r3 the number (16 bits)
//   Out: r3 = the record (16 bytes), or 0
// (name unconfirmed)
H3_REPLACE_INT(8220A290, engine_record_find, {
    // +81232 is how many records there are; without a running game, none
    uint32_t engine = Engine(ctx);
    int32_t count = engine != 0 ? int32_t(Load32(engine + 81232)) : 0;
    for (int32_t i = 0; i < count; i++)
        // Each record is 16 bytes and has its number at +4
        if (Load16(engine + 81240 + uint32_t(i) * 16) == (ctx.r3.u32 & 0xFFFF))
            return engine + 81236 + uint32_t(i) * 16;
    return 0;
})

// Tells whether a cursor over 16 sets of bits is on a bit that exists. See bit_set_cursor_next.
//   In:  r3 cursor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220DDF8, set_iterator_is_inside, { return SetIteratorInside(ctx.r3.u32) ? 1u : 0u; })

// Tells whether a cursor over 16 sets of bits is on a bit that is on. See bit_set_cursor_next.
//   In:  r3 cursor
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8220DE30, set_iterator_is_member, {
    uint32_t iterator = ctx.r3.u32, set = Load32(iterator + 128), at = Load32(iterator + 132);
    // Past the end, or in an empty set
    if (!SetIteratorInside(iterator) || int32_t(Load32(iterator + (set + 16) * 4)) <= 0)
        return 0;
    // Bits are kept 32 to a word: at >> 5 is the word, at & 31 the bit in it
    uint32_t word = Load32(iterator + set * 4) + uint32_t((int32_t(at) >> 5) * 4);
    return Load32(word) >> (at & 31) & 1u;
})

// Tells whether a real game is going on: loaded, and not one of the kinds with number 3.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed: what kind 3 is isn't certain; it may be the menus)
H3_REPLACE_INT(82211E28, game_counts, { return GameCounts(ctx) ? 1u : 0u; })

// Tells whether a real game is going on (game_counts) and two settings of the player control globals are on.
//   In:  nothing
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82215358, game_counts_and_is_shown, {
    if (!GameCounts(ctx))
        return 0;
    // Slot 120 is the player control globals
    uint32_t globals = objects::TlsSlot(ctx, 120);
    return Load8(globals + 1416) != 0 && Load8(globals + 1417) != 0 ? 1u : 0u;
})

// Tells which of a record's two streams of vertex data starts at the address the record is at now.
//   In:  r3 record {+0 the address, +6 which streams are used, +8 the streams, 12 bytes each}
//   Out: r3 = 0 or 1, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8221AE60, vertex_stream_find, {
    uint32_t record = ctx.r3.u32;
    for (uint32_t i = 0; i < 2; i++)
    {
        // Is this stream used? Then compare the two addresses. The stream's address has its bits turned around by 15
        // places, and only the 15 bits in the mask count
        uint32_t stream = Load32(record + 8 + i * 12);
        if ((Load8(record + 6) >> i & 1) != 0 && ((stream << 17 | stream >> 15) & 0x1FFFC) == (Load32(record) & 0x1FFFC))
            return i;
    }
    return kNone;
})

// Gives the first element an entry points at, as a handle.
//   In:  r3 list; r4 which entry
//   Out: r3 = {how many elements are left from there, its index}, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8221C490, list_pair_first_get, { return PairHandle(ctx, 0); })

// Gives the second element an entry points at, as a handle. See list_pair_first_get.
// (name unconfirmed)
H3_REPLACE_INT(8221C4F8, list_pair_second_get, { return PairHandle(ctx, 1); })
