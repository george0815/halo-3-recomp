// Functions for the game's machinery: tables after a game state was loaded, letters of fonts, loading of data, and physics.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82084D28, loading_update);
H3_GAME_FUNCTION(820855F0, waiting_jobs_cancel);
H3_GAME_FUNCTION(82088058, resource_changes_begin_view);
H3_GAME_FUNCTION(820CC4B8, physics_work_memory_release);
H3_GAME_FUNCTION(820FE330, havok_body_get_object);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82104E40, havok_body_get_index);
H3_GAME_FUNCTION(82141DF8, signal_release);
H3_GAME_FUNCTION(8219EC48, file_work_add);
H3_GAME_FUNCTION(821A81B8, render_frame_time_update);
H3_GAME_FUNCTION(821AFA68, buffer_place_take);
H3_GAME_FUNCTION(821B1B68, level_get_shared_files);
H3_GAME_FUNCTION(821BAEF8, physics_world_dispose);
H3_GAME_FUNCTION(821BE9D8, level_named_objects_activate);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821EC830, data_array_connect);
H3_GAME_FUNCTION(821F1960, sound_slot_marked_recently);
H3_GAME_FUNCTION(821F19F0, font_letter_find);
H3_GAME_FUNCTION(821F26A0, font_points_unpack);
H3_GAME_FUNCTION(821F3730, map_file_get_header);
H3_GAME_FUNCTION(8221C388, joined_table_get_by_handle);
H3_GAME_FUNCTION(8221C5D8, signal_take_all_places);
H3_GAME_FUNCTION(8221C690, signal_release_as_often_as_needed);
H3_GAME_FUNCTION(8221CB40, resource_loader_drop_wish_list);
H3_GAME_FUNCTION(8221CF58, stream_memory_make_room);
H3_GAME_FUNCTION(8221DB60, stream_memory_tidy);
H3_GAME_FUNCTION(8221DCE0, resource_wish_list_walk);
H3_GAME_FUNCTION(8221FFC8, bit_masks_merge_chosen);
H3_GAME_FUNCTION(82220028, bit_masks_merge_list);
H3_GAME_FUNCTION(82220088, bit_masks_merge);
H3_GAME_FUNCTION(82247FF0, contact_groups_begin_step);
H3_GAME_FUNCTION(82250438, turned_box_get_bounds);
H3_GAME_FUNCTION(82252758, touching_list_remove);
H3_GAME_FUNCTION(8225E550, memory_region_contains);
H3_GAME_FUNCTION(8225EF50, track_last_marked_key);
H3_GAME_FUNCTION(822AB380, stream_cache_load_all);
H3_GAME_FUNCTION(822AB6F8, stream_cache_load_each);
H3_GAME_FUNCTION(822AC568, cache_release_unused);
H3_GAME_FUNCTION(822AC770, block_store_compact);
H3_GAME_FUNCTION(822AC808, block_store_finish);
H3_GAME_FUNCTION(822ADF60, cache_control_tidy);
H3_GAME_FUNCTION(822AE030, cache_elements_mark_used);
H3_GAME_FUNCTION(822AE110, resources_need_all_ready);
H3_GAME_FUNCTION(82589D30, XPhysicalProtect);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_8260AD20);
PPC_EXTERN_FUNC(sub_826119C8);  // body_get_center_helper
PPC_EXTERN_FUNC(sub_826262D0);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using objects::ShiftBit;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
}

// Looks whether a text is one of a short list of texts that the game knows.
//   In:  r3 the text
//   Out: r3 = 1 if it is in the list
// (name unconfirmed)
H3_REPLACE_INT(821980F0, text_is_allowed_language, {
    const uint32_t text = ctx.r3.u32;
    constexpr uint32_t kList = 0x827C5D30, kEntrySize = 8, kCount = 1;  // the list {the text, ..}. There is only one text in it
    for (uint32_t i = 0; i < kCount; ++i)
        if (CompareTexts(text, Load32(kList + i * kEntrySize)) == 0)
            return 1;
    return 0;
})

// Begins a piece of background work of kind 4 with what the program has set for it.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8219A948, background_work_begin_kind_four, {
    return Call(ctx, base, XPhysicalProtect, Load32(kStateMemory), Load32(kStateMemorySize), 4u);
})

// Notes how long the last picture took.
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821A8240, render_frame_time_update_forward, {
    return Call(ctx, base, render_frame_time_update);
})

// Takes a place in a store; only hands everything on.
//   In:  r3 the store
//        r4 which: which place
//        r5 end: from which end of the memory
//        r6 size: how many bytes
//        r7 owner: who gets it
//   Out: r3 = the memory, or 0
// (name unconfirmed)
H3_REPLACE_INT(821AFA40, buffer_place_take_forward, {
    const uint32_t store = ctx.r3.u32, which = ctx.r4.u32, end = ctx.r5.u32, size = ctx.r6.u32, owner = ctx.r7.u32;
    return Call(ctx, base, buffer_place_take, store, which, end, size, owner);
})

// Tells whether the sounds of a kind that an object needs are loaded, so that they can be played now.
//   In:  r3 zones: the loaded parts of the level
//        r4 object: which object of a changed map
//   Out: r3 = 1 if they are there
// (name unconfirmed)
H3_REPLACE_INT(821B2838, sound_choice_is_loaded, {
    const uint32_t zones = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kSetSize = 172, kSharedParts = 0xFFFFFFFE, kOnlySometimes = 4 | 8;
    const auto SometimesIsNow = [&] { return Load8(zones + 570900) != 0; };
    if (Load32(zones + 68) == kNone)
        return 0;
    // What the object needs: {.., +2 bits, .., +4 (2 bytes) which group, +6 which member of it}. Without a group nothing has to be loaded
    const uint32_t needs = Call(ctx, base, joined_table_get_by_handle, zones + 0x2B0EC, object);
    if (Load16(needs + 4) == 0xFFFF)
        return 0;
    const uint32_t needsBits = Load8(needs + 2);
    if ((needsBits & 2) == 0 || ((needsBits & 4) != 0 && !SometimesIsNow()))
        return 0;
    bool isLoaded = false;
    // The sets of the level: {.., +16 how many members a group has, +18 how many the shared parts have, .., +9000 (byte) how many sets, .., +9004
    // the sets, 172 bytes each}
    const uint32_t sets = Call(ctx, base, map_file_get_header, zones + 80);
    if (sets == 0)
    {
        // The level has no sets: is the choice that is loaded the one of this group?
        const uint32_t group = SignedShort(needs + 4);
        const uint32_t choice = group == kSharedParts || group == 3 ? Load32(zones + 72) : Load32(zones + 176312 + group * 4);
        isLoaded = choice == Load32(zones + 68);
    }
    else if (const uint32_t loaded = Load32(zones + 76), which = loaded == kNone ? 0 : loaded; int32_t(which) >= 0 && which < Load8(sets + 9000))
    {
        // A set has a bit for each member: from word 1 on those of the group, from word 33 on those of the shared parts
        const auto IsInSet = [&](uint32_t countAt, uint32_t firstWord) {
            const uint32_t member = SignedShort(needs + 6);
            if (int32_t(member) < 0 || member >= Load16(sets + countAt))
                return false;
            return (Load32(sets + 9004 + which * kSetSize + (firstWord + (member >> 5)) * 4) & ShiftBit(member & 31)) != 0;
        };
        // (Without a loaded set the first one counts)
        const uint32_t groups = Load32(Call(ctx, base, level_get_shared_files, zones - 8)), group = SignedShort(needs + 4);
        isLoaded = (group < groups && IsInSet(16, 1)) || (group == kSharedParts && IsInSet(18, 33));
    }
    if (!isLoaded)
        return 0;
    // Some are only wanted under a condition
    return (Load8(needs + 2) & kOnlySometimes) == 0 || SometimesIsNow() ? 1 : 0;
})

// Goes on with loading. The object is seen through its second base class here, so its real start is 16 bytes earlier.
//   In:  r3 the object
//   Out: r3 = what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(821B2F40, loading_update_forward, {
    const uint32_t object = ctx.r3.u32;
    return Call(ctx, base, loading_update, object - 16);
})

// Puts together which pieces of data are needed when certain parts of the level are loaded: one bit for each piece. For that it joins
// the lists of all chosen parts.
//   In:  r3 zones: the loaded parts of the level
//        r4 first: which parts, a bit for each, for the first two lists
//        r5 choice: the same for the third list
//        r6 third: the same for the fourth list
//        r7 fourth: the same for the fifth list
//        r8 needed: where to put the bits, 2500 bytes
// (name unconfirmed)
H3_REPLACE_INT(821B4130, zones_collect_needed_data, {
    const uint32_t zones = ctx.r3.u32, first = ctx.r4.u32, choice = ctx.r5.u32, third = ctx.r6.u32, fourth = ctx.r7.u32, needed = ctx.r8.u32;
    GuestFrame frame(ctx, base, 80);
    // What the joining needs: {the lists' size, +4 .., +8 the tags, +12 the result, +16 ..}
    Store32(frame.Address(12), needed);
    const uint32_t setNumber = Load32(zones + 40);
    const uint32_t levelData = Load32(zones + 36);
    Store32(frame.Address(4), 0);
    const uint32_t level = Load32(kTagTable);
    Store8(frame.Address(16), Load8(zones + 570908));
    Store32(frame.Address(8), Load32(level + 8));
    const uint32_t zoneSet = Load32((Signed16(setNumber) << 3) + Load32(levelData + 12) + 4);
    Store32(frame.Address(0), Load32(zoneSet + 88));
    // Nothing is needed so far
    if (needed != 0)
        Call(ctx, base, memory_fill, needed, 0u, 2500u);
    // Join the lists of each kind of part
    Call(ctx, base, bit_masks_merge_chosen, frame.Address(0), zoneSet + 172, first);
    Call(ctx, base, bit_masks_merge_chosen, frame.Address(0), zoneSet + 184, first);
    Call(ctx, base, bit_masks_merge_chosen, frame.Address(0), zoneSet + 196, choice);
    Call(ctx, base, bit_masks_merge_chosen, frame.Address(0), zoneSet + 100, third);
    Call(ctx, base, bit_masks_merge_chosen, frame.Address(0), zoneSet + 208, fourth);
    const uint32_t masks = frame.Address(0);
    // And what is always needed
    Call(ctx, base, bit_masks_merge_list, masks, zoneSet + 112);
    return masks;
})

// Takes the whole physics of a level down: all objects lose their bodies, the world is deleted, and the memory goes back.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(821BAEF8, physics_world_dispose, {
    constexpr uint32_t kPhysicsNumber = 0x8274B950, kPhysicsHelper = 0x8274B968, kPhysicsMark = 0x82F02CE8;
    constexpr uint32_t kAllKinds = kNone, kPartBytes = 64;
    constexpr uint32_t kWalksThroughTable = 548;  // (byte) in this thread's list: 1 while such a walk may not be disturbed
    GuestFrame frame(ctx, base, 96);
    // Nothing may use the physics meanwhile
    const bool wasLocked = Load8(kPhysicsIsBusy) != 0;
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) + 1);
    Call(ctx, base, contact_groups_begin_step);
    if (!wasLocked)
        Store8(kPhysicsIsBusy, 1);
    // No object has a body any more
    const uint32_t objects = frame.Address(0);
    BeginObjectSearch(objects, kAllKinds);
    while (True(Call(ctx, base, object_iterator_next, objects)))
        Store32(Load32(objects) + 160, kNone);
    // The world and everything in it
    Store32(kPhysicsMemoryUsed, 0);
    Store32(kHavokWorld, 0);
    Store8(kPhysicsIsOn, 0);
    Store32(kPhysicsNumber, kNone);
    Store32(kStackedCount, 0);
    Call(ctx, base, sub_8260AD20);
    CallMethod(ctx, base, kPhysicsHelper, 16, 0u);
    Call(ctx, base, piece_store_reset, Load32(kPhysicsBodies));
    Store32(kPhysicsListenerSecond, 0);
    Store8(Load32(kPhysicsBodies) + 41, 0);
    Store32(kPhysicsListener, 0);
    Store8(kPhysicsBodiesAreReady, 0);
    // The stand-ins of characters lose theirs, too {.., +4 the body, ..}
    const uint32_t foundAt = frame.Address(0), standIns = frame.Address(4), thread = Load32(ctx.r13.u32);
    BeginTableSearch(standIns, TlsSlot(ctx, tls::kPhysicsProxies));
    Store8(thread + kWalksThroughTable, 1);
    while (true)
    {
        const uint32_t standIn = Call(ctx, base, data_iterator_next, standIns);
        Store32(foundAt, standIn);
        if (standIn == 0)
            break;
        if (Load32(standIn + 4) != 0)
            Store32(standIn + 4, 0);
    }
    // Give the memory of the physics back
    if (Load32(kPhysicsStoreThird) != 0)
        Call(ctx, base, physics_work_memory_release);
    CallMethod(ctx, base, Load32(kPhysicsStoreFirst), 0, 0u);
    Store32(kPhysicsStoreFirst, 0);
    const uint32_t last = CallMethod(ctx, base, Load32(kPhysicsStoreSecond), 0, 0u);
    Store32(kPhysicsStoreSecond, 0);
    Store32(kPhysicsMemoryKind, 0);
    Store8(kPhysicsMemory, 0);
    // The bodies of the level's parts, 16 at most
    SetToZero(kPhysicsWorld, kPartBytes);
    Store8(Load32(ctx.r13.u32) + kWalksThroughTable, 0);
    if (!wasLocked)
        Store8(kPhysicsIsBusy, 0);
    Store8(kPhysicsMustWait, 0);
    Store8(kPhysicsMark, 0);
    Store32(kPhysicsLockCount, Load32(kPhysicsLockCount) - 1);
    return last;
})

// Takes the physics down when something changes, except if bit 7 says that it can stay.
//   In:  r3 change: bits that say what changes
// (name unconfirmed)
H3_REPLACE_INT(821BB678, physics_world_dispose_unless_saving, {
    const uint32_t change = ctx.r3.u32;
    if ((change & 0x80) != 0)
        return change;
    return Call(ctx, base, physics_world_dispose);
})

// Puts another object at a place that all use, and lets the old one go. Such objects count how many use them; the last one deletes it.
//   In:  r3 object: the new object, or 0
// (name unconfirmed)
H3_REPLACE_INT(821BE6A8, shared_object_set, {
    constexpr uint32_t kPlace = 0x827CE568;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t old = Load32(kPlace);
    uint32_t answer = object;
    // One user less for the old one
    if (old != 0 && Load16(old + 4) != 0)
    {
        const uint32_t uses = Load16(old + 6);
        const uint32_t usesLeft = uses - 1;
        Store16(old + 6, usesLeft);
        if (int16_t(usesLeft) == 0)
        {
            // Objects inside the level's memory are never deleted
            const uint32_t isKept = Call(ctx, base, memory_region_contains, old);
            if (True(isKept))
            {
                Store16(old + 6, 1);
                // The new one takes the place
                Store32(kPlace, object);
                return isKept;
            }
            answer = CallMethod(ctx, base, old, 0, 1u);
        }
    }
    Store32(kPlace, object);
    return answer;
})

// Opens all portals (openings between rooms) of the parts of the level that were just loaded. Doors close theirs later.
//   In:  r3 parts: one bit for each new part
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(821BE8D0, visibility_active_portals_initialize_for_new_structure_bsp, {
    const uint32_t parts = ctx.r3.u32;
    constexpr uint32_t kParts = 16, kPartBytes = 64;  // one bit for each portal of a part: 1 = open
    GuestFrame frame(ctx, base, 48);
    for (uint32_t part = 0; part < kParts; ++part)
        if ((parts & ShiftBit(part)) != 0)
            Call(ctx, base, memory_fill, TlsSlot(ctx, tls::kActivePortals) + part * kPartBytes, kNone, kPartBytes);
    return Call(ctx, base, level_named_objects_activate);
})

// The physics library calls this when two bodies don't touch any more. The object is told, so that it takes the other one from its list.
//   In:  r3 listener: this listener
//        r4 first: the first body's place in the collision
//        r5 second: the other one's
H3_REPLACE_INT(821C0EF8, contact_removed_listener, {
    const uint32_t listener = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t firstOffset = Load8(first + 16);
    const uint32_t secondOffset = Load8(second + 16);
    // From the place in the collision back to the body itself
    const uint32_t firstBody = Signed8(firstOffset) + first;
    if (firstBody == 0)
        return listener;
    const uint32_t secondBody = Signed8(secondOffset) + second;
    if (secondBody == 0)
        return listener;
    // Bodies of the level belong to no object
    const uint32_t object = Call(ctx, base, havok_body_get_object, firstBody);
    if (object == kNone)
        return object;
    const uint32_t extra = Load32(listener + 8);
    const uint32_t index = Call(ctx, base, havok_body_get_index, firstBody);
    return Call(ctx, base, touching_list_remove, uint32_t(uint16_t(object)) * 144 + Load32(Load32(kPhysicsBodies) + 68), object, index, 0u,
        secondBody, extra);
})

// Unpacks the picture of a letter and checks that it has as many points as it should have.
//   In:  r6 letter: the packed letter: +2 its size, +4 width, +6 height, +12 the data
//        r7 out: where the points go, 16 bits each
//   Out: r3 = 1 if the number of points is right
H3_REPLACE_INT(821F1428, font_letter_unpack, {
    const uint32_t letter = ctx.r6.u32, out = ctx.r7.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t packed = letter + 12;
    // The number of points has to be width times height
    if (packed == 0)
        return 0;
    const uint32_t height = SignedShort(letter + 6);
    const uint32_t width = SignedShort(letter + 4);
    const uint32_t points = Call(ctx, base, font_points_unpack, uint32_t(Load16(letter + 2)), packed, 0u, out);
    if (points == (height * width))
        return 1;
    return 0;
})

// Tells whether the picture of a letter is still on its way from the disc.
//   In:  r3 cache: the store of letters
//        r4 the font
//        r5 letterCode: the letter
//        r6 now: 1 if it is needed at once
//        r7 letterTo
//        r8 whereTo
//        r9 pictureTo
//   Out: r3 = 1 if it isn't there yet
// (name unconfirmed)
H3_REPLACE_INT(821F14A0, font_letter_is_waiting, {
    const uint32_t cache = ctx.r3.u32, font = ctx.r4.u32, letterCode = ctx.r5.u32, now = ctx.r6.u32, letterTo = ctx.r7.u32, whereTo = ctx.r8.u32;
    const uint32_t pictureTo = ctx.r9.u32;
    GuestFrame frame(ctx, base, 16);
    // Bit 1 of the request: only look, load nothing. Answer 2: it is on its way
    const uint32_t state = Call(ctx, base, font_letter_find, cache, font, letterCode, (uint32_t(uint8_t(now)) != 0 ? 1u : 0u) | 2, letterTo,
        whereTo, pictureTo);
    return ((state - 2) == 0 ? 1u : 0u);
})

// Asks whether a slot was used a short time ago.
//   In:  r4 the slot
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821F16F0, slot_marked_recently_forward, {
    const uint32_t slot = ctx.r4.u32;
    return Call(ctx, base, sound_slot_marked_recently, slot);
})

// Unpacks the points of a letter. Each point has 4 bits for how solid it is and 12 bits for the color. The packed form is made of short
// commands: many empty or solid points in a row, one or two points with their own strength, or a whole new color.
//   In:  r3 size: how many packed bytes
//        r4 data: the packed bytes
//        r6 out: where to put the points, or 0 to only count them
//   Out: r3 = how many points there are
H3_REPLACE_INT(821F26A0, font_points_unpack, {
    const uint32_t size = ctx.r3.u32, data = ctx.r4.u32, out = ctx.r6.u32;
    // The two highest bits of a command tell its kind: many empty points in a row, many solid ones, one point and a short run, two points
    enum Kind : uint32_t { kEmptyRun = 0, kSolidRun = 1, kOneAndRun = 2, kTwo = 3 };
    constexpr uint32_t kSolid = 0xF000;  // the highest 4 bits of a point: how solid it is
    uint32_t count = 0, at = data, to = out, color = 0xFFF;
    // A strength of 3 bits becomes one of 4: the lowest bit is there twice, so that 7 becomes 15
    const auto Point = [&](uint32_t strength) { return ((strength & 1) | (strength & 7) << 1) << 12 | color; };
    const auto Put = [&](uint32_t point, uint32_t times) {
        count += times;
        for (; to != 0 && times != 0; --times, to += 2)
            Store16(to, point);
    };
    for (int32_t left = int32_t(size); left > 0;)
    {
        const uint32_t command = Load8(at), kind = command >> 6;
        uint32_t used = 1;
        if (kind == kTwo)
        {
            Put(Point(command >> 3), 1);
            Put(Point(Load8(at)), 1);
        }
        else if (kind == kOneAndRun)
        {
            // The lowest 3 bits: 1 to 3 are 4, 3 or 2 solid points, 4 to 7 are 5, 4, 3 or 2 empty ones, 0 is nothing more
            Put(Point(command >> 3), 1);
            if (const uint32_t run = Load8(at) & 7; run >= 4)
                Put(color, 9 - run);
            else if (run != 0)
                Put(kSolid | color, 5 - run);
        }
        else if (command == 0)
        {
            // A point with a new color, in the next two bytes. The points after it have this color too
            const uint32_t point = Load8(at + 1) << 8 | Load8(at + 2);
            Put(point, 1);
            color = point & 0xFFF;
            used = 3;
        }
        else
            Put(Point(kind == kSolidRun ? 7 : 0), command & 0x3F);
        at += used;
        left -= int32_t(used);
    }
    return count;
})

// Finds the range that a number is in, and gives what belongs to that range. There are five ranges.
//   In:  r3 wanted: the number
//   Out: r3 = the value of the range, or 0
// (name unconfirmed)
H3_REPLACE_INT(821F5AA0, level_copy_get_room, {
    const uint32_t wanted = ctx.r3.u32;
    constexpr uint32_t kRanges = 0x820392DC, kRangeSize = 12, kCount = 5;  // {from, to, the value}
    for (uint32_t i = 0; i < kCount; ++i)
    {
        const uint32_t range = kRanges + i * kRangeSize;
        if (int32_t(wanted) >= int32_t(Load32(range)) && int32_t(wanted) <= int32_t(Load32(range + 4)))
            return Load32(range + 8);
    }
    return 0;
})

// Begins to read the header of a map file for one of the files that are copied to the hard disk.
//   In:  r3 which: the file
//        r4 urgent
//        r5 work
//        r6 offset: where in the file
//        r7 doneAt
//   Out: r3 = the number of the work
// (name unconfirmed)
H3_REPLACE_INT(821F5BC0, map_copy_read_header, {
    constexpr uint32_t kFileWriteAllTask = 0x821EDC90;
    const uint32_t which = ctx.r3.u32, urgent = ctx.r4.u32, work = ctx.r5.u32, offset = ctx.r6.u32, doneAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 352);
    const uint32_t offsetInTable = which * 0x3010;
    const uint32_t header = offsetInTable + kLevelCopyHeads;
    // Begin with everything 0
    Call(ctx, base, memory_fill, header, 0u, 0x3000u);
    const uint32_t file = Load32(kLevelCopies + offsetInTable);
    // The order: file, how many bytes, where to and from where
    Store32(frame.Address(8), header);
    Store32(frame.Address(12), offset);
    Store32(frame.Address(0), file);
    Store32(frame.Address(4), 0x3000);
    return Call(ctx, base, file_work_add, work, frame.Address(0), urgent, kFileWriteAllTask, doneAt, 1u);
})

// Puts the address of a loaded table into game state slot 4.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(821FBEB0, table_connect_slot_4, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kLoopingSounds + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Releases a signal once for everybody who can wait for it.
//   In:  r3 signal: +4 the signal, +8 how many
// (name unconfirmed)
H3_REPLACE_INT(8221C690, signal_release_as_often_as_needed, {
    const uint32_t signal = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    if (int32_t(Load32(signal + 8)) <= 0)
        return signal;
    // Each release wakes one thread that waits
    for (uint32_t index = 0; int32_t(index) < int32_t(Load32(signal + 8)); ++index)
        Call(ctx, base, signal_release, Load32(signal + 4));
    return ctx.r3.u32;
})

// Tidies the memory for data that is loaded while the game runs: marks what is in use, throws the rest out, and pushes the blocks
// together.
//   In:  r3 the loader
//        r4 gently: 1: only if room is really needed
//   Out: r3 = what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8221DB60, stream_memory_tidy, {
    const uint32_t loader = ctx.r3.u32, gently = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t elements = loader + 108;
    Call(ctx, base, cache_elements_mark_used, elements);
    Call(ctx, base, cache_control_tidy, elements, loader + 208);
    // Throw out what nobody uses
    if (Load8(loader + 769) != 0 && (!True(gently) || Load8(loader + 776) != 0))
        Call(ctx, base, cache_release_unused, loader + 8);
    Call(ctx, base, block_store_compact, loader + 8);
    return Call(ctx, base, stream_memory_make_room, loader, gently);
})

// Stops everything that the loader of game data is doing, and makes its memory again in another size or arrangement.
//   In:  r3 the loader
//        r5 smaller: chooses which of the two arrangements
//        r6 listener: who is told about each entry that was read
// (name unconfirmed)
H3_REPLACE_INT(8221DBD8, stream_loader_restart, {
    const uint32_t loader = ctx.r3.u32, smaller = ctx.r5.u32, listener = ctx.r6.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t reader = Load32(loader + 304);
    const uint32_t isReady = CallMethod(ctx, base, reader, 0);
    uint32_t answer = isReady;
    // Is the disc ready?
    if (True(isReady))
    {
        const uint32_t blocks = loader + 8;
        const uint32_t memory = loader + 4;
        Call(ctx, base, block_store_finish, blocks, memory);
        // Keep everybody else out, and cancel what is waiting
        Call(ctx, base, signal_take_all_places, loader + 716);
        Store8(loader + 736, 1);
        Store8(loader + 772, 1);
        Call(ctx, base, resource_loader_drop_wish_list, loader);
        Call(ctx, base, waiting_jobs_cancel, loader, 1u);
        Call(ctx, base, stream_memory_tidy, loader, 0u);
        // Arrange the memory again
        uint32_t isDone = 0;
        if (True(smaller))
            isDone = Call(ctx, base, stream_cache_load_all, blocks, memory, 0u, smaller, listener);
        else
            isDone = Call(ctx, base, stream_cache_load_each, blocks, memory, 0u, smaller, listener);
        if (True(isDone))
        {
            Call(ctx, base, resources_need_all_ready, loader + 108, loader + 208);
            Call(ctx, base, resource_changes_begin_view, loader);
        }
        // Let the others in again
        const uint32_t wasReleased = Call(ctx, base, signal_release_as_often_as_needed, loader + 716);
        Store8(loader + 736, 0);
        Store8(loader + 772, 0);
        answer = wasReleased;
        if (True(isDone))
            return Call(ctx, base, resource_wish_list_walk, loader);
    }
    return answer;
})

// Joins some of the lists of bits in a table: what is in one of the chosen lists is in the result.
//   In:  r3 masks: the result
//        r4 table: +0 how many lists, +4 the lists, 120 bytes each
//        r5 choice: one bit for each list
H3_REPLACE_INT(8221FFC8, bit_masks_merge_chosen, {
    const uint32_t masks = ctx.r3.u32, table = ctx.r4.u32, choice = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kListSize = 120;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(table)); ++i)
        // Is this list one of the chosen ones? Then add its bits
        if ((ShiftBit(i) & choice) != 0)
            Call(ctx, base, bit_masks_merge, masks, Load32(table + 4) + i * kListSize);
    return masks;
})

// Puts the address of a loaded table into game state slot 260.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(82247FB0, table_connect_slot_260, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kImpacts + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of a loaded table into game state slot 492.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(82247FC8, table_connect_slot_492, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kImpactLists + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of the loaded table of script threads into its game state slot.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(8224B9C8, table_connect_script_threads, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kScriptThreads + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of a loaded table into game state slot 652.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(8224B9E0, table_connect_slot_652, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kTrackedScriptThreads + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of a loaded table into game state slot 708.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(8224B9F8, table_connect_slot_708, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kOtherScriptThreads + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of a loaded table into game state slot 456.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(8224BA10, table_connect_slot_456, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kHsGlobals + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Puts the address of a loaded table into game state slot 648.
//   In:  r3 the table
//   Out: r3 = the slot's address
H3_REPLACE_INT(8224BA28, table_connect_slot_648, {
    const uint32_t table = ctx.r3.u32;
    const uint32_t slot = tls::kSharedScriptGlobals + Load32(ctx.r13.u32);
    Call(ctx, base, data_array_connect, slot, table);
    return slot;
})

// Havok: asks whether a line hits a flat shape with up to eight corners. The corners are first put where the shape is.
//   In:  r3 the shape: +26 how many corners, +48 the corners
//        r4 transform: how it is turned and where it is
//        r6 out: where the answer goes
// (name unconfirmed)
H3_REPLACE_INT(8225EFA8, surface_shape_cast_ray, {
    const uint32_t shape = ctx.r3.u32, transform = ctx.r4.u32, out = ctx.r6.u32;
    GuestFrame frame(ctx, base, 192);
    constexpr uint32_t kCorners = 48, kCornerSize = 16;
    const auto Count = [&] { return Signed8(Load8(shape + 26)); };
    const uint32_t corners = frame.Address(0);
    // Put each corner where the shape is
    for (uint32_t i = 0; int32_t(i) < int32_t(Count()); ++i)
        Call(ctx, base, sub_826119C8, corners + i * kCornerSize, transform, shape + kCorners + i * kCornerSize);
    Call(ctx, base, sub_826262D0, corners, Count(), kCornerSize, out);
    return corners;
})

// Havok: tells how many usable parts a shape of the level has.
//   In:  r3 the shape; +52 its data
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(8225F698, shape_get_child_count, {
    const uint32_t shape = ctx.r3.u32;
    return Call(ctx, base, track_last_marked_key, Load32(shape + 52));
})

// Havok: gives the number of the first part of a shape.
//   In:  r3 the shape
//   Out: r3 = 0, or kNone if it has no parts
H3_REPLACE_INT(8225F6A0, shape_get_first_key, {
    const uint32_t shape = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t count = CallMethod(ctx, base, shape, 4);
    if (int32_t(count) > 0)
        return 0;
    return kNone;
})

// Havok: gives the number of the part after another one.
//   In:  r3 the shape
//        r4 key: the part before, or kNone
//   Out: r3 = the next one, or kNone at the end
H3_REPLACE_INT(8225F6E0, shape_get_next_key, {
    const uint32_t shape = ctx.r3.u32, key = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The keys are simply the numbers of the parts
    if (key == kNone)
        return kNone;
    const uint32_t count = CallMethod(ctx, base, shape, 4);
    if (key < (count - 1))
        return key + 1;
    return kNone;
})

// Havok: works out the upright box around a turned box.
//   In:  r3 the shape: +32 its middle, +48 how far it reaches
//        r4 transform: how it is turned and where it is
//        r6 out: where to put the lowest and the highest corner
//   Out: r3 = as argument 2
H3_REPLACE_INT(8225FEB0, box_shape_get_bounds, {
    const uint32_t shape = ctx.r3.u32, transform = ctx.r4.u32, out = ctx.r6.u32;
    Call(ctx, base, turned_box_get_bounds, transform, shape + 48, shape + 32, 0u, out);
    return transform;
})

// Havok: adds a thing to a list of up to 16 that are touched now, or takes it from there. Before something is added, a filter is asked.
//   In:  r3 the list: +8 the things, +72 how many
//        r4 the thing
//        r5 remove: 1 to take it from the list
// (name unconfirmed)
H3_REPLACE_INT(822608A0, collision_list_change, {
    const uint32_t list = ctx.r3.u32, thing = ctx.r4.u32;
    const bool remove = (ctx.r5.u32 & 0xFF) != 0;
    constexpr uint32_t kThings = 8, kCount = 72, kIsWanted = 16;  // (the last one is a function of the list)
    GuestFrame frame(ctx, base, 32);
    const auto Place = [&](int32_t i) { return list + kThings + uint32_t(i) * 4; };
    if (!remove)
    {
        // Is it wanted at all? Then it goes to the end
        const uint32_t answer = CallIndirect(ctx, base, Load32(Load32(list) + kIsWanted), frame.Address(0), list, thing);
        if (Load8(answer) != 0)
        {
            const uint32_t count = Load32(list + kCount);
            Store32(Place(int32_t(count)), thing);
            Store32(list + kCount, count + 1);
        }
        return answer;
    }
    for (int32_t i = 0; i < int32_t(Load32(list + kCount)); ++i)
    {
        if (Load32(Place(i)) != thing)
            continue;
        const uint32_t left = Load32(list + kCount) - 1;
        Store32(list + kCount, left);
        // Close the gap that it leaves. (A bug of the original: only the next one moves forward. With more behind it, that one is in the
        // list twice now, and the last one is lost)
        if (i < int32_t(left))
            Store32(Place(i), Load32(Place(i + 1)));
        break;
    }
    return list;
})
