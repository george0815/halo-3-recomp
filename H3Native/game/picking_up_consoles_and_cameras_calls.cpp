// Functions for players and the network: what a player can pick up, which console a player belongs to, whom each part of the screen shows;
// and some for levels, the physics and files.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <cstdint>
#include <cstring>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82088B10, resource_loader_hold_for_thread);
H3_GAME_FUNCTION(82088D50, thread_scratch_release);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D9CC8, player_can_reach_seat);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820E5898, equipment_definition_get_type);
H3_GAME_FUNCTION(820EDFF8, object_submit_action);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(8212AA90, observer_set_player);
H3_GAME_FUNCTION(8219A540, csstricmp);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821B1B68, level_get_shared_files);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(821BBB58, object_rebuild_physics);
H3_GAME_FUNCTION(821BCF20, havok_group_all_ready);
H3_GAME_FUNCTION(821BD010, body_get_removable_object);
H3_GAME_FUNCTION(821CEE08, map_variant_is_valid);
H3_GAME_FUNCTION(821CFE20, map_variant_find_quota);
H3_GAME_FUNCTION(821D0F88, map_variant_count_kind);
H3_GAME_FUNCTION(821D11F8, map_variant_set_object);
H3_GAME_FUNCTION(821D1650, map_variant_note_object);
H3_GAME_FUNCTION(821D18F0, map_variant_move_scenario_object);
H3_GAME_FUNCTION(821D7CC0, controllers_give_to_players);
H3_GAME_FUNCTION(821D8E38, game_set_own_console);
H3_GAME_FUNCTION(821DCBF0, player_may_pick_up_weapon);
H3_GAME_FUNCTION(821DE918, player_take_powerup);
H3_GAME_FUNCTION(821DEAD0, player_take_equipment);
H3_GAME_FUNCTION(821DF898, player_leave_game);
H3_GAME_FUNCTION(821EE518, stream_finish_pieces);
H3_GAME_FUNCTION(821EEB60, stream_clear);
H3_GAME_FUNCTION(821F5CA8, map_name_make_path);
H3_GAME_FUNCTION(821F7700, player_controller_iterator_next);
H3_GAME_FUNCTION(82201588, director_camera_is_free);
H3_GAME_FUNCTION(82201690, director_set_camera);
H3_GAME_FUNCTION(822032F0, camera_prepare);
H3_GAME_FUNCTION(8221A0C0, globals_get_grenade_type_from_equipment);
H3_GAME_FUNCTION(8221FF58, stream_search_begin);
H3_GAME_FUNCTION(8221FFC8, bit_masks_merge_chosen);
H3_GAME_FUNCTION(82220028, bit_masks_merge_list);
H3_GAME_FUNCTION(8225A7D0, physics_wake_objects_in_box);
H3_GAME_FUNCTION(8225AC50, object_get_box);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(82275870, engine_note_touched_thing);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(82327FA0, unit_take_grenade);
H3_GAME_FUNCTION(82328378, unit_can_take_equipment);
H3_GAME_FUNCTION(82329390, unit_get_ways_to_take_weapon);
H3_GAME_FUNCTION(823309E0, object_wake_neighbors);
H3_GAME_FUNCTION(8234A308, weapon_take_ammunition);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823AC110, player_tell_weapon_pickup);
H3_GAME_FUNCTION(823AC9D8, object_ask_for_refresh);
H3_GAME_FUNCTION(82472580, chud_note_ammunition);
H3_GAME_FUNCTION(82472658, chud_note_grenade);
H3_GAME_FUNCTION(825826A8, XMemAlloc);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8263B970, havok_body_count_constraints);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // The data of a tag, by its number
    uint32_t TagOf(uint32_t tag) { return Load32(Load32(kTagAddresses) + (tag & 0xFFFF) * 8 + 4); }
}

// Gives memory to the console's own functions, for some of them from the game's own store: that only goes up, and nothing is ever given
// back.
//   In:  r3 how much; r4 which kind {bit 31 and bits 28 and 29: whose; bit 30: fill it with 0; bits 24 to 27: where it may begin: at a
//        multiple of 2 to the power of this}
//   Out: r3 = its address
// (name unconfirmed)
H3_REPLACE_INT(821AEB68, system_memory_allocate, {
    constexpr uint32_t kFill = 0x40000000;
    const uint32_t size = ctx.r3.u32, kind = ctx.r4.u32;
    // Only a certain kind comes from the game's own store
    if ((kind & 0xB0000000) != 0xA0000000)
        return Call(ctx, base, XMemAlloc, size, kind);
    // At which multiple may it begin? 4096 if the caller doesn't say it
    const uint32_t power = kind >> 24 & 15, step = 1u << (power != 0 ? power : 12);
    const uint32_t free = Load32(kSystemStore + 8), result = (free + step - 1) & ~(step - 1), skipped = result - free;
    Store32(kSystemStore + 8, free + skipped + size);
    Store32(kSystemStore + 12, Load32(kSystemStore + 12) - skipped - size);
    if (result != 0 && (kind & kFill) != 0)
        Call(ctx, base, large_memset, result, 0u, size);
    return result;
})

// Finds a level of the campaign by its map, and gives the number that is stored for it.
//   In:  r3 the campaign's data {.., +80 the number of the fourth level, .., those of the others}; r4 the map's name
//   Out: r3 = the number, or -1 when the campaign doesn't have this map
// (name unconfirmed)
H3_REPLACE_INT(821B22F8, campaign_find_map, {
    constexpr uint32_t kNameSize = 264, kNumbers = 0x2B0BC, kFourth = 3;
    const uint32_t campaign = ctx.r3.u32, name = ctx.r4.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t path = frame.Address(0), wanted = frame.Address(256);
    Store8(wanted, 0);
    Call(ctx, base, map_name_make_path, name, wanted);
    const uint32_t maps = Call(ctx, base, level_get_shared_files, campaign);  // {how many, +4 their names}
    // Compare the paths, not the names, because a name can be short or long
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(maps)); ++i)
    {
        Store8(path, 0);
        Call(ctx, base, map_name_make_path, Load32(maps + 4) + i * kNameSize, path);
        if (Call(ctx, base, csstricmp, wanted, path) == 0)
            // The fourth level's number stands at another place than all others
            return i == kFourth ? Load32(campaign + 80) : Load32(campaign + kNumbers + (i + 1) * 4);
    }
    return kNone;
})

// Unpacks what came over the network about something in the game, part by part, by a description of its kind.
//   In:  r3 {.., +36 the kinds, +40 which kind, +44 (byte) without the last part, +48, +52, +56, +60 where the parts go}; r4 and r5 passed
//        on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821B3E10, network_parts_unpack, {
    constexpr uint32_t kIsOther = 0x8B61C;
    const uint32_t what = ctx.r3.u32, fourth = ctx.r4.u32, fifth = ctx.r5.u32;
    const uint32_t kind = Load32(Load32(Load32(what + 36) + 12) + uint32_t(Short(what + 42)) * 8 + 4);
    GuestFrame frame(ctx, base, 48);
    // {.., +88 what it begins with, +100, +172, +184, +196, +208 lists of values that need not be there, +112 and +136 lists of those that always
    // are}
    const uint32_t reader = frame.Address(0);
    Call(ctx, base, stream_search_begin, reader, Load32(kind + 88), fourth, Load32(Load32(kTagTable) + 8), fifth,
        uint32_t(Load8(what + kIsOther)));
    // In the order in which they were packed. The words say which of the values have come
    Call(ctx, base, bit_masks_merge_list, reader, kind + 112);
    Call(ctx, base, bit_masks_merge_chosen, reader, kind + 172, Load32(what + 48));
    Call(ctx, base, bit_masks_merge_chosen, reader, kind + 184, Load32(what + 48));
    Call(ctx, base, bit_masks_merge_chosen, reader, kind + 196, Load32(what + 52));
    Call(ctx, base, bit_masks_merge_chosen, reader, kind + 100, Load32(what + 56));
    const uint32_t result = Call(ctx, base, bit_masks_merge_chosen, reader, kind + 208, Load32(what + 60));
    // The last part is missing in some messages
    if (Load8(what + 44) != 0)
        return result;
    return Call(ctx, base, bit_masks_merge_list, reader, kind + 136);
})

// When the physics has too much to do, chooses the object that can best do without, and takes it out: one from a large heap first.
//   In:  r3 0 to look at large heaps first; r4 (byte) look at the ones that move, else at those that rest and at the fixed one; r5 and r6
//        passed on
//   Out: r3 = 1 when there was one, else 0
// (name unconfirmed)
H3_REPLACE_INT(821BD218, physics_remove_one_object, {
    // where the physics' world is {.., +32 its fixed group, .., +40 and +52 two lists of groups {address, +4 how many}}
    constexpr uint32_t kLargeHeap = 0x82058C04;  // 4096.0
    constexpr uint32_t kIsOut = 64;
    const uint32_t how = ctx.r3.u32, fifth = ctx.r5.u32, presser = ctx.r6.u32;
    const bool isMoving = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 176);
    const uint32_t world = Load32(kHavokWorld), groups = world + (isMoving ? 40 : 52);
    // A group of bodies that touch each other: {.., +12 and +20 how much memory they need, .., +76 the bodies, +80 how many}
    const auto Count = [](uint32_t group) { return int32_t(Load32(group + 80)); };
    const auto BodyOf = [](uint32_t group, int32_t i) { return Load32(Load32(group + 76) + uint32_t(i) * 4); };
    const auto Size = [](uint32_t group) { return int32_t((Load32(group + 80) * 32 + Load32(group + 20) + 42) * 4 + Load32(group + 12)); };
    // How well can it do without? Gives the object, or NONE when it has to stay
    const auto Try = [&](uint32_t which, uint32_t body, bool isLarge, uint32_t withPlayer) {
        return Call(ctx, base, body_get_removable_object, which, body, isLarge ? 1u : 0u, fifth, withPlayer, presser);
    };
    int32_t best = INT32_MIN, bestOfLarge = INT32_MIN, largest = 0;
    uint32_t chosen = kNone, chosenOfLarge = kNone;

    // The bodies of the fixed group belong to the level and to whatever stands still for good
    if (!isMoving)
    {
        const uint32_t fixed = Load32(world + 32), withPlayer = Call(ctx, base, havok_group_all_ready, fixed);
        for (int32_t i = 0; i < Count(fixed); ++i)
        {
            const uint32_t body = BodyOf(fixed, i);
            // One that is held by more joints goes first
            const int32_t score = int32_t(Call(ctx, base, havok_body_count_constraints, body));
            if (score <= best)
                continue;
            if (const uint32_t object = Try(how, body, false, withPlayer); object != kNone)
            {
                best = score;
                chosen = object;
            }
        }
    }
    // Then all other groups
    for (int32_t k = 0; k < int32_t(Load32(groups + 4)); ++k)
    {
        const uint32_t group = Load32(Load32(groups) + uint32_t(k) * 4), withPlayer = Call(ctx, base, havok_group_all_ready, group);
        const bool isLarge = Single(double(Size(group))) > Real(kLargeHeap);
        for (int32_t i = 0; i < Count(group); ++i)
        {
            const uint32_t body = BodyOf(group, i);
            const int32_t score = int32_t(Call(ctx, base, havok_body_count_constraints, body));
            // A large heap costs the most time, so the largest one goes first
            if (isLarge && how == 0)
            {
                const int32_t size = Size(group);
                if (size < largest || score <= bestOfLarge)
                    continue;
                if (const uint32_t object = Try(0, body, isLarge, withPlayer); object != kNone)
                {
                    largest = size;
                    bestOfLarge = score;
                    chosenOfLarge = object;
                }
            }
            else if (score > best)
            {
                if (const uint32_t object = Try(how, body, false, withPlayer); object != kNone)
                {
                    best = score;
                    chosen = object;
                }
            }
        }
    }
    if (chosenOfLarge != kNone)
        chosen = chosenOfLarge;
    if (chosen == kNone)
        return 0;

    const uint32_t data = Data(ctx, chosen);
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient && Load32(data + 208) != kNone)
    {
        // A client only marks it, because the host tells when it goes
        Store32(data + 172, Load32(data + 172) | kIsOut);
        Call(ctx, base, object_restart_body, chosen, 0u);
        return 1;
    }
    const uint32_t entry = ObjectEntry(ctx, chosen);
    Call(ctx, base, object_wake_neighbors, chosen, 1u);
    Call(ctx, base, object_remove_bodies_from_world, chosen);
    Call(ctx, base, object_rebuild_physics, chosen);
    // (Bit 4 says that it is already being deleted)
    if ((Load8(entry + 2) & 16) == 0)
        Call(ctx, base, object_delete, chosen);
    return 1;
})

// After parts of an object's model were exchanged (such as a broken one), looks if that also changes its body in the physics, and builds
// that again.
//   In:  r3 the object; r5 which version each part of the model had before, one byte each, -1 for none
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BE450, object_versions_changed, {
    constexpr uint32_t kIsPlaced = 1u << 17, kHasLongParts = 1u << 11, kIsBuilt = 256, kNoBody = 255;
    const uint32_t object = ctx.r3.u32, before = ctx.r5.u32, data = Data(ctx, object);
    uint32_t result = object;
    GuestFrame frame(ctx, base, 80);
    if ((Load32(data + 172) & kIsPlaced) != 0 && Load32(data + 160) != kNone)
    {
        result = Call(ctx, base, object_get_box, object, frame.Address(0));
        result = Call(ctx, base, physics_wake_objects_in_box, result, frame.Address(0));
    }
    const uint32_t handle = Load32(data + 160);
    if (handle == kNone || (Load32(Load32(Load32(kPhysicsBodies) + 68) + (handle & 0xFFFF) * 144 + 4) & kIsBuilt) == 0)
        return result;

    // The object's list of parts: 8 bytes each, then the version of each, one byte
    // The calls above may have moved the object's data, so look up where it is now
    const uint32_t dataNow = Data(ctx, object);
    const uint32_t model = TagOf(Load32(TagOf(Load32(data)) + 64)), parts = dataNow + uint32_t(Short(dataNow + 320));
    const int32_t size = Short(dataNow + 318) - ((Load32(dataNow + 4) & kHasLongParts) != 0 ? 16 : 0);
    const uint32_t now = parts + uint32_t(size / 10) * 8;
    const int32_t count = int32_t(Load32(model + 160));
    result = uint32_t(count);
    // Which body in the physics does a version of a part have?
    const auto BodyOf = [&](int32_t part, int32_t version) {
        return Load8(Load32(Load32(model + 164) + uint32_t(part) * 20 + 12) + uint32_t(version) * 8 + 6);
    };
    for (int32_t i = 0; i < count; ++i)
    {
        const int32_t old = Byte(before + uint32_t(i)), current = Byte(now + uint32_t(i));
        if (old == current)
            continue;
        const bool isSame = old == -1 ? BodyOf(i, current) == kNoBody
            : current == -1           ? BodyOf(i, old) == kNoBody
                                      : BodyOf(i, old) == BodyOf(i, current);
        if (!isSame)
            return Call(ctx, base, object_restart_body, object, 0u);
    }
    return result;
})

// Enters a new object of a multiplayer game into the changed map, at its place in the list there, so that Forge and the other consoles
// know of it. (Everybody calls this right after making an object.)
//   In:  r3 the object; r4 which place it belongs to, or -1 when that isn't known; r5 0 to do more with its place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821CE478, multiplayer_object_note_in_map, {
    constexpr uint32_t kMultiplayer = 2;  // game: +16 kind, +20 (byte)
    constexpr uint32_t kForge = 1184, kNothing = 0xFFFF;
    const uint32_t object = ctx.r3.u32, place = ctx.r4.u32, setting = ctx.r5.u32, game = TlsSlot(ctx, kGame);
    uint32_t result = object;
    if (Load32(game + 16) != kMultiplayer)
        return result;
    // Has it a job in this kind of game, and which entry of the map does it come from?
    const uint32_t data = Data(ctx, object);
    if (Load16(data + 340) == kNothing)
        return result;
    GuestFrame frame(ctx, base, 64);
    const auto Places = [&] { return TlsSlot(ctx, tls::kGameEngineGlobals) + 120; };
    // It comes from the level itself, or was made during the match
    if (Load16(data + 22) != kNothing)
    {
        const uint32_t forge = game + kForge;
        uint32_t entry = 0;
        if (True(Call(ctx, base, map_variant_is_valid, forge)) && Load32(forge + 256) != kNone)
            entry = Call(ctx, base, map_variant_move_scenario_object, forge, object);
        Call(ctx, base, map_variant_set_object, Places(), object, entry);
    }
    else
        Call(ctx, base, map_variant_note_object, Places(), object, place != kNone ? place : uint32_t(Short(data + 24)));

    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    result = Call(ctx, base, forge_is_running);
    // In Forge, everybody has to be told that there is something new
    if (True(result))
    {
        result = uint32_t(Short(data + 24));
        if (result != kNone && !IsClient())
            result = Call(ctx, base, network_note_map_place_change, result, 2u, 0u);
    }
    // There was no place left for it
    if (Load16(data + 24) == kNothing)
        return result;
    const uint32_t places = Places();
    result = Call(ctx, base, map_variant_find_quota, places, Load32(data));
    if (result == kNone)
        return result;
    // How many of its kind are there now?
    result = Call(ctx, base, map_variant_count_kind, places, result, setting == 0 ? 1u : 0u);
    if (!IsClient())
        result = Call(ctx, base, network_note_map_place_change, uint32_t(Short(data + 24)), 8u, 0u);
    return result;
})

// Copies a map as it was changed in Forge, and prepares it to be stored: every object gets its place and direction, and the numbers that
// only mean something in this game are taken out.
//   In:  r3 the map {.., +252 (2 bytes) how many objects, .., +304 those, 84 bytes each}; r4 where the copy goes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D4038, forge_map_copy_for_storing, {
    constexpr uint32_t kMapSize = 0xE090, kEntrySize = 84;
    // An entry: {(2 bytes) settings, +4 object, +8, +12 what it is, +16 place, +28 forward, +40 up, ..}
    constexpr uint32_t kIsUsed = 1, kIsChanged = 2, kIsFromMap = 8, kIsGone = 32, kIsNew = 64;
    const uint32_t copy = ctx.r4.u32;
    uint32_t result = Call(ctx, base, memory_copy, copy, ctx.r3.u32, kMapSize);
    ppc::FlushModeOff flushModeOff(ctx);
    // Is this place or direction still empty?
    const auto IsEmpty = [&](uint32_t at, uint32_t first, uint32_t second, uint32_t third) {
        const double a = Real(at + first), b = Real(at + second), c = Real(at + third);
        return Single(c * c + Single(b * b + Single(a * a))) < Real(kAlmostNothing);
    };
    for (int32_t i = 0; i < Short(copy + 252); ++i)
    {
        const uint32_t entry = copy + 304 + uint32_t(i) * kEntrySize, settings = Load16(entry);
        // Whatever is new becomes an ordinary entry
        if ((settings & kIsNew) != 0)
            Store16(entry, (settings & ~(kIsNew | kIsUsed)) | kIsUsed);
        Store32(entry + 8, kNone);
        // Something was moved: ask the object itself where it is, if the entry doesn't say so
        if ((Load16(entry) & kIsChanged) != 0)
        {
            const uint32_t object = Load32(entry + 4);
            bool isUseless = false;
            if (IsEmpty(entry + 16, 4, 8, 0))
            {
                result = object;
                if (object != kNone)
                    result = Call(ctx, base, object_get_origin, object, entry + 16);
                else
                    isUseless = true;
            }
            if (IsEmpty(entry + 28, 4, 0, 8) || IsEmpty(entry + 40, 4, 0, 8))
            {
                result = object;
                if (object != kNone)
                    result = Call(ctx, base, object_get_orientation, object, entry + 28, entry + 40);
                else
                    isUseless = true;
            }
            if (Load32(entry + 12) == kNone || isUseless)
            {
                // One that the map itself has is noted as gone; another one is just left out
                const uint32_t now = Load16(entry);
                Store16(entry, (now & kIsFromMap) != 0 ? now | kIsGone : 0);
            }
        }
        // The number of the object only means something in this game
        Store32(entry + 4, kNone);
    }
    return result;
})

// Takes over which consoles are in the game now. Players on a console that left are taken out, and the others get their console's new
// number.
//   In:  r3 which of the 16 places have a console, one bit each; r4 the address of each console, 6 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D8BC0, game_consoles_change, {
    // slot {.., +8 bits, +12 the addresses, +108 (byte) is the own one known, +109 the own one, +116 its number}
    constexpr uint32_t kCount = 16, kAddressSize = 6;
    const uint32_t bits = ctx.r3.u32, addresses = ctx.r4.u32, bitsBefore = Load32(TlsSlot(ctx, tls::kPlayersGlobals) + 8);
    GuestFrame frame(ctx, base, 256);
    const uint32_t playerAt = frame.Address(0), walk = frame.Address(4), newNumbers = frame.Address(16), before = frame.Address(80);
    Call(ctx, base, memory_copy, before, TlsSlot(ctx, tls::kPlayersGlobals) + 12, kCount * kAddressSize);
    // Where is a console in the new list?
    const auto Find = [&](uint32_t address) {
        for (uint32_t k = 0; k < kCount; ++k)
            if ((bits >> k & 1) != 0 && std::memcmp(base + addresses + k * kAddressSize, base + address, kAddressSize) == 0)
                return k;
        return kNone;
    };
    for (uint32_t i = 0; i < kCount; ++i)
        Store32(newNumbers + i * 4, (bitsBefore >> i & 1) != 0 ? Find(before + i * kAddressSize) : kNone);

    // Does something for each player who is on a console: gets the player's data and the console's new number
    const auto ForEachPlayer = [&](auto function) {
        BeginTableSearch(walk, TlsSlot(ctx, kPlayers));
        for (;;)
        {
            const uint32_t player = Call(ctx, base, data_iterator_next, walk);
            Store32(playerAt, player);
            if (player == 0)
                break;
            if (const int32_t console = Short(player + 26); console != -1)
                function(player, Load32(newNumbers + uint32_t(console) * 4));
        }
    };
    ForEachPlayer([&](uint32_t, uint32_t number) {
        if (number == kNone)
            Call(ctx, base, player_leave_game, Load32(walk + 4));  // it left
    });
    const uint32_t consoles = TlsSlot(ctx, tls::kPlayersGlobals);
    Store32(consoles + 8, bits);
    Call(ctx, base, memory_copy, consoles + 12, addresses, kCount * kAddressSize);
    ForEachPlayer([&](uint32_t player, uint32_t number) {
        if (number != kNone)
            Store16(player + 26, number);
    });

    if (Load8(consoles + 108) == 0)
        return 0;
    const uint32_t own = Find(consoles + 109);
    if (own == kNone)
        return 0;
    if (Load32(consoles + 116) != kNone)
    {
        Store32(consoles + 116, own);
        return 0;
    }
    Call(ctx, base, game_set_own_console, consoles + 109);
    return Call(ctx, base, controllers_give_to_players, 1u);
})

// Looks what a player can do with something that lies near: takes ammunition from it for the weapons that they carry, picks it up when it
// is a grenade or equipment, or offers to pick it up.
//   In:  r3 the player; r4 the thing
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821DCD40, player_touch_thing, {
    constexpr uint32_t kPlayerSize = 880, kMultiplayer = 2;
    constexpr uint32_t kCarriers = 5314;           // types of objects from which it can be taken, one bit each
    constexpr uint32_t kIsWeapon = 4, kEquipment = 8;  // the same bits
    constexpr uint32_t kReach = 0x82022DB8, kMessageSize = 52, kPickedUp = 44;
    const uint32_t player = ctx.r3.u32, thing = ctx.r4.u32, playerData = TlsElement(ctx, kPlayers, player, kPlayerSize);
    const uint32_t unit = Load32(playerData + 40);
    if (unit == kNone)
        return unit;
    const uint32_t data = Data(ctx, thing), body = Data(ctx, unit);
    // (What this bit means isn't known; such a thing is left alone)
    if ((Load8(data + 214) & 2) != 0)
        return unit;
    // Does somebody else carry it?
    const uint32_t kind = Load32(TlsSlot(ctx, kGame) + 16), carrier = Load32(data + 16);
    const auto TypeBit = [&](uint32_t object) { return 1u << (Load8(ObjectEntry(ctx, object) + 3) & 63); };
    if (carrier != kNone && (Load32(data + 172) & 16) == 0 && (TypeBit(carrier) & kCarriers) == 0)
        return unit;
    // The unit has just thrown it away
    if (Load32(data + 356) == unit)
        return unit;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Is it near enough? The unit's own size counts, too
        const double reach = Single(Real(body + 44) + Real(kReach));
        const double y = Single(Real(data + 36) - Real(body + 36)), z = Single(Real(data + 40) - Real(body + 40));
        const double x = Single(Real(data + 32) - Real(body + 32));
        if (!(Single(x * x + Single(z * z + Single(y * y))) < Single(reach * reach)))
            return unit;
    }
    // In a match, no wall may be between them
    if (kind == kMultiplayer)
    {
        const uint32_t mayTake = Call(ctx, base, player_can_reach_seat, unit, thing);
        if (!True(mayTake))
            return mayTake;
    }
    GuestFrame frame(ctx, base, 192);
    const uint32_t amount = frame.Address(0), controllers = frame.Address(8), message = frame.Address(16);
    const auto Unit = [&] { return Load32(playerData + 40); };
    const auto IsClient = [&] { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; };
    // Does something for each controller of the player
    const auto ForEachController = [&](auto function) {
        Store32(controllers, player);
        Store32(controllers + 4, kNone);
        while (True(Call(ctx, base, player_controller_iterator_next, controllers)))
            function(Load32(controllers + 4));
    };

    // Ammunition for the four weapons, beginning with the one in the hands
    uint32_t filled = kNone;
    for (int32_t i = 0; i < 4; ++i)
    {
        const int32_t inHands = Byte(body + 602), slot = ((inHands < 0 ? 0 : inHands) + i) % 4;
        const uint32_t weapon = Load32(body + 608 + uint32_t(slot) * 4);
        if (weapon == kNone)
            continue;
        if (True(Call(ctx, base, weapon_take_ammunition, weapon, thing, Unit(), player, amount)) && Short(amount) > 0)
        {
            const uint32_t bullets = Load16(amount);
            filled = weapon;
            ForEachController([&](uint32_t controller) {
                Call(ctx, base, chud_note_ammunition, controller, Load32(Data(ctx, weapon)), bullets);
            });
        }
        // Two of the same kind: the other one gets a part of it
        if (filled != kNone && filled != weapon && Load32(Data(ctx, filled)) == Load32(Data(ctx, weapon)))
            Call(ctx, base, object_wake, weapon);
    }

    // Grenades and equipment are picked up by walking over them
    if (const uint32_t equipment = Call(ctx, base, object_try_and_get_and_verify_type, thing, kEquipment); equipment != 0)
    {
        const uint32_t definition = Load32(equipment);
        if (Call(ctx, base, globals_get_grenade_type_from_equipment, definition) != kNone)
        {
            // It is a grenade
            if (Load32(TlsSlot(ctx, kGame) + 16) != kMultiplayer || Load8(playerData + 735) != 2)
            {
                if (IsClient())
                    Call(ctx, base, object_ask_for_refresh, thing);
                else if (True(Call(ctx, base, unit_take_grenade, Unit(), thing)))
                    ForEachController([&](uint32_t controller) { Call(ctx, base, chud_note_grenade, controller, Load32(equipment)); });
            }
        }
        else if (const uint32_t owner = Unit(); True(Call(ctx, base, unit_can_take_equipment, owner, thing)))
        {
            const uint32_t carried = Load32(Data(ctx, owner) + 640), type = Call(ctx, base, equipment_definition_get_type, definition, 0u);
            // A powerup works at once, so it doesn't matter what one carries
            const bool isPowerup = type == 1;
            if (isPowerup || carried == kNone)
            {
                if (IsClient())
                    Call(ctx, base, object_ask_for_refresh, thing);
                else if (isPowerup)
                    Call(ctx, base, player_take_powerup, player, thing);
                else
                    Call(ctx, base, player_take_equipment, player, thing);
            }
        }
    }

    if ((TypeBit(thing) & kIsWeapon) != 0 && True(Call(ctx, base, unit_get_ways_to_take_weapon, Unit(), thing, kNone, amount))
        && Load8(amount) != 0 && True(Call(ctx, base, player_may_pick_up_weapon, player, thing)))
    {
        // A weapon that goes right into the player's hands
        if (IsClient())
            Call(ctx, base, player_tell_weapon_pickup, Unit(), thing, 3u);
        else
        {
            for (uint32_t k = 0; k < kMessageSize; k += 4)
                Store32(message + k, 0);
            Store32(message + 4, thing);
            Store32(message, kPickedUp);
            Store32(message + 8, 3);
            Call(ctx, base, object_submit_action, Unit(), message);
        }
    }
    return Call(ctx, base, engine_note_touched_thing, player, thing);
})

// Sets up the cameras of the up to four parts of the screen, from what was stored about them, such as when a film jumps to another place.
//   In:  r3 what was stored {.., 128 bytes for each part of the screen: +0 and +40 the camera, +112 how the view goes over, +116, +120
//        player, +124 (byte) is there something}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821E20F0, cameras_restore, {
    constexpr uint32_t kCameraSize = 352, kDirectorSize = 968;  // slots and sizes
    constexpr uint32_t kStoredSize = 128;
    const uint32_t stored = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    const uint32_t scratch = frame.Address(0);
    // Loading must wait meanwhile, because the cameras look at objects
    Store32(scratch, Call(ctx, base, resource_loader_hold_for_thread));
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t entry = stored + i * kStoredSize;
        // Is there anybody for this part, is its camera free (kind 1), and is there something to restore?
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + i * 4) == kNone)
            continue;
        if (CallMethod(ctx, base, TlsSlot(ctx, tls::kDirectors) + i * kCameraSize, 0) != 1 || Load8(entry + 124) == 0)
            continue;
        const uint32_t camera = TlsSlot(ctx, tls::kDirectors) + i * kCameraSize, follower = camera + 4;
        Call(ctx, base, camera_prepare, TlsSlot(ctx, tls::kObservers) + i * kDirectorSize + 4);
        ctx.r6.u64 = 1;
        ctx.f1.f64 = Real(kZero);
        Call(ctx, base, director_set_camera, camera, Load32(entry + 112));
        Store32(camera + 324, kNone);
        Store32(camera + 332, Load32(entry + 116));
        CallMethod(ctx, base, follower, 16, kNone);

        // Follow the player, if there is still one
        const uint32_t number = Load32(entry + 120), players = TlsSlot(ctx, kPlayers);
        if (int32_t(number) >= 0 && int32_t(number) < int32_t(Load32(players + 56)))
        {
            const uint32_t player = Load32(players + 68) + Load32(players + 36) * number;
            if (Load16(player) != 0 && (Load32(player + 4) & 2) == 0)
            {
                Call(ctx, base, observer_set_player, camera, uint32_t(Load16(player)) << 16 | number);
                if (!True(Call(ctx, base, director_camera_is_free, camera)))
                {
                    const uint32_t unit = Load32(player + 40);
                    CallMethod(ctx, base, follower, 16, unit != kNone ? unit : Load32(player + 44));
                }
            }
        }
        // Last, put the camera where it was
        CallMethod(ctx, base, follower, 20, entry);
        CallMethod(ctx, base, follower, 24, entry + 40);
    }
    return Call(ctx, base, thread_scratch_release, scratch);
})

// Deletes everything from three tables that is marked to be deleted.
//   In:  nothing
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821E61C0, tables_delete_marked, {
    GuestFrame frame(ctx, base, 48);
    const uint32_t entryAt = frame.Address(0), walk = frame.Address(4);
    // The campaigns, the levels and one more table of maps
    for (const uint32_t tableAt : { kCampaigns, kCampaigns + 4, kCampaigns + 12 })
    {
        BeginTableSearch(walk, Load32(tableAt));
        for (;;)
        {
            const uint32_t entry = Call(ctx, base, data_iterator_next, walk);
            Store32(entryAt, entry);
            if (entry == 0)
                break;
            if ((Load16(entry + 2) & 1) != 0)
                Call(ctx, base, datum_delete, Load32(tableAt), Load32(walk + 4));
        }
    }
    return 0;
})

// Closes the file of a reader, once all that it still reads is there, and makes the reader empty.
//   In:  r3 the reader {.., +112 the file, or -1}
//   Out: r3 = 1 when the file was closed, else 0
// (name unconfirmed)
H3_REPLACE_INT(821EE278, stream_close, {
    constexpr uint32_t kCloseFile = 0x821EFB90, kIsNotZero = 0x82084F90;    // sub_821EFB90, what the task does; sub_82084F90, a question to wait with
    constexpr uint32_t kTaskSize = 288;
    const uint32_t reader = ctx.r3.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t isDone = frame.Address(0), task = frame.Address(16);
    uint32_t wasClosed = 0;
    if (Load32(kFilesAreOff) != 1 && Load32(reader + 112) != 0 && Load32(reader + 112) != kNone)
    {
        Call(ctx, base, stream_finish_pieces, reader);
        // The file is closed by the thread for files, as a task of its own; this thread waits for it
        Store32(isDone, 0);
        for (uint32_t k = 0; k < kTaskSize; k += 4)
            Store32(task + k, 0);
        Store32(task, Load32(reader + 112));
        if (Call(ctx, base, file_work_add, 9u, task, 0u, kCloseFile, isDone, 1u) != kNone)
        {
            Call(ctx, base, wait_until_done, isDone, kIsNotZero, 0u, 0u, 0u, 0u);
            wasClosed = 1;
        }
    }
    // The reader is empty in any case
    Call(ctx, base, stream_clear, reader);
    return wasClosed;
})
