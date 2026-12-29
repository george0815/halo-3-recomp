// The world of the physics library (Havok): setting it up, what it knows about the game's objects, and how much memory it uses. Maps that
// players have changed in Forge: making, reading and changing the list of their objects. Reading saved games.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__KeTlsGetValue);
PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820F1820, object_involves_player);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103258, placed_thing_get_transform);
H3_GAME_FUNCTION(82106D08, block_cursor_advance);
H3_GAME_FUNCTION(82107350, shared_list_clear);
H3_GAME_FUNCTION(82142210, resource_holder_get_data);
H3_GAME_FUNCTION(82142338, memory_copy_lines);
H3_GAME_FUNCTION(8219BCB0, saved_game_make_code);
H3_GAME_FUNCTION(8219EFC0, wait_until_done);
H3_GAME_FUNCTION(821BB160, physics_make_all_bodies);
H3_GAME_FUNCTION(821BB300, physics_world_create);
H3_GAME_FUNCTION(821BC038, geometry_add);
H3_GAME_FUNCTION(821BC120, physics_add_all_bodies);
H3_GAME_FUNCTION(821BC690, physics_add_part_of_level);
H3_GAME_FUNCTION(821BD590, physics_print_nothing);
H3_GAME_FUNCTION(821BE6A8, shared_object_set);
H3_GAME_FUNCTION(821BEED0, country_from_console);
H3_GAME_FUNCTION(821C2950, game_rules_copy_as_kind);
H3_GAME_FUNCTION(821C2AC0, game_rules_are_same);
H3_GAME_FUNCTION(821C2DB0, game_rules_begin);
H3_GAME_FUNCTION(821CE2E8, map_placement_initialize);
H3_GAME_FUNCTION(821CE398, map_placement_construct);
H3_GAME_FUNCTION(821D0F88, map_variant_count_kind);
H3_GAME_FUNCTION(821D5488, buffer_end_use);
H3_GAME_FUNCTION(821D6118, saved_game_write_step);
H3_GAME_FUNCTION(821D62A0, work_finish);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821E97E0, bitstream_read_stored_head);
H3_GAME_FUNCTION(821EBD10, big_memory_get);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821ED668, file_write_begin);
H3_GAME_FUNCTION(8221FF58, stream_search_begin);
H3_GAME_FUNCTION(8221FFC8, bit_masks_merge_chosen);
H3_GAME_FUNCTION(82220028, bit_masks_merge_list);
H3_GAME_FUNCTION(82220C70, bits_read_axes);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(822480D8, contact_groups_end_step);
H3_GAME_FUNCTION(8225E5B0, physics_memory_create);
H3_GAME_FUNCTION(8225E680, static_heap_initialize);
H3_GAME_FUNCTION(8225E978, physics_get_memory_use);
H3_GAME_FUNCTION(82260548, named_lock_add_to_list);
H3_GAME_FUNCTION(8226D5E0, forge_let_go_of_index);
H3_GAME_FUNCTION(8226D7E8, forge_is_running);
H3_GAME_FUNCTION(822736D0, clean_up_forget_map_index);
H3_GAME_FUNCTION(823A9CB0, network_note_map_place_change);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F110, XGetLocale);
PPC_EXTERN_FUNC(sub_82609D48);
PPC_EXTERN_FUNC(sub_82609DD0);
H3_GAME_FUNCTION(8260A298, havok_memory_allocate);
PPC_EXTERN_FUNC(sub_8260AA80);
PPC_EXTERN_FUNC(sub_8261AE98);
H3_GAME_FUNCTION(8263AC60, havok_reference_remove);
PPC_EXTERN_FUNC(sub_8263BCE0);
H3_GAME_FUNCTION(8263D638, havok_world_remove_phantom);
H3_GAME_FUNCTION(8263E6F0, havok_world_add_phantom);
PPC_EXTERN_FUNC(sub_82640368);
PPC_EXTERN_FUNC(sub_826453C8);
H3_GAME_FUNCTION(8264ACA0, havok_shape_phantom_new);

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    constexpr uint32_t kShapesBytes = 64;

    // A map that was changed in Forge: {.., +224 and +256 which map, +248 (16 bits) which version, +250 to +254 (16 bits) how many objects
    // it has, or can have, +260 24 bytes: how large the map is, .., +304 640 objects of 84 bytes, .., +54064 14 numbers of 16 bits, +54092
    // 256 kinds of objects of 12 bytes}
    constexpr uint32_t kObjects2 = 304, kObjectBytes = 84, kMostObjects = 640;
    constexpr uint32_t kStarts = 54064, kStartCount = 14, kKinds = 54092, kKindBytes = 12, kMostKinds = 256;

    // Marks one of its objects as belonging to no other: {.., +52, +56 (16 bits), +58, +59 (bytes)}
    void ForgetParent(uint32_t object)
    {
        Store8(object + 58, 0xFF);
        Store8(object + 59, 0xFF);
        Store16(object + 56, 0xFFFF);
        Store32(object + 52, kNone);
    }
    // Whether this console only shows what another one decides
    bool IsGuest(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient; }

    // Are two texts of the game's memory the same?
    bool SameText(uint32_t a, uint32_t b)
    {
        for (;; ++a, ++b)
        {
            const uint32_t letter = Load8(a);
            if (letter != Load8(b))
                return false;
            if (letter == 0)
                return true;
        }
    }
}

// Goes through everything in the header of a map that needs data from the map's file, to find out what has to be loaded.
//   In:  r3 the store of loaded data {.., +36 the maps, +40 (16 bits) which one, .., +64, +68, +72 numbers that are added}; r4 where to put
//        the result
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B3F00, data_store_list_header_parts, {
    constexpr uint32_t kMemory = kLevelFile + 12304, kUsesPieces = 0x8B61C;
    const uint32_t store = ctx.r3.u32, target = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Of each loaded map there is a pair {.., +4 its header}
    const uint32_t list = frame.Address(0);
    const uint32_t header = Load32(Load32(Load32(store + 36) + 12) + uint32_t(int32_t(int16_t(Load32(store + 40)))) * 8 + 4);
    Call(ctx, base, stream_search_begin, list, Load32(header + 88), target, Load32(Load32(kMemory) + 8), 0u,
        uint32_t(Load8(store + kUsesPieces)));
    Call(ctx, base, bit_masks_merge_list, list, header + 112);
    // Where a list is in the header, and where in the store the number is that belongs to it
    const auto AddList = [&](uint32_t at, uint32_t number) {
        return Call(ctx, base, bit_masks_merge_chosen, list, header + at, Load32(store + number));
    };
    // Five lists; each has its own number that is added to the entries. What each list is for isn't known
    AddList(172, 64);
    AddList(184, 64);
    AddList(196, 64);
    AddList(100, 68);
    return AddList(208, 72);
})

// Do two descriptions of a game mean the same level and the same kind of game?
//   In:  r3 one {+0 kind: 1 campaign, 2 multiplayer, +6 (16 bits), +36 the level's file, +316 (16 bits) how difficult, +552 the rules}; r4
//        the other one
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821B8600, game_options_match, {
    constexpr uint32_t kCampaign = 1, kMultiplayer = 2;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, kind = Load32(first);
    if (!SameText(first + 36, second + 36) || kind != Load32(second) || Load16(first + 6) != Load16(second + 6))
        return 0u;
    // In the campaign the difficulty matters, too, and in a match the rules
    if (kind == kCampaign)
        return Load16(first + 316) == Load16(second + 316) ? 1u : 0u;
    if (kind == kMultiplayer)
        return True(Call(ctx, base, game_rules_are_same, first + 552, second + 552)) ? 1u : 0u;
    return 1u;
})

// Sets up the physics for a level: an empty world, and the shapes of the level's parts in it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BABE0, physics_begin_level, {
    constexpr uint32_t kSettings = 0x8275DD10, kSeed = 0x827CE564, kReport = 0x825BEC98;
    constexpr uint32_t kFilter = 0x827832F4, kWatcher = 0x827F18B8, kOther = 0x827EAD0C;
    constexpr uint32_t kIsRestart = 0x828C4259;
    constexpr uint32_t kBusy = vars::kPhysicsWorld + 76, kMayChange = vars::kPhysicsWorld + 85,
        kSolverInfo = vars::kPhysicsWorld + 88;
    GuestFrame frame(ctx, base, 80);
    // Only now bodies may come and go
    if (Load8(kSettings + 43) == 0)
        Store8(kMayChange, 1);

    // Forget everything of the level before
    Store32(kBusy, Load32(kBusy) + 1);
    Call(ctx, base, memory_fill, kPhysicsBlocks, kNone, 8192u);
    Call(ctx, base, memory_fill, kPhysicsBlocks + 8192, kNone, 6144u);
    Store32(kPhysicsBlocks + 0x19800, 0);
    Store32(kPhysicsBlocks + 0x19804, 0);
    Store8(kPhysicsBlocks + 0x19808, 1);
    Store8(frame.Address(0), 0);
    // Since when the physics runs
    Store32(TlsSlot(ctx, tls::kPhysicsGameState), Load32(TlsSlot(ctx, kGameTime) + 12));
    // (What this function does isn't known; it is called before the physics library is used)
    Call(ctx, base, sub_8261AE98, 0u);
    Call(ctx, base, physics_memory_create);
    Store8(kSeed, 0);
    Call(ctx, base, memory_fill, kSolverInfo, 0u, 816u);

    // Memory for the physics library, and its solver
    Call(ctx, base, sub_82609DD0, kSolverInfo, kPhysicsMemoryManager, 0u);
    Call(ctx, base, sub_8260AA80, kPhysicsMemoryManager, kSolverInfo, kReport, 0u);
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    CallMethod(ctx, base, memory, 8, kPhysicsMemoryManager + 2608, 0x32000u);
    Call(ctx, base, shared_object_set, kFilter);

    // The object through which the physics library tells the game what happens
    Store32(kWatcher, 0x8204062C);
    Store32(vars::kPhysicsWorld + 64, 0);
    Store32(kWatcher + 4, 0x82001060);
    Store32(kWatcher + 8, 0);
    Store32(kWatcher + 12, 0);
    Store32(kWatcher + 16, 0x80000000);
    Call(ctx, base, named_lock_add_to_list, kWatcher + 32, 0u);
    Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, kWatcher + 44, 0u);
    Store64(kWatcher + 72, ~uint64_t(0));
    Store32(kWatcher + 20, kNone);
    Store8(kWatcher + 24, 0);
    Call(ctx, base, shared_list_clear, kWatcher);
    const uint32_t records = Load32(kPhysicsBodies);
    Store32(kOther, 0x82001074);
    Store8(records + 41, 1);
    Store32(kPhysicsListener, kWatcher);
    Store32(kPhysicsListenerSecond, kOther);
    Call(ctx, base, piece_store_reset, records);
    Store8(vars::kPhysicsWorld + 80, 1);
    Call(ctx, base, physics_world_create);
    if (Load8(kIsRestart) == 0)
        Store32(kPhysicsMemory + 0x3AB994, 2);

    // Shapes for each part of the level that is there now: one bit for each part
    for (int32_t part = -1;;)
    {
        const uint32_t seen = part < 0 ? 0 : part >= 31 ? kNone : (2u << part) - 1;
        const uint32_t parts = Load32(kActiveParts) & ~seen;
        if (parts == 0)
            break;
        part = std::countr_zero(parts);
        Call(ctx, base, physics_add_part_of_level, uint32_t(part));
    }
    Call(ctx, base, sub_82609D48);
    // Then the bodies of the objects
    if (Load32(kPhysicsMemory + 0x3AB9A0) == 0)
        Call(ctx, base, static_heap_initialize);
    for (uint32_t at = vars::kPhysicsWorld; at < vars::kPhysicsWorld + kShapesBytes; at += 4)
    {
        if (Load32(at) == 0)
            continue;
        Call(ctx, base, geometry_add, Load32(at), 1u);
        Call(ctx, base, sub_8263BCE0, Load32(at), Load32(kPhysicsListenerSecond));
    }
    uint32_t result = Call(ctx, base, physics_make_all_bodies);
    if (Load8(kSettings + 43) == 0)
    {
        Store8(kMayChange, 0);
        result = Call(ctx, base, physics_add_all_bodies);
    }
    if (Load8(TlsSlot(ctx, tls::kImpactGlobals) + 132) != 0)
        result = Call(ctx, base, contact_groups_end_step);
    // Now others may use it again
    Store32(kBusy, Load32(kBusy) - 1);
    return result;
})

// Something large (a mover, a lift) presses against a body of the physics. May the game remove the object that this body belongs to?
//   In:  r3 how urgent it is, 0 to 6; r4 the body; r5 (byte) at urgency 0: not 0 = consider it; r6 (byte) not 0 = also objects that are
//        still connected to the level; r7 (byte) not 0 = also what a player holds or sits in; r8 the object that presses
//   Out: r3 = the object, or -1
// (name unconfirmed)
H3_REPLACE_INT(821BD010, body_get_removable_object, {
    constexpr int32_t kWeapons = 2, kSmallThings = 3, kMachines = 4, kPlaced = 5, kLiving = 6;  // from which urgency on each may go
    constexpr uint32_t kIsLiving = 4099, kIsWeapon = 0x400, kIsSmall = 0x0C, kIsMachine = 0x800, kMultiplayer = 2;
    const int32_t urgency = int32_t(ctx.r3.u32);
    const bool consider = True(ctx.r5.u32), connectedToo = True(ctx.r6.u32), playersToo = True(ctx.r7.u32);
    const uint32_t presser = ctx.r8.u32;
    const uint32_t record = Call(ctx, base, havok_body_get_object, ctx.r4.u32);
    if (record == kNone)
        return kNone;
    // Bodies of the level itself belong to no object
    const uint32_t object = Load32(Element(Load32(kPhysicsBodies), record, 144) + 8);
    if (urgency == 0)
    {
        if (!consider || (True(Call(ctx, base, object_involves_player, object)) && !playersToo))
            return kNone;
        return object;
    }

    // Not when the one that presses carries it
    uint32_t outermost = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        outermost = next;
    if (outermost == presser || True(Call(ctx, base, object_is_map_variant_placed, object)))
        return kNone;

    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    // Nobody needs it (garbage), or a player has placed it in the changed map
    const bool isUseless = (Load8(data + 282) >> 1 & 1) != 0;
    const bool isPlaced = Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && Load16(data + 340) != 0xFFFF;
    if (!connectedToo && (Load8(entry + 2) & 1) == 0)
        return kNone;
    if (isUseless)
        return object;
    if (isPlaced)
        return urgency < kPlaced ? kNone : object;

    const uint32_t kind = ShiftBit(Load8(entry + 3));
    if ((kind & kIsLiving) != 0)
        return urgency < kLiving || True(Call(ctx, base, object_involves_player, object)) ? kNone : object;
    // Of the others, weapons go first, then small things such as grenades, then machines
    int32_t from = kMachines;
    if ((kind & kIsWeapon) != 0)
        from = kWeapons;
    else if ((kind & kIsSmall) != 0)
        from = kSmallThings;
    else if ((kind & kIsMachine) == 0)
        return kNone;
    return urgency < from ? kNone : object;
})

// Writes down how much memory and how many things the physics library uses, for the people who made the game.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821BD5E0, physics_write_statistics, {
    constexpr uint32_t kTitleColor = 0x8274B754, kListColor = 0x8274B758, kKilo = 0x82000978;  // 1 / 1024
    constexpr uint32_t kHundred = 0x82022BA4, kTotal = 0x82058808, kNothing = 0x82000CA0;
    const uint32_t world = Load32(kHavokWorld);
    if (world == 0 || Load32(world + 32) == 0)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 512);
    const uint32_t awakeIslands = Load32(world + 44), sleepingIslands = Load32(world + 56);
    const uint32_t fixed = Load32(Load32(world + 32) + 80);

    // Numbers with a point go to the function that writes as the raw bits of a double
    const auto Number = [&](double value) { return Whole{std::bit_cast<uint64_t>(value)}; };
    const double kilo = Real(kKilo);
    const auto Kilobytes = [&](uint32_t bytes) { return Number(Single(ToReal(bytes) * kilo)); };
    const auto Write = [&](uint32_t color, uint32_t text, auto... values) {
        return Call(ctx, base, physics_print_nothing, 1u, color, text, values...);
    };

    // Count the bodies that move, first those that are awake, then those that sleep
    const uint32_t walk = frame.Address(80);
    const auto CountBodies = [&](uint32_t which) {
        Store32(walk + 12, world);
        Store32(walk + 16, which);
        Store8(walk + 1, 0);
        Store32(walk + 4, kNone);
        Store32(walk + 8, kNone);
        Store8(walk, 1);
        uint32_t count = 0;
        while (True(Call(ctx, base, block_cursor_advance, walk)))
            ++count;
        return count;
    };
    const uint32_t counter = Load16(kPhysicsDepth);
    const uint32_t awake = CountBodies(0), sleeping = CountBodies(1);
    Store16(kPhysicsDepth, counter);
    Write(Load32(kTitleColor), 0x8203BED8);                      // "Havok Performance Stats"
    Write(0u, 0x8203BEF0, awakeIslands, sleepingIslands);        // "simulation islands (active/inactive): .."
    Write(0u, 0x8203BF20, fixed);                                // "fixed entities: .."
    Write(0u, 0x8203BF50, awake, sleeping);                      // "dynamic entities (active/inactive): .."

    // {+0 all pages in use, +4 pages, +8 used ones, +12 and +16 of the last page, +20 the part that is used, +24 lists of sizes, .., +216
    // all of the changing memory, +220 how many lists, +224 the first store, +236 the second, +252 for finding mistakes, +256 the third}
    const uint32_t memory = frame.Address(112);
    Call(ctx, base, physics_get_memory_use, memory);
    const double used = Real(memory + 20);
    const uint32_t changing = Load32(memory + 216);
    Write(Load32(kTitleColor), 0x8203BF80, Whole{Load64(kTotal)}, Kilobytes(Load32(memory + 236) + Load32(memory + 252) + changing),
          Number(Single(used * Real(kHundred))));                // "Havok Memory (total .., debug .., percent used ..)"
    const auto WriteStore = [&](uint32_t text, uint32_t at, uint32_t requests) {
        Write(Load32(kTitleColor), text, Kilobytes(Load32(memory + at + 4)), Kilobytes(Load32(memory + at)), Load32(memory + requests));
    };
    WriteStore(0x8203BFC0, 224, 232);                            // "Startup pool: .."
    WriteStore(0x8203BFF0, 240, 248);                            // "Overflow pool: .."
    WriteStore(0x8203C024, 256, 268);                            // "2nd Overflow pool: .."
    const uint32_t last = Load32(memory + 12), pages = Load32(memory + 4), usedPages = Load32(memory + 8);
    Write(Load32(kTitleColor), 0x8203C060, Kilobytes(Load32(memory) - changing), usedPages, pages, Kilobytes(last),
          Kilobytes(last - Load32(memory + 16)));                // "Runtime Pool ..: usage==pages(..)*size(..)+last(..)"
    Write(Load32(kTitleColor), 0x8203C0A8, Number(Single(ToReal(usedPages) / ToReal(pages))),
          Number(used));
    const int32_t lists = int32_t(Load32(memory + 220));
    for (int32_t i = 0; i < lists; ++i)
    {
        const uint32_t list = memory + 24 + uint32_t(i) * 12;
        Write(Load32(kListColor), 0x8203C0D4, uint32_t(i), Load32(list), Load32(list + 8), Load32(list + 4));
    }

    // What the game itself keeps for each of its objects in the physics
    const uint32_t search = frame.Address(84);
    BeginTableSearch(search, Load32(kPhysicsBodies));
    struct Total
    {
        uint32_t all = 0;
        int32_t most = 0;
        void Add(uint32_t bytes)
        {
            all += bytes;
            most = std::max(most, int32_t(bytes));
        }
    } bodies, contacts, others;
    constexpr uint32_t kCountBits = 0x3FFFFFFF;
    while (const uint32_t record = Call(ctx, base, data_iterator_next, search))
    {
        const uint32_t shape = Load32(record + 128);
        uint32_t bodyBytes = (Load32(record + 40) & kCountBits) * 72;
        const int32_t count = int32_t(Load32(record + 36));
        for (int32_t i = 0; i < count; ++i)
        {
            // Up to four points have room in the entry itself
            const int32_t points = int32_t(Load32(Load32(record + 32) + 16 + uint32_t(i) * 72));
            if (points > 4)
                bodyBytes += uint32_t((points + 3) >> 2) * 4;
        }
        bodies.Add(bodyBytes);
        contacts.Add(shape == 0 ? 0 : (Load32(shape + 8) & kCountBits) * 12);
        others.Add((Load32(record + 124) & kCountBits) * 12);
    }
    Write(Load32(kTitleColor), 0x8203C0E8);                      // "Havok Component Meta Information Resource Stats"
    Write(0u, 0x8203C118, Whole{Load64(kNothing)}, 0u, Kilobytes(bodies.all), uint32_t(bodies.most));
    Write(0u, 0x8203C178, Kilobytes(contacts.all), uint32_t(contacts.most), Kilobytes(others.all), uint32_t(others.most));
    return Write(0u, 0x8203C1CC, Kilobytes(others.all + contacts.all + bodies.all));
})

// Lets those groups of bodies that touch each other (Havok's "islands") sleep in which every body belongs to an object that the game
// doesn't need to move.
//   Out: r3 = the world of the physics library
// (name unconfirmed)
H3_REPLACE_INT(821BDFF0, physics_rest_islands, {
    constexpr uint32_t kObjectProperty = 0x2001, kMayRest = 0x200;
    // Which object's record belongs to a body: the bodies have numbered properties
    const auto RecordOf = [](uint32_t body) {
        const uint32_t properties = Load32(body + 76);
        const int32_t count = int32_t(Load32(body + 80));
        for (int32_t i = 0; i < count; ++i)
            if (Load32(properties + uint32_t(i) * 16) == kObjectProperty)
                return Load32(properties + uint32_t(i) * 16 + 12);
        return 0u;
    };
    uint32_t world = Load32(kHavokWorld);
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(world + 44)); ++i)
    {
        const uint32_t island = Load32(Load32(world + 40) + i * 4);
        const int32_t bodies = int32_t(Load32(island + 80));
        int32_t mayRest = 0;
        for (int32_t k = 0; k < bodies; ++k)
        {
            // Counts the bodies whose object says that it may rest
            const uint32_t record = RecordOf(Load32(Load32(island + 76) + uint32_t(k) * 4));
            if (record == 0 || record == kNone)
                continue;
            const uint32_t object = Load32(Element(Load32(kPhysicsBodies), record, 144) + 8);
            if ((Load32(Data(ctx, object) + 172) & kMayRest) != 0)
                ++mayRest;
        }
        // One that must be moved keeps all awake
        if (mayRest != bodies)
            continue;
        Call(ctx, base, sub_826453C8, world, island);
        world = Load32(kHavokWorld);
    }
    return world;
})

// Does a shape touch anything in the world of the physics, if it is put at a certain place?
//   In:  r3 the shape; r4 what to leave out; r5 where: rotation and place; r6 which kinds of things count
//   Out: r3 (byte) = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(821BE1E0, physics_shape_touches_anything, {
    constexpr uint32_t kCollector = 0x8203C1F4, kProbeBytes = 320, kProbeKind = 47;
    const uint32_t shape = ctx.r3.u32, leaveOut = ctx.r4.u32, placement = ctx.r5.u32, kinds = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    // Who is told about each thing that it touches: {its functions, +4 (byte) enough, +8 (byte) something was found, +12 leave out}
    const uint32_t collector = frame.Address(0), matrix = frame.Address(16);
    Store32(collector + 12, leaveOut);
    Store8(collector + 4, 0);
    Store32(collector, kCollector);
    Store8(collector + 8, 0);
    Call(ctx, base, placed_thing_get_transform, matrix, placement);

    // Put a thing with that shape into the world for a moment, that only notes what it touches
    const uint32_t memory = Call(ctx, base, __imp__KeTlsGetValue, Load32(kPhysicsMemorySlot));
    const uint32_t room = Call(ctx, base, havok_memory_allocate, memory, kProbeBytes, kProbeKind);
    Store16(room + 4, kProbeBytes);
    const uint32_t probe = Call(ctx, base, havok_shape_phantom_new, room, shape, matrix, kinds);
    Call(ctx, base, havok_world_add_phantom, Load32(kHavokWorld), probe);
    CallMethod(ctx, base, probe, 56, collector);
    const uint32_t world = Load32(kHavokWorld), found = Load8(collector + 8);
    Call(ctx, base, havok_world_remove_phantom, world, probe);
    Call(ctx, base, havok_reference_remove, probe);
    return found;
})

// Puts the shapes of the level's parts into the world of the physics.
//   Out: r3 = the world, or 0
// (name unconfirmed)
H3_REPLACE_INT(821BE390, physics_add_level_shapes, {
    GuestFrame frame(ctx, base, 48);
    Store8(frame.Address(0), 0);
    // (What this function does isn't known; it is called before the physics library is used)
    Call(ctx, base, sub_8261AE98, 0u);
    const uint32_t world = Load32(kHavokWorld);
    // Is there any shape at all?
    bool hasAny = false;
    for (uint32_t i = 0; i < kShapesBytes; i += 4)
        hasAny = hasAny || Load32(vars::kPhysicsWorld + i) != 0;
    if (world == 0 || !hasAny)
        return world;
    // Other functions mustn't touch the world meanwhile
    Store8(kPhysicsIsWorking, 1);
    for (uint32_t i = 0; i < kShapesBytes; i += 4)
        if (const uint32_t shape = Load32(vars::kPhysicsWorld + i); shape != 0)
            Call(ctx, base, sub_82640368, Load32(kHavokWorld), shape, 1u, 1u);
    Store8(kPhysicsIsWorking, 0);
    return Load32(kHavokWorld);
})

// Gives the short name of a language, as it is used in the names of files ("jpn", "de", "fr", ..).
//   In:  r3 language, 0 to 11; r4 (byte) for English: not 0 = an empty text instead of "en"
//   Out: r3 = address of the text
// (name unconfirmed)
H3_REPLACE_INT(821BEC80, language_get_short_name, {
    constexpr uint32_t kNames = 0x8203C204, kEmpty = 0x820009C0;  // en, jpn, de, fr, sp, mx, it, kor, cht, chs, pt, pl
    const uint32_t language = ctx.r3.u32;
    return language == 0 && True(ctx.r4.u32) ? kEmpty : kNames + language * 4;
})

// Turns the console's number for a language into the game's own.
//   In:  r3 the console's: 1 English, 2 Japanese, 3 German, 4 French, 5 Spanish, 6 Italian, 7 Korean, 8 Chinese, 9 Portuguese, 10 Polish
//   Out: r3 = the game's: 0 English and all others, 1 Japanese, 2 German, .. (see language_get_short_name)
// (name unconfirmed)
H3_REPLACE_INT(821BF5E8, language_from_console, {
    constexpr uint32_t kSpanish = 5, kKnownCountry = 0x8274B544;
    static constexpr uint32_t kOurs[] = {0, 0, 1, 2, 3, kNone, 6, 7, 8, 10, 9};
    const uint32_t language = ctx.r3.u32;
    // Numbers that the game doesn't know become English
    if (language == 0 || language >= std::size(kOurs))
        return 0u;
    if (language != kSpanish)
        return kOurs[language];

    // Spanish is a matter of the country: Mexico and some others in America have a version of their own. Ask the console once
    constexpr uint32_t kSpain = 4, kMexico = 5;
    uint32_t country = Load32(kKnownCountry);
    if (country == kNone)
    {
        country = Call(ctx, base, country_from_console, Call(ctx, base, XGetLocale));
        Store32(kKnownCountry, country);
    }
    // The console's numbers of those countries
    const bool isAmerican = country == 4 || country == 5 || country == 7 || country == 21 || country == 35;
    return isAmerican ? kMexico : kSpain;
})

// Makes one number out of any data, such that other data almost surely gives another number (Bob Jenkins' "lookup3").
//   In:  r3 a number to begin with; r4 the data; r5 how many bytes
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(821C21D0, data_get_hash, {
    uint32_t at = ctx.r4.u32, left = ctx.r5.u32;
    // Three numbers that are mixed with the data
    uint32_t c = ctx.r3.u32 + left + 0xDEADBEEF, b = c, a = c;
    // Twelve bytes at once
    for (; left > 12; left -= 12, at += 12)
    {
        a += Load32(at);
        b += Load32(at + 4);
        c += Load32(at + 8);
        // Every bit of the data has to change many bits of the result
        const auto Mix = [](uint32_t& x, uint32_t y, int by) { x = (x - y) ^ std::rotl(y, by); };
        Mix(a, c, 4);
        c += b;
        Mix(b, a, 6);
        a += c;
        Mix(c, b, 8);
        b += a;
        Mix(a, c, 16);
        c += b;
        Mix(b, a, 19);
        a += c;
        Mix(c, b, 4);
        b += a;
    }
    if (left == 0)
        return c;

    // The last bytes, 1 to 12: as many of each number as there are
    const auto Part = [](uint32_t address, uint32_t bytes) -> uint32_t {
        if (bytes >= 4)
            return Load32(address);
        if (bytes == 3)
            return Load32(address) >> 8;
        return bytes == 2 ? uint32_t(Load16(address)) : uint32_t(Load8(address));
    };
    a += Part(at, left);
    if (left > 4)
        b += Part(at + 4, left - 4);
    if (left > 8)
        c += Part(at + 8, left - 8);
    // Mix once more, so that the last bytes count as much as all others
    const auto Finish = [](uint32_t& x, uint32_t y, int by) { x = (x ^ y) - std::rotl(y, by); };
    Finish(c, b, 14);
    Finish(a, c, 11);
    Finish(b, a, 25);
    Finish(c, b, 16);
    Finish(a, c, 4);
    Finish(b, a, 14);
    Finish(c, b, 24);
    return c;
})

// Takes over the rules of a multiplayer game, and has their own function check them.
//   In:  r3 where to {+0 which kind of game, +4 the rules {their functions, ..}, .., +428 (16 bits) bits}; r4 from where
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821C29C8, game_rules_copy, {
    constexpr uint32_t kFirstKind = 1, kLastKind = 10, kBuiltIn = 1;
    const uint32_t rules = ctx.r3.u32, from = ctx.r4.u32, kind = Load32(from), own = rules + 4, bitsAt = own + 424;
    // A kind that exists; otherwise begin with rules of no kind
    if (int32_t(kind) >= int32_t(kFirstKind) && int32_t(kind) <= int32_t(kLastKind))
        Call(ctx, base, game_rules_copy_as_kind, rules, from);
    else
        Call(ctx, base, game_rules_begin, rules, 0u);

    // Checking must not take away that they came with the game
    const uint32_t isBuiltIn = Load16(bitsAt) & kBuiltIn, now = Load32(rules);
    if (now != 5 && now != 6)
        Store16(bitsAt, Load16(bitsAt) & ~kBuiltIn);
    // The function of these rules puts numbers right that can't be
    const uint32_t result = CallMethod(ctx, base, own, 12);
    Store16(bitsAt, (Load16(bitsAt) & ~kBuiltIn) | isBuiltIn);
    return result;
})

// Makes an empty changed map (see kObjects2) for a level, or the one that the level comes with.
//   In:  r3 where; r4 which level, or -1
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821CE960, map_variant_begin, {
    constexpr uint32_t kBytes = 57488, kVersion = 12, kMinusOne = 0x82032938, kNoSize = 0x827C5D34;
    constexpr uint32_t kFileBytes = 57840;
    const uint32_t map = ctx.r3.u32, level = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1024);
    const uint32_t kind = frame.Address(4), object = frame.Address(16), levelInfo = frame.Address(112);
    Call(ctx, base, map_placement_construct, object);
    StoreFloat(kind + 4, Real(kMinusOne));
    Store32(kind, 0x000000FF);  // {how many, at least, at most, what one costs}
    Call(ctx, base, memory_fill, map, 0u, kBytes);
    Store32(map + 256, level);
    Store8(map + 297, 1);
    for (uint32_t i = 0; i < 80; ++i)
        Store32(map + 57164 + i * 4, kNone);

    // The first object, and copies of it: copying forward by one object's size fills all the rest
    const uint32_t first = map + kObjects2;
    Call(ctx, base, memory_copy, first, object, kObjectBytes);
    uint32_t result = Call(ctx, base, memory_copy_words, first + kObjectBytes, first, (kMostObjects - 1) * kObjectBytes);
    // The same for the kinds of objects
    const uint32_t kinds = map + kKinds;
    Store32(kinds, kNone);
    Copy(kinds + 4, kind, 8);
    result = Call(ctx, base, memory_copy_words, kinds + kKindBytes, kinds, (kMostKinds - 1) * kKindBytes);

    Store16(map + 248, kVersion);
    for (uint32_t i = 0; i < kStartCount; ++i)
        Store16(map + kStarts + i * 2, 0xFFFF);
    Store16(map + 252, 0);
    Store16(map + 250, 0);
    Store16(map + 254, 0);
    Copy(map + 260, kNoSize, 24);
    Store8(map + 296, 0);
    StoreFloat(map + 292, Real(kZero));
    Store32(map + 284, 10);
    StoreFloat(map + 288, Real(kZero));
    if (level != kNone)
    {
        // The level's name and description, if it is in the list of all levels
        result = Call(ctx, base, level_table_find, Load32(kCampaigns + 12), level, levelInfo);
        if (True(result))
        {
            result = Call(ctx, base, saved_file_make_head, map, kNone, 10u, levelInfo + 8, levelInfo + 72, 0u, kFileBytes);
            Store32(map + 224, level);
        }
    }
    Store32(map + 300, kNone);
    return result;
})

// Reads a changed map (see kObjects2) from a stream of bits that another console has sent, or that is in a file.
//   In:  r3 where to put it; r4 the stream
//   Out: r3 = 1, or 0 when its numbers can't be right
// (name unconfirmed)
H3_REPLACE_INT(821D0388, map_variant_read, {
    constexpr uint32_t kLongest = 0x82035AD0, kMinusOne = 0x82032938, kAxesName = 0x8203CB5C;  // 60; "variant-object-axes"
    const uint32_t map = ctx.r3.u32, stream = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Bits = [&](uint32_t count) { return Call(ctx, base, bitstream_read_bits, stream, count); };
    const auto Bit = [&] { return True(Call(ctx, base, bitstream_read_bool, stream)); };
    const auto Bytes = [&](uint32_t to, uint32_t bits) { Call(ctx, base, bitstream_read_raw, stream, to, bits); };
    const auto Word = [&] { return Call(ctx, base, bitstream_read_bits_64, stream, 32u); };

    // First what describes the map: its name, who made it, and so on
    Call(ctx, base, bitstream_read_stored_head, map, stream);
    Store16(map + 248, Bits(8));
    Store32(map + 300, Bits(32));
    Store16(map + 250, Bits(10));
    Store16(map + 252, Bits(10));
    Store16(map + 254, Bits(9));
    // How many entries there are; more than there is room for can't be right
    const int32_t objects = Short(map + 252), kinds = Short(map + 254);
    const bool isGood = objects >= 0 && objects <= int32_t(kMostObjects) && kinds >= 0 && kinds <= int32_t(kMostKinds);
    // Which level it belongs to, and how large the part is in which places can lie
    Store32(map + 256, Bits(32));
    Store8(map + 297, Call(ctx, base, bitstream_read_bool, stream));
    const uint32_t size = map + 260;
    Bytes(size, 192);
    Store32(map + 284, Bits(4));
    Store32(map + 288, Word());
    Store32(map + 292, Word());
    if (!isGood)
        return 0u;

    // A length from 0 to 60, sent in 16 bits
    const auto Length = [&] {
        const uint32_t number = Bits(16);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kLongest);
        Call(ctx, base, real_dequantize, number, ctx.r4.u32, ctx.r5.u32, 16u, 0u);
        return ctx.f1.f64;
    };
    constexpr int32_t kBall = 1, kPipe = 2, kBox = 3;
    for (int32_t i = 0; i < int32_t(kMostObjects); ++i)
    {
        const uint32_t object = map + kObjects2 + uint32_t(i) * kObjectBytes;
        if (i >= Short(map + 252))
        {
            Call(ctx, base, map_placement_initialize, object);
            continue;
        }
        if (!Bit())
        {
            // An empty place in the list
            ForgetParent(object);
            Store16(object + 60, 0);
            Store8(object + 62, 12);
            Store8(object + 67, 0);
            StoreFloat(object + 80, Real(kZero));
            StoreFloat(object + 76, Real(kZero));
            Store8(object + 65, 0);
            StoreFloat(object + 72, Real(kZero));
            Store8(object + 64, 0);
            StoreFloat(object + 68, Real(kZero));
            Store8(object + 63, 9);
            Store8(object + 66, 0);
            continue;
        }
        // Its bits, and which kind of object
        Store16(object, Bits(16));
        Store32(object + 12, Bits(32));
        if (Bit())
            Bytes(object + 52, 64);
        else
            ForgetParent(object);
        if (!Bit())
            continue;  // it is where the level has it

        // Where it is (the finer the smaller the map) and how it is turned
        Call(ctx, base, bitstream_read_point, stream, object + 16, 16u, size);
        Call(ctx, base, bits_read_axes, stream, kAxesName, object + 28, object + 40);
        Store8(object + 66, Bits(8));
        Store8(object + 62, Bits(8));
        Store16(object + 60, Bits(16));
        Store8(object + 64, Bits(8));
        Store8(object + 65, Bits(8));
        Store8(object + 63, Bits(8));

        // Some mark an area, for example of a goal: how wide, how long, how far up and down
        const uint32_t shape = Bits(8);
        Store8(object + 67, shape);
        const int32_t area = int8_t(shape);
        if (area < kBall || area > kBox)
            continue;
        StoreFloat(object + 68, Length());
        if (area == kBox)
            StoreFloat(object + 72, Length());
        if (area == kPipe || area == kBox)
        {
            StoreFloat(object + 76, Length());
            StoreFloat(object + 80, Length());
        }
    }

    // At which entry each kind of object begins, 0 = nowhere
    for (uint32_t i = 0; i < kStartCount; ++i)
        Store16(map + kStarts + i * 2, Bits(9) - 1);
    // How many there may be of each kind, and what they cost
    for (int32_t i = 0; i < int32_t(kMostKinds); ++i)
    {
        const uint32_t kind = map + kKinds + uint32_t(i) * kKindBytes;
        if (i < Short(map + 254))
        {
            Bytes(kind, 96);
            continue;
        }
        StoreFloat(kind + 8, Real(kMinusOne));
        Store32(kind, kNone);
        Store32(kind + 4, 0x000000FF);
    }
    return 1u;
})

// Takes an object out of the list of a changed map, because it is gone or a player has deleted it.
//   In:  r3 the changed map (see kObjects2); r4 which object; r5 why (2 = a player deleted it)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D1AB0, map_variant_remove_object, {
    constexpr uint32_t kDeleted = 2, kWasMoved = 0x20, kStaysInList = 0x40, kChangedOnly = 8, kKeepsCopy = 0x80, kPlaceChanged = 0x2000;
    const uint32_t map = ctx.r3.u32, which = ctx.r4.u32;
    const bool isDeleted = ctx.r5.u32 == kDeleted;
    if (int32_t(which) < 0 || int32_t(which) >= Short(map + 252))
        return map;
    const uint32_t entry = map + kObjects2 + which * kObjectBytes, kind = Load32(entry + 12);
    // Whoever holds it lets it go
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, forge_let_go_of_index, which, ctx.r4.u32, 0u);

    // The object itself no longer knows its place in the list
    const uint32_t object = Load32(entry + 4);
    if (object != kNone)
    {
        if (isDeleted)
            Call(ctx, base, clean_up_forget_map_index, uint32_t(Short(Data(ctx, object) + 24)));
        Store16(Data(ctx, object) + 24, 0xFFFF);
        if (!IsGuest(ctx))
            Call(ctx, base, object_changed, object, kPlaceChanged);
    }
    else if (isDeleted)
    {
        Call(ctx, base, clean_up_forget_map_index, which);
    }

    const uint32_t bits = Load16(entry), copy = Load32(entry + 8);
    const bool removesCopy = (bits & kKeepsCopy) == 0 || isDeleted;
    if (isDeleted && (bits & kStaysInList) == 0)
    {
        if ((bits & kChangedOnly) != 0)
        {
            // The level itself has this object, so remember that it isn't wanted
            Store16(entry, bits | kWasMoved);
        }
        else
        {
            const uint32_t kindOfIt = Load32(entry + 12);
            Call(ctx, base, memory_fill, entry, 0u, kObjectBytes);
            ForgetParent(entry);
            Store32(entry + 8, kNone);
            Store16(entry + 2, 5);
            Store32(entry + 12, kindOfIt);
        }
    }
    Store32(entry + 4, kNone);

    // Tell the others in the game
    uint32_t result = Call(ctx, base, forge_is_running);
    if (True(result) && !IsGuest(ctx))
        result = Call(ctx, base, network_note_map_place_change, which, 2u, 0u);
    if (removesCopy && copy != kNone)
    {
        Store16(Data(ctx, copy) + 24, 0xFFFF);
        result = Call(ctx, base, object_delete, copy);
        Store32(entry + 8, kNone);
    }
    if (isDeleted && kind != kNone)
    {
        // There is one more to place of this kind
        Call(ctx, base, map_variant_count_kind, map, kind, 1u);
        result = Call(ctx, base, network_note_map_place_change, which, 8u, 0u);
    }
    return result;
})

// Gives a copy of the entry of an object in the list of a changed map.
//   In:  r3 the changed map (see kObjects2); r4 which object; r5 where to put the copy
//   Out: r3 = 1, or 0 when there is no such object
// (name unconfirmed)
H3_REPLACE_INT(821D20B8, map_variant_get_object, {
    const uint32_t map = ctx.r3.u32, which = ctx.r4.u32, copy = ctx.r5.u32;
    if (IsGuest(ctx))
    {
        // The list isn't complete here, so any place in it may be asked for
        if (which >= kMostObjects)
            return 0u;
    }
    else
    {
        const int32_t objects = Short(map + 252);
        if (objects == 0)
            Call(ctx, base, memory_fill, copy, 0u, kObjectBytes);
        if (objects == 0 || int32_t(which) < 0 || int32_t(which) >= objects)
            return 0u;
    }
    // The whole entry
    Call(ctx, base, memory_copy, copy, map + kObjects2 + which * kObjectBytes, kObjectBytes);
    return 1u;
})

// Hands over what was collected so far (such as the statistics of a game) to the thread that writes it: copies it into the next free block.
//   In:  r3 {.., +4 busy, .., +12 blocks of 16 bytes {+0 filled, +8 its memory}, .., +72 how many were handed over, .., +88 the memory
//        that is collected into, .., +100 how many bytes, .., +108 how many blocks, .., +116 how many parts, +124 the parts, 24 bytes each
//        {where in the memory, .., +12 function for after, +16 function for before}}
//   Out: r3 = 1, or 0 when that wasn't possible
// (name unconfirmed)
H3_REPLACE_INT(821D5888, collected_data_hand_over, {
    const uint32_t collector = ctx.r3.u32, busyAt = collector + 4;
    // Somebody may wait until this is over
    atomics::Exchange(base, busyAt, 1);
    // The blocks are used one after the other, and then again from the first one
    const int32_t blocks = int32_t(Load32(collector + 108)), handedOver = int32_t(Load32(collector + 72));
    const int32_t which = blocks == 0 ? handedOver : int32_t(int64_t(handedOver) % blocks);
    const uint32_t block = collector + uint32_t(which) * 16 + 12;
    uint32_t result = 0;
    if (which != -1 && Call(ctx, base, resource_holder_get_data, Load32(block + 8)) != 0)
    {
        // Each part of the memory may have a function that has to be called when the memory is written over, and when it is new
        const auto TellParts = [&](uint32_t function) {
            const uint32_t memory = Load32(Load32(block + 8) + 12);
            for (uint32_t i = 0; i < Load32(collector + 116); ++i)
            {
                const uint32_t part = collector + 124 + i * 24;
                if (Load32(part + function) != 0)
                    CallIndirect(ctx, base, Load32(part + function), Load32(part) + memory);
            }
        };
        // The old data may not be written yet
        const uint32_t wasFilled = Load32(block);
        atomics::Barrier();
        if (wasFilled != 0)
            TellParts(16);
        Call(ctx, base, memory_copy_lines, Load32(Load32(block + 8) + 12), Load32(Load32(collector + 88) + 12), Load32(collector + 100));
        TellParts(12);
        atomics::Barrier();
        // Only now the thread that writes may take it
        atomics::Exchange(base, block, 1);
        Call(ctx, base, buffer_end_use, Load32(block + 8));
        result = 1;
    }
    atomics::Exchange(base, busyAt, 0);
    return result;
})

// Begins to write the game's memory into one of the files for saved games. With enough memory another thread does it from a copy;
// otherwise the game waits until it is written.
//   In:  r3 which file
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821D6468, saved_game_begin_writing, {
    // {.., +12 the game's memory, .., +20 how many bytes, .., +38 (16 bits) which file, +40 (bytes) it is good, +44 the files, +52 how far
    // it is, +56 the copy, +60, +64, +68, +72}
    constexpr uint32_t kIsDone = 0x82084F90, kCopies = 1, kWrites = 2;
    const uint32_t file = ctx.r3.u32, isGoodAt = kStateMemoryIsThere + 40 + file;
    GuestFrame frame(ctx, base, 64);
    if (Load32(kStateMemoryIsThere + 56) != 0)
        Call(ctx, base, work_finish, Load32(kStateMemoryIsThere + 56));  // finish the one before
    Store16(kStateMemoryIsThere + 38, file);
    Store8(isGoodAt, 0);
    const uint32_t copy = Call(ctx, base, big_memory_get, 3u, 2u, Load32(kStateMemoryIsThere + 20), kSavedGameMemoryUser);
    Store32(kStateMemoryIsThere + 56, copy);
    if (copy != 0)
    {
        Store32(kStateMemoryIsThere + 52, kCopies);
        Store32(kStateMemoryIsThere + 60, kNone);
        for (uint32_t at = 64; at <= 72; at += 4)
        {
            atomics::Barrier();
            atomics::Exchange(base, kStateMemoryIsThere + at, 0);
        }
        Call(ctx, base, memory_copy, Load32(kStateMemoryIsThere + 56), Load32(kStateMemoryIsThere + 12), Load32(kStateMemoryIsThere + 20));
        Store32(kStateMemoryIsThere + 52, kWrites);
        return Call(ctx, base, saved_game_write_step);
    }

    // Write it at once, and wait
    const uint32_t done = frame.Address(16), written = frame.Address(20);
    Call(ctx, base, saved_game_make_code, 0u, 0u);
    Store32(done, 0);
    Store32(written, 0);
    Store32(frame.Address(12), done);
    Store32(frame.Address(4), written);
    Call(ctx, base, file_write_begin, Load32(kStateMemoryIsThere + 44 + file * 4), Load32(kStateMemoryIsThere + 12),
        Load32(kStateMemoryIsThere + 20), 0u, 0u, 8u, 6u, 1u);
    const uint32_t result = Call(ctx, base, wait_until_done, done, kIsDone, 1u, 0u, 0u, 0u);
    const uint32_t bytes = Load32(written);
    atomics::Barrier();
    Store8(isGoodAt, Load32(kStateMemoryIsThere + 20) == bytes ? 1 : 0);
    return result;
})
