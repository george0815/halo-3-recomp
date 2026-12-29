// Functions for the physics library and what connects it with the game, for the console's language, and for the kinds of game rules.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A0D80, objects_find_near);
H3_GAME_FUNCTION(820AC2E8, attachment_get_world_matrix);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820CC4B8, physics_work_memory_release);
H3_GAME_FUNCTION(820E0E18, zone_contains_object);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(82142278, resource_holder_try_lock);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BABE0, physics_begin_level);
H3_GAME_FUNCTION(821BAEF8, physics_world_dispose);
H3_GAME_FUNCTION(821BE748, physics_state_write_begin);
H3_GAME_FUNCTION(821BE940, objects_zone_entries_reset);
H3_GAME_FUNCTION(821BEBA8, portals_state_write_begin);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821BFDB0, string_table_find);
H3_GAME_FUNCTION(821C01B0, hkListShape_delete);  // hkListShape__vf8
H3_GAME_FUNCTION(821C1520, physics_holder_end);
H3_GAME_FUNCTION(821C1E98, lock_release_if_owned);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821D6DA8, state_hold_for_thread);
H3_GAME_FUNCTION(821D6E40, state_let_go_for_thread);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(821EC288, data_dispose);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(8224A5D0, havok_state_take_state);
H3_GAME_FUNCTION(8225E680, static_heap_initialize);
H3_GAME_FUNCTION(82262D90, physics_shape_make);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E518, memory_copy_words);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258EFF0, game_controlfp);
H3_GAME_FUNCTION(8258F158, float_settings_reset);
H3_GAME_FUNCTION(8259E430, SwitchToThread);
H3_GAME_FUNCTION(8259F080, XGetLanguage);
PPC_EXTERN_FUNC(sub_82609DD0);
H3_GAME_FUNCTION(82640720, physics_world_add_bodies);
H3_GAME_FUNCTION(826439D8, physics_world_add_joint);
H3_GAME_FUNCTION(82648688, physics_group_try_to_sleep);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
}

// Starts the physics library (Havok) when the program begins, and makes the tables that connect it with the game's objects.
H3_REPLACE_INT(821BA8D8, havok_initialize, {
    constexpr uint32_t kWorldStateName = 0x8203BEC8, kImpactsName = 0x8204001C, kImpactArraysName = 0x82040024, kImpactGlobalsName = 0x82040034,
        kBodiesName = 0x8204043C,
        kWorldStateDescription = 0x8274B8F8, kMonitorTime = 0x8274BFD0, kMonitorCount = 0x8274BFD8, kMonitorTexts = 0x8274BFE0,
            kImpactsMemory = 0x82783254, kImpactArraysMemory = 0x82783260,
        kImpactGlobalsMemory = 0x8278326C;
    GuestFrame frame(ctx, base, 32);
    // Everything between this and the last line counts as "the physics are being changed"
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    Store32(kStackedCount, 0);
    // The memory for the world: part of what a saved game contains
    const uint32_t worldState = Call(ctx, base, physics_state_write_begin, kWorldStateDescription, kWorldStateName, 0u, 8u);
    Store32(Load32(ctx.r13.u32) + tls::kPhysicsGameState, worldState);
    // The bodies of objects: 1500, with 144 bytes each
    const uint32_t bodies = Call(ctx, base, data_make, kBodiesName, 1500u, 144u, 4u, kMainMemory);
    Store32(kPhysicsBodies, bodies);
    Call(ctx, base, static_heap_initialize);
    // What touches each other
    const uint32_t contacts = Call(ctx, base, data_make, kImpactsName, 32u, 180u, 0u, kImpactsMemory);
    // (32 each: what touches, and with which points)
    Store32(Load32(ctx.r13.u32) + tls::kImpacts, contacts);
    const uint32_t contactsToo = Call(ctx, base, data_make, kImpactArraysName, 32u, 136u, 0u, kImpactArraysMemory);
    Store32(Load32(ctx.r13.u32) + tls::kImpactLists, contactsToo);
    // The impacts sorted by how important they are (see effect_list_sort), 140 bytes; +132: 1 while a step runs
    const uint32_t impactGlobals = Call(ctx, base, havok_state_take_state, kImpactGlobalsMemory, kImpactGlobalsName, 0u, 140u);
    Store8(impactGlobals + 132, 0);
    Store32(Load32(ctx.r13.u32) + tls::kImpactGlobals, impactGlobals);
    // The library's own notes about this thread begin empty
    Call(ctx, base, memory_fill, kPhysicsThreadMemory, 0u, 816u);
    Call(ctx, base, memory_fill, kMonitorTexts, 0u, 0x10000u);
    // A list of all that the library does wrong; the texts go into a buffer of 64 KB
    Call(ctx, base, sub_82609DD0, kPhysicsThreadMemory, kPhysicsMemoryManager, 0u);
    const uint32_t isReady = CallMethod(ctx, base, kPhysicsThreadMemory, 8, kMonitorTexts, 0x10000u);
    // No time has been measured yet
    Store64(kPhysicsThreadMonitor, 0);
    Store64(kMonitorTime, 0);
    Store32(kMonitorCount, 0);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return isReady;
})

// Ends the physics library with the program: deletes the tables and what the library itself uses.
H3_REPLACE_INT(821BAA60, havok_dispose, {
    GuestFrame frame(ctx, base, 48);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    // First the tables of what touches each other
    Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kImpacts));
    Call(ctx, base, data_dispose, TlsSlot(ctx, tls::kImpactLists));
    Store32(Load32(ctx.r13.u32) + tls::kImpacts, 0);
    Store32(Load32(ctx.r13.u32) + tls::kImpactLists, 0);
    // Then the bodies, and the library itself
    Call(ctx, base, physics_work_memory_release);
    Call(ctx, base, data_dispose, Load32(kPhysicsBodies));
    Store32(kPhysicsBodies, 0);
    const uint32_t done = Call(ctx, base, float_settings_reset);
    uint32_t out = done;
    // Set the processor's handling of numbers back to what it was
    if (Load8(kChecksRounding) != 0)
        out = Call(ctx, base, game_controlfp, 0x100001Fu, 0xFFFFFu);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return out;
})

// Empties the tables of the physics when a level begins.
//   Out: r3 = the place of the sorted list
H3_REPLACE_INT(821BAB00, havok_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 32);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    // Both tables of what touches each other: valid, but with nothing in them
    Store8(TlsSlot(ctx, tls::kImpacts) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kImpacts));
    Store8(TlsSlot(ctx, tls::kImpactLists) + 41, 1);
    Call(ctx, base, piece_store_reset, TlsSlot(ctx, tls::kImpactLists));
    // The sorted list of the impacts: 32 numbers, all "none"
    const uint32_t sortedImpacts = TlsSlot(ctx, tls::kImpactGlobals) + 4;
    Call(ctx, base, memory_fill, sortedImpacts, kNone, 128u);
    Store32(TlsSlot(ctx, tls::kImpactGlobals), kNone);
    Store32(TlsSlot(ctx, tls::kImpactGlobals) + 136, kNone);
    // And there is no world yet
    Store32(TlsSlot(ctx, tls::kPhysicsGameState), kNone);
    Store32(TlsSlot(ctx, tls::kPhysicsGameState) + 4, kNone);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return sortedImpacts;
})

// Marks two tables of the physics as unused when a level ends.
H3_REPLACE_INT(821BAB90, havok_dispose_from_old_map, {
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    Store8(TlsSlot(ctx, tls::kImpacts) + 41, 0);
    Store8(TlsSlot(ctx, tls::kImpactLists) + 41, 0);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return ctx.r3.u32;
})

// Builds the physics for the parts of the level that were loaded.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821BABD8, havok_initialize_for_new_structure_bsp, {
    return Call(ctx, base, physics_begin_level);
})

// Takes the physics down before other parts of the level are loaded.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821BAEF0, havok_dispose_from_old_structure_bsp, {
    return Call(ctx, base, physics_world_dispose);
})

// Does nothing. It stands where a function is needed but there is nothing to do.
// (name unconfirmed)
H3_REPLACE_INT(821BB690, do_nothing_821bb690, {
    return ctx.r3.u32;
})

// Does nothing, too.
// (name unconfirmed)
H3_REPLACE_INT(821BBF00, do_nothing_821bbf00, {
    return ctx.r3.u32;
})

// Puts all bodies into the world of the physics library when a level begins, in groups of up to 448 because that is much faster than one
// by one. Some bodies begin awake, the others asleep; those wait until something hits them.
// (name unconfirmed)
H3_REPLACE_INT(821BC120, physics_add_all_bodies, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 4304);
    constexpr uint32_t kLevelBodies = 0x8274B910, kMostLevelBodies = 16, kGroup = 448;  // the bodies of the level itself
    constexpr uint32_t kBits = 172, kTakesPart = 0x80, kIsAwake = 0x200, kBody = 160;   // of an object
    // of a body
    constexpr uint32_t kEntryBytes = 144, kParts = 32, kPartCount = 36, kJoints = 116, kJointCount = 120, kPartBytes = 72, kJointBytes = 12;
    const uint32_t awake = frame.Address(96), asleep = frame.Address(2144);
    uint32_t awakeCount = 0, asleepCount = 0;
    for (uint32_t i = 0; i < kMostLevelBodies; ++i)
    {
        const uint32_t body = Load32(kLevelBodies + i * 4);
        if (body != 0)
            Store32(awake + awakeCount++ * 4, body);
    }
    // The stand-ins of characters begin asleep. First they are gathered in a list of their own: only those that have a body already
    const uint32_t found = frame.Address(0), walk = frame.Address(4), standIns = frame.Address(32);
    Store32(walk + 8, kNone);
    Store32(walk + 4, kNone);
    Store32(walk, TlsSlot(ctx, tls::kPhysicsProxies));
    uint32_t standInCount = 0;
    uint32_t standIn = Call(ctx, base, data_iterator_next, walk);
    Store32(found, standIn);
    while (standIn != 0)
    {
        const uint32_t body = Load32(standIn + 4);
        if (body != 0)
            Store32(standIns + standInCount++ * 4, body);
        standIn = Call(ctx, base, data_iterator_next, walk);
        Store32(found, standIn);
    }
    if (standInCount != 0)
    {
        Call(ctx, base, memory_copy_words, asleep, standIns, standInCount * 4);
        asleepCount = standInCount;
    }
    // A walk through all objects: {.., +20 the object, +24 a mark (0x86868686 only marks the end of what belongs to it)}
    const uint32_t objects = frame.Address(0);
    const auto BeginWalk = [&] {
        for (uint32_t i = 0; i < 24; i += 4)
            Store32(objects + i, i == 4 || i == 20 ? kNone : 0);
        Store32(objects + 24, 0x86868686);
    };
    // The bodies of the object that the walk has reached, or 0 if it doesn't take part in the physics
    const auto BodyOfObject = [&](uint32_t data) {
        if ((Load32(data + kBits) & kTakesPart) == 0 || Load32(data + kBody) == kNone)
            return uint32_t(0);
        return Load32(Load32(kPhysicsBodies) + 68) + (Load32(data + kBody) & 0xFFFF) * kEntryBytes;
    };
    // Now all objects. Each body has a number of parts, and all of them go to one of the two lists
    BeginWalk();
    while (True(Call(ctx, base, object_iterator_next, objects)))
    {
        const uint32_t data = Data(ctx, Load32(objects + 20)), body = BodyOfObject(data);
        if (body == 0)
            continue;
        const bool isAwake = (Load32(data + kBits) & kIsAwake) != 0;
        const uint32_t list = isAwake ? awake : asleep;
        uint32_t& count = isAwake ? awakeCount : asleepCount;
        for (uint32_t part = 0; int32_t(part) < int32_t(Load32(body + kPartCount)); ++part)
            Store32(list + count++ * 4, Load32(Load32(body + kParts) + part * kPartBytes + 64));
        // Enough for one group
        if (int32_t(count) >= int32_t(kGroup))
        {
            Call(ctx, base, physics_world_add_bodies, Load32(kHavokWorld), list, count, isAwake ? 0u : 1u);
            count = 0;
        }
    }
    // What is left over
    if (int32_t(awakeCount) > 0)
        Call(ctx, base, physics_world_add_bodies, Load32(kHavokWorld), awake, awakeCount, 0u);
    if (int32_t(asleepCount) > 0)
        Call(ctx, base, physics_world_add_bodies, Load32(kHavokWorld), asleep, asleepCount, 1u);
    // Put groups of bodies to sleep that don't touch anything that moves. The world has two lists: +40 those that sleep, +52 those that are awake
    const uint32_t world = Load32(kHavokWorld);
    for (const uint32_t groups : {world + 52, world + 40})
        for (int32_t i = int32_t(Load32(groups + 4)) - 1; i >= 0; --i)
            Call(ctx, base, physics_group_try_to_sleep, Load32(kHavokWorld), Load32(Load32(groups) + uint32_t(i) * 4));
    // At the end the joints between bodies, for example of doors and swinging lamps
    BeginWalk();
    uint32_t hasMore = Call(ctx, base, object_iterator_next, objects);
    for (; True(hasMore); hasMore = Call(ctx, base, object_iterator_next, objects))
    {
        const uint32_t body = BodyOfObject(Data(ctx, Load32(objects + 20)));
        if (body == 0)
            continue;
        for (uint32_t joint = 0; int32_t(joint) < int32_t(Load32(body + kJointCount)); ++joint)
            if (Load8(kWorldHasEnds) == 0)
                Call(ctx, base, physics_world_add_joint, Load32(kHavokWorld), Load32(Load32(body + kJoints) + joint * kJointBytes + 8));
    }
    return hasMore;
})

// Locks two pieces of the state that several threads use, so that the physics can change them.
//   Out: r3 = what the second one leaves
// (name unconfirmed)
H3_REPLACE_INT(821BCEC0, physics_state_lock_two, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, state_hold_for_thread, 1u);
    return Call(ctx, base, state_hold_for_thread, 3u);
})

// Lets the two pieces go again, in the opposite order.
//   Out: r3 = what the last one leaves
// (name unconfirmed)
H3_REPLACE_INT(821BCEF0, physics_state_unlock_two, {
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, state_let_go_for_thread, 3u);
    return Call(ctx, base, state_let_go_for_thread, 1u);
})

// Gets a new piece of memory in which the state of the physics world is written for other threads.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821BE748, physics_state_write_begin, {
    constexpr uint32_t kGameStateSetHavokGamestate = 0x821BA860;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kSharedBlock, owner, name, secondName, bytes, tls::kPhysicsGameState, kGameStateSetHavokGamestate);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821BE7E8, physics_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, physics_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of the state of the physics world.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821BE800, physics_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kPhysicsGameState + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, buffer);
})

// Havok: deletes an object of the simplest kind.
//   In:  r3 the object
//        r4 bits: 1: give its memory back, too
H3_REPLACE_INT(821BE820, hkBaseObject__vf0, {
    constexpr uint32_t kPlace = 0x82014854;
    const uint32_t object = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // From now on it is only the simplest kind of object: that is what C++ does when it deletes one
    Store32(object, kPlace);
    if ((bits & 1) != 0)
    {
        const uint32_t store = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, store, 0u, object);
    }
    return object;
})

// Makes the table of open portals (openings between rooms) when the program starts: 64 bytes for each of 16 parts of a level.
//   Out: r3 = the table
H3_REPLACE_INT(821BE888, visibility_active_portals_initialize, {
    constexpr uint32_t kPlace2 = 0x82001360, kPlace = 0x8275DD48;
    GuestFrame frame(ctx, base, 16);
    const uint32_t table = Call(ctx, base, portals_state_write_begin, kPlace, kPlace2, 0u, 1024u);
    Store32(tls::kActivePortals + Load32(ctx.r13.u32), table);
    return table;
})

// Forgets the portals of the parts of the level that go away.
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821BE938, visibility_active_portals_dispose_from_old_structure_bsp, {
    return Call(ctx, base, objects_zone_entries_reset);
})

// Gets a new piece of memory in which the main thread writes which portals are open.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(821BEBA8, portals_state_write_begin, {
    constexpr uint32_t kGameStateSetVisibilityActivePortals = 0x821BE878;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kActivePortals, kGameStateSetVisibilityActivePortals);
})

// The same as the function before, without the text that says what for.
//   In:  r3 scope: gets which piece it is
//        r4 bytes: and r5: only handed on
//   Out: r3 = the address
// (name unconfirmed)
H3_REPLACE_INT(821BEC48, portals_state_write_begin_plain, {
    constexpr uint32_t kPlace = 0x820009C0;
    const uint32_t scope = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, portals_state_write_begin, scope, name, kPlace, bytes);
})

// Ends the writing of which portals are open.
//   In:  r3 scope: +4 which piece it is
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821BEC60, portals_state_write_end, {
    const uint32_t scope = ctx.r3.u32;
    const uint32_t buffer = Load32(scope + 4);
    Store32(tls::kActivePortals + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, buffer);
})

// Gives the short name of the console's language, such as "en".
//   Out: r3 = the text
// (name unconfirmed)
H3_REPLACE_INT(821BED70, language_get_own_short_name, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t language = Load32(kConsoleLanguage);
    uint32_t languageNow = language;
    // Not asked yet: ask the console, once
    if (language == kNone)
    {
        const uint32_t fromConsole = Call(ctx, base, XGetLanguage);
        const uint32_t languageNumber = Call(ctx, base, language_from_console, fromConsole);
        Store32(kConsoleLanguage, languageNumber);
        languageNow = languageNumber;
    }
    return Call(ctx, base, language_get_short_name, languageNow, 0u);
})

// Gives the name of a language.
//   In:  r3 language: 0 to 11
//   Out: r3 = the text; an empty one for others
H3_REPLACE_INT(821BEDB8, language_get_long_name, {
    const uint32_t language = ctx.r3.u32;
    constexpr uint32_t kLanguages[] = {
        0x8203C234,  // English (en-US)
        0x8203C23C,  // Japanese
        0x8203C244,  // German
        0x8203C24C,  // French
        0x8203C254,  // Spanish
        0x8203C25C,  // Spanish of Mexico
        0x8203C264,  // Italian
        0x8203C26C,  // Korean
        0x8203C274,  // Chinese, traditional letters
        0x8203C27C,  // Chinese, simplified letters
        0x8203C284,  // Portuguese
        0x8203C28C   // Polish
    };
    constexpr uint32_t kNoName = 0x820009C0;
    // (The numbers are the game's own, not those of the console)
    return language < std::size(kLanguages) ? kLanguages[language] : kNoName;
})

// Turns the console's number of a region into the game's own number.
//   In:  r3 region: the console's number, from 1
//   Out: r3 = the game's number, 0 to 34; 35 for others
// (name unconfirmed)
H3_REPLACE_INT(821BEED0, country_from_console, {
    const uint32_t region = ctx.r3.u32;
    const uint32_t index = region - 1;
    // The numbers of the console and of the game are the same up to here; all others count as the last one
    return index > 35 ? 35 : index;
})

// The same with a longer list. Some countries aren't known to the game, and count as number 100.
//   In:  r3 country: the console's number, from 1
//   Out: r3 = the game's number
// (name unconfirmed)
H3_REPLACE_INT(821BF0A8, country_from_console_long, {
    const uint32_t country = ctx.r3.u32;
    const uint32_t index = country - 1;
    // Two countries of the console are missing in the game's list, and so are all behind the last one
    if (index > 109 || index == 16 || index == 93)
        return 100;
    // Behind each missing one the numbers of the game are one lower
    if (index < 16)
        return index;
    return index < 93 ? index - 1 : index - 2;
})

// Tells whether a list of texts has one with a certain name.
//   In:  r3 list: the tag of the list
//        r4 the name, as a number
//   Out: r3 = 1 or 0
H3_REPLACE_INT(821BF810, texts_have_name, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32;
    constexpr uint32_t kStoreBytes = 68, kTextBytes = 8;
    GuestFrame frame(ctx, base, 48);
    if (list == kNone)
        return 0;
    // Which language does the console have? It is asked only once
    if (Load32(kConsoleLanguage) == kNone)
        Store32(kConsoleLanguage, Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage)));
    // Only the texts of one language are in memory. All of them are in a common store {.., +444 the texts {the name, +4 where it begins}, ..,
    // +452 how many, .., +508 0 = it isn't loaded}
    const uint32_t language = Load32(kConsoleLanguage);
    if (language != Load32(kLoadedLanguage))
        return 0;
    const uint32_t store = Load32(kGameGlobalsTag) + language * kStoreBytes;
    // Where this list begins in the store, and how many texts it has
    const uint32_t range = TagData(list) + 32 + language * 4, first = SignedShort(range), end = first + SignedShort(range + 2);
    if (Load32(store + 508) == 0)
        return 0;
    for (uint32_t i = first; int32_t(i) < int32_t(end); ++i)
        if (int32_t(i) >= 0 && int32_t(i) < int32_t(Load32(store + 452)) && Load32(Load32(store + 444) + i * kTextBytes) == name)
            return 1;
    return 0;
})

// Copies a text with a certain name out of a list of texts.
//   In:  r3 list: the tag of the list {.., +32 for each language {(2 bytes) the first text, (2 bytes) how many}}
//        r4 the name, as a number
//        r5 out: where to put it, 256 letters
//   Out: r3 = 1 if there is such a text
H3_REPLACE_INT(821BFB68, texts_copy_by_name, {
    const uint32_t list = ctx.r3.u32, name = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kLanguageBytes = 68, kMostLetters = 256;
    GuestFrame frame(ctx, base, 48);
    // Which language does the console have? It is asked only once
    uint32_t language = Load32(kConsoleLanguage);
    if (language == kNone)
    {
        language = Call(ctx, base, language_from_console, Call(ctx, base, XGetLanguage));
        Store32(kConsoleLanguage, language);
    }
    // Only the texts of one language are in memory. For each language the globals have a store of texts {.., +64 its texts}
    const uint32_t texts = Load32(kGameGlobalsTag) + 444 + language * kLanguageBytes;
    if (list == kNone || language != Load32(kLoadedLanguage) || Load32(texts + 64) == 0)
        return 0;
    const uint32_t range = TagData(list) + 32 + language * 4;
    const uint32_t text = Call(ctx, base, string_table_find, texts, name, SignedShort(range), SignedShort(range + 2));
    if (text == 0)
        return 0;
    // The store has one byte for most letters, the game wants two for each
    Call(ctx, base, utf8_string_to_wide, text, out, kMostLetters);
    return 1;
})

// Havok: reads more data into a buffer that begins 96 bytes behind the start of the object.
//   In:  r3 the reader: +24 what it reads from, +28 how much is there
//        r4 size: how much is wanted, together with the 96 bytes
//   Out: r3 = how much is there, or kNone
// (name unconfirmed)
H3_REPLACE_INT(821BFF30, memory_reader_fill_and_skip_header, {
    const uint32_t reader = ctx.r3.u32, size = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t source = Load32(reader + 24);
    const uint32_t wanted = size - 96;
    // Ask the source for that much
    const uint32_t read = CallMethod(ctx, base, source, 20, wanted);
    if (int32_t(read) < 0 || int32_t(read) > int32_t(wanted))
        return kNone;
    // The source is the reader's own one: then these bytes are used up at once
    if (Load32(reader + 24) == (reader + 96))
    {
        Store32(reader + 28, 0);
        return read + 96;
    }
    Store32(reader + 28, read);
    return 96;
})

// Havok: makes a shape that contains just one other shape, which then has one more user.
//   In:  r3 out: where to make it
//        r6 the shape
// (name unconfirmed)
H3_REPLACE_INT(821C00D8, shape_wrap_single, {
    constexpr uint32_t kListShapeFunctions = 0x820016D4, kHolderFunctions = 0x820150F8;
    const uint32_t out = ctx.r3.u32, shape = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    // A list with one entry; which functions belong to it, and which kind of shape it is (12)
    Store32(frame.Address(4), shape);
    Store16(out + 6, 1);
    Store32(out + 20, kHolderFunctions);
    Store32(frame.Address(0), kHolderFunctions);
    Store32(out + 12, 12);
    Store32(out, kListShapeFunctions);
    // One more user of the shape inside; without a size it isn't counted
    if (Load16(shape + 4) != 0)
        Store16(shape + 6, uint32_t(Load16(shape + 6)) + 1);
    Store32(out + 24, shape);
    Call(ctx, base, physics_holder_end, frame.Address(0));
    // Nothing else belongs to it; 128: its memory isn't counted either
    Store32(out + 8, 0);
    Store16(out + 6, 128);
    Store16(out + 4, 0);
    return out;
})

// Finds a shape in a tag for physics by its kind and number. Each kind has its own list.
//   In:  r3 model: the tag's data
//        r4 kind: 0 ball, 1 pill, 2 box, 3 triangle, 4 polyhedron, 5 several balls, 6 phantom, 14 list, 15 tree
//        r5 index: which of that kind
//   Out: r3 = the shape's address, or 0
H3_REPLACE_INT(821C0898, physics_model_get_shape, {
    const uint32_t model = ctx.r3.u32, kind = ctx.r4.u32, index = ctx.r5.u32;
    // Each kind has its own list in the tag: {how large an entry is, where the list's address stands, how far behind the entry's start the
    // shape begins}
    struct List { uint32_t entrySize, listAt, shapeAt; };
    static constexpr List kLists[] = {
        { 112, 116, 64 },  // 0 ball
        { 96, 140, 32 },   // 1 pill
        { 176, 152, 80 },  // 2 box
        { 128, 164, 32 },  // 3 triangle
        { 128, 176, 32 },  // 4 polyhedron
        { 192, 128, 32 },  // 5 several balls
        { 44, 400, 0 },    // 6 phantom: notices what enters it
        {}, {}, {}, {}, {}, {}, {},  // 7 to 13 aren't used
        { 80, 224, 0 },    // 14 a list of shapes
        { 32, 248, 0 },    // 15 a search tree over the triangles of a mesh
    };
    const uint32_t which = Signed16(kind);
    if (which >= std::size(kLists) || kLists[which].entrySize == 0)
        return 0;
    const List& list = kLists[which];
    return Load32(model + list.listAt) + Signed16(index) * list.entrySize + list.shapeAt;
})

// Finds out what kind of material a body of an object is made of, so that the right sound and dust come when it is hit.
//   In:  r3 model: the tag for the physics of the object
//        r4 body: the number of the body
//        r5 materialOut: gets a second number of the material
//   Out: r3 = the material's name
// (name unconfirmed)
H3_REPLACE_INT(821C0A08, physics_body_get_material_effects, {
    const uint32_t model = ctx.r3.u32, body = ctx.r4.u32, materialOut = ctx.r5.u32;
    constexpr uint32_t kBodyBytes = 176, kMaterialBytes = 12, kGlobalBytes = 368;
    // Kinds of shapes (+12). Some contain several others, some are only a wrapper that moves, turns or thickens another one
    constexpr uint32_t kSeveral = 2, kSeveralToo = 10, kList = 18, kOuter = 27, kWrapper = 25, kThick = 28, kMoved = 12, kTurned = 13;
    constexpr uint32_t kGetFirst = 8, kGetShape = 20;  // functions of a shape that contains others
    GuestFrame frame(ctx, base, 576);
    const auto Kind = [](uint32_t shape) { return Load32(shape + 12); };
    const uint32_t definition = TagData(model);
    uint32_t shape = Load32(Load32(definition + 92) + body * kBodyBytes + 88);
    if (Kind(shape) == kOuter)
        shape = Load32(shape + 20);
    // A shape made of several: take the first one of them
    if (const uint32_t kind = Kind(shape); kind == kSeveral || kind == kSeveralToo || kind == kList)
    {
        const uint32_t container = shape + 16;
        shape = CallMethod(ctx, base, container, kGetShape, CallMethod(ctx, base, container, kGetFirst), frame.Address(0));
    }
    // Open its wrappers
    if (Kind(shape) == kWrapper)
        shape = Load32(shape + 16);
    if (const uint32_t kind = Kind(shape); kind == kThick)
        shape = Load32(shape + 20);
    else if (kind == kMoved || kind == kTurned)
        shape = Load32(shape + 24);
    // The shape points at its material {.., +4 (2 bytes) its number in the tag, +6 (2 bytes) the second number}
    const uint32_t material = Load32(shape + 8), number = SignedShort(material + 4);
    uint32_t name = 0;
    if (number != kNone)
    {
        // The tag has two names for it. The second one is right if the game's globals know it
        const uint32_t names = Load32(definition + 104) + number * kMaterialBytes, second = Load32(names + 4);
        const uint32_t globals = Load32(kGameGlobalsTag), count = Load32(globals + 380);
        bool isKnown = false;
        for (uint32_t i = 0; int32_t(i) < int32_t(count) && !isKnown; ++i)
            isKnown = Load32(Load32(globals + 384) + i * kGlobalBytes) == second;
        name = isKnown ? second : Load32(names);
    }
    Store16(materialOut, Load16(material + 6));
    return name;
})

// Havok: calls a function for an object seen through its second base class, which begins 16 bytes later.
//   In:  r3 the object
//        r4 marks: +1: give the memory back
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821C1238, hkDefaultWorldMaintenanceMgr__vf26, {
    const uint32_t object = ctx.r3.u32, marks = ctx.r4.u32;
    return Call(ctx, base, hkListShape_delete, object - 16, marks);
})

// Gives 96, the size of something.
//   Out: r3 = always 96
// (name unconfirmed)
H3_REPLACE_INT(821C1240, return_96_821c1240, {
    return 96;
})

// Gives 64, the size of something.
//   Out: r3 = always 64
// (name unconfirmed)
H3_REPLACE_INT(821C1250, return_64_821c1250, {
    return 64;
})

// Havok: deletes a container of shapes.
//   In:  r3 the object
//        r4 bits: 1: give its memory back, too
H3_REPLACE_INT(821C1270, hkShapeContainer__vf0, {
    constexpr uint32_t kPlace = 0x820150C8;
    const uint32_t object = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // From now on it is only the simplest kind of container: that is what C++ does when it deletes one
    Store32(object, kPlace);
    if ((bits & 1) != 0)
    {
        const uint32_t store = Call(ctx, base, library_global_get);
        Call(ctx, base, RtlFreeHeap, store, 0u, object);
    }
    return object;
})

// Havok: takes a container down that has just one shape.
//   In:  r3 the object
//   Out: r3 = the object
H3_REPLACE_INT(821C12C8, hkSingleShapeContainer__vf0, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, physics_holder_end, object);
    return object;
})

// Goes through all shapes of a model for hits, and works out again what belongs to their surfaces, after a level is started again.
//   In:  r3 model: the tag: {.., +16 bits, .., +32 how many regions, +36 16 bytes for each {.., +4 how many variants (such as whole and
//          broken), +8 40 bytes for each {.., +8 the surfaces of the shapes, 100 bytes each, .., +16 how many shapes, +20 112 bytes for
//          each, .., +28 how many surfaces, ..}}}
//   Out: r3 = nothing of use
H3_REPLACE_INT(821C15C0, collision_model_reset_materials, {
    const uint32_t model = ctx.r3.u32;
    GuestFrame frame(ctx, base, 96);
    constexpr uint32_t kIsDone = 1, kRegionSize = 16, kVariantSize = 40, kShapeSize = 112, kSurfacesSize = 100;
    const uint32_t definition = TagData(model);
    // This model doesn't need it
    if ((Load32(definition + 16) & kIsDone) != 0)
        return model;
    // Every shape of every variant of every region
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 32)); ++i)
    {
        const uint32_t region = Load32(definition + 36) + i * kRegionSize;
        for (uint32_t k = 0; int32_t(k) < int32_t(Load32(region + 4)); ++k)
        {
            const uint32_t variant = Load32(region + 8) + k * kVariantSize;
            for (uint32_t shape = 0; int32_t(shape) < int32_t(Load32(variant + 16)); ++shape)
                if (int32_t(Load32(variant + 28)) > 0)
                    Call(ctx, base, physics_shape_make, Load32(variant + 20) + shape * kShapeSize, shape, variant + 28,
                        Load32(variant + 8) + shape * kSurfacesSize + 4);
        }
    }
    return ctx.r3.u32;
})

// Makes a list of all objects of certain kinds in one of the level's invisible boxes ("trigger volumes"), for the scripts.
//   In:  r3 volume: the number of the box
//        r4 kinds: one bit for each kind of object
//   Out: r3 = the list
// (name unconfirmed)
H3_REPLACE_INT(821C18A0, trigger_volume_get_objects, {
    const uint32_t volume = ctx.r3.u32, kinds = ctx.r4.u32;
    constexpr uint32_t kVolumeBytes = 68, kMostObjects = 128, kNowhere = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 656);
    // A new, empty list for the scripts; they clear it away by themselves
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list == kNone)
        return list;
    // A box can hang on an object: where is it now?
    const uint32_t scenario = Load32(kScenario), place = frame.Address(32);
    if (!True(Call(ctx, base, attachment_get_world_matrix, Load32(scenario + 612) + volume * kVolumeBytes, place)))
        return list;
    // Its middle, and in which part of the level that is. A box {.., +48 how large it is in the three directions, +60 a ball around all of it}
    const uint32_t box = Load32(scenario + 612) + volume * kVolumeBytes, room = frame.Address(0), middle = frame.Address(8);
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(middle + at, Single(Real(box + 48 + at) * Real(kHalf)));
    Call(ctx, base, matrix4x3_transform_point, place, middle, middle);
    Call(ctx, base, cluster_reference_from_point, room, middle);
    if (Load8(room) == kNowhere)
        return list;
    // First all objects in the ball, then look at each exactly
    const uint32_t found = frame.Address(96);
    ctx.f1.f64 = Real(box + 60);
    const int32_t count = int16_t(Call(ctx, base, objects_find_near, 0u, kinds, room, middle, 0u, found, kMostObjects));
    for (int32_t i = 0; i < count; ++i)
        if (const uint32_t object = Load32(found + uint32_t(i) * 4); True(Call(ctx, base, zone_contains_object, volume, object)))
            Call(ctx, base, object_list_link_new, list, object);
    return list;
})

// Waits for a signal, but not longer than a certain time.
//   In:  r3 the signal, or 0
//        r4 milliseconds: how long at most
//   Out: r3 = 1 if it came, if there is none, or if the thread that had it is gone; 0 when the time was over
// (name unconfirmed)
H3_REPLACE_INT(821C1D80, signal_wait, {
    const uint32_t signal = ctx.r3.u32, milliseconds = ctx.r4.u32;
    constexpr uint32_t kItCame = 0, kItsThreadIsGone = 128;
    GuestFrame frame(ctx, base, 16);
    if (signal == 0)
        return 1;
    const uint32_t answer = Call(ctx, base, wait_for_object, signal, milliseconds, 0u);
    return answer == kItCame || answer == kItsThreadIsGone ? 1 : 0;
})

// Lets go of all locks that this thread has, because the program crashed or the drawing must not hang.
//   In:  r3 first: given back
// (name unconfirmed)
H3_REPLACE_INT(821C20B8, locks_release_all, {
    const uint32_t first = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // The locks don't exist yet or any more
    if (Load8(kLocks) == 0)
        return first;
    // These eight are the ones that others would wait for
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 0u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 1u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 18u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 37u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 20u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 21u);
    Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 22u);
    return Call(ctx, base, lock_release_if_owned, TlsSlot(ctx, tls::kThreadIndex), 23u);
})

// Tries to get the lock number 29, for one second at most.
//   In:  r3 lock: gets the number, and at +4 whether it worked
//        r6 out: gets 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(821C2158, memory_lock_try_one_second, {
    const uint32_t lock = ctx.r3.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Not locked yet
    Store32(lock, 29);
    Store8(lock + 4, 0);
    const uint32_t startedAt = Call(ctx, base, system_milliseconds);
    Store8(out, 0);
    // Try again and again, and let other threads run in between
    while (true)
    {
        const uint32_t isLocked = Call(ctx, base, resource_holder_try_lock, Load32(lock));
        Store8(lock + 4, isLocked);
        if (True(isLocked))
        {
            // It worked
            Store8(out, 1);
            return lock;
        }
        Call(ctx, base, SwitchToThread);
        const uint32_t now = Call(ctx, base, system_milliseconds);
        if (now >= (startedAt + 1000))
            break;
    }
    return lock;
})

// Gives the name of Slayer in the menus (function 0 of its rules).
//   Out: r3 = 799, the number of the text "variant_slayer"
// (name unconfirmed)
H3_REPLACE_INT(821C24A0, slayer_rules_get_name, {
    return 799;
})

// Gives the description of Slayer in the menus (function 1 of its rules).
//   Out: r3 = 800, the number of the text "variant_slayer_description"
// (name unconfirmed)
H3_REPLACE_INT(821C24A8, slayer_rules_get_description, {
    return 800;
})

// Tells how many points win a round of Slayer and Juggernaut (function 7 of the rules; the other kinds of games give 0).
//   In:  r3 the rules
//   Out: r3 = the points
// (name unconfirmed)
H3_REPLACE_INT(821C24B0, slayer_rules_get_points_to_win, {
    const uint32_t rules = ctx.r3.u32;
    return SignedShort(rules + 432);
})

// Tells whether these rules are those of Slayer (kind 2), and gives them as such. Each kind of game has rules of its own behind the
// general ones, so a function that needs those asks here first.
//   In:  r3 the rules
//        r4 kind: the kind of the rules
//        r5 out: gets the rules, or 0 if they are of another kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C24C0, rules_as_slayer, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 2 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Gives the name of Oddball in the menus (function 0 of its rules).
//   Out: r3 = 801, the number of the text "variant_oddball"
// (name unconfirmed)
H3_REPLACE_INT(821C24E8, oddball_rules_get_name, {
    return 801;
})

// Gives the description of Oddball in the menus (function 1 of its rules).
//   Out: r3 = 802, the number of the text "variant_oddball_description"
// (name unconfirmed)
H3_REPLACE_INT(821C24F0, oddball_rules_get_description, {
    return 802;
})

// Tells whether these rules are those of Oddball (kind 3), and gives them as such. Each kind of game has rules of its own behind the
// general ones, so a function that needs those asks here first.
//   In:  r3 the rules
//        r4 kind: the kind of the rules
//        r5 out: gets the rules, or 0 if they are of another kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C24F8, rules_as_oddball, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 3 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Gives the name of King of the Hill in the menus (function 0 of its rules).
//   Out: r3 = 803, the number of the text "variant_king"
// (name unconfirmed)
H3_REPLACE_INT(821C2530, king_of_the_hill_rules_get_name, {
    return 803;
})

// Gives the description of King of the Hill in the menus (function 1 of its rules).
//   Out: r3 = 804, the number of the text "variant_king_description"
// (name unconfirmed)
H3_REPLACE_INT(821C2538, king_of_the_hill_rules_get_description, {
    return 804;
})

// Tells whether these rules are those of King of the Hill (kind 4), and gives them as such. Each kind of game has rules of its own behind the
// general ones, so a function that needs those asks here first.
//   In:  r3 the rules
//        r4 kind: the kind of the rules
//        r5 out: gets the rules, or 0 if they are of another kind
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821C2540, rules_as_king_of_the_hill, {
    const uint32_t rules = ctx.r3.u32, kind = ctx.r4.u32, out = ctx.r5.u32;
    const uint32_t same = kind != 4 ? 0 : rules;
    Store32(out, same);
    return (same != 0 ? 1u : 0u);
})

// Gives the name of Infection in the menus (function 0 of its rules).
//   Out: r3 = 811, the number of the text "variant_infection"
// (name unconfirmed)
H3_REPLACE_INT(821C2568, infection_rules_get_name, {
    return 811;
})

// Gives the description of Infection in the menus (function 1 of its rules).
//   Out: r3 = 812, the number of the text "variant_infection_description"
// (name unconfirmed)
H3_REPLACE_INT(821C2570, infection_rules_get_description, {
    return 812;
})
