// Loaded resources and who still needs them, the ways a character can move, tests of places against the level's surfaces, and
// smaller parts of animations, sounds and games with a ball.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_news.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"

#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__RtlInitializeCriticalSectionAndSpinCount);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820864A8, resource_piece_get_memory);
H3_GAME_FUNCTION(82086A60, async_result_get);
H3_GAME_FUNCTION(820878A0, resource_piece_get_address);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC230, marker_volume_contains_point);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BA938, bsp2d_find_leaf);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820E01E0, animation_frame_in_other);
H3_GAME_FUNCTION(820E2418, animation_blend_get_base_weight);
H3_GAME_FUNCTION(820E6368, short_to_real_scaled);
H3_GAME_FUNCTION(820E8850, animation_table_find);
H3_GAME_FUNCTION(82111810, multiplayer_object_iterator_next);
H3_GAME_FUNCTION(82120570, object_list_get_next);
H3_GAME_FUNCTION(821BBA50, object_restart_body);
H3_GAME_FUNCTION(82207148, game_engine_get_points_to_win);
H3_GAME_FUNCTION(82208C38, player_add_points);
H3_GAME_FUNCTION(8220A158, game_engine_put_object_at_place);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82250230, engine_get_points_of_player);
H3_GAME_FUNCTION(82260548, named_lock_add_to_list);
H3_GAME_FUNCTION(82287878, resource_forget_interop_parts);
H3_GAME_FUNCTION(822ACD30, pooled_entry_release);
H3_GAME_FUNCTION(822AE970, effect_list_update_bits);
H3_GAME_FUNCTION(822AEB40, pooled_reference_drop);
H3_GAME_FUNCTION(822AED90, sound_stream_may_start);
H3_GAME_FUNCTION(822B1998, record_reset_with_default);
H3_GAME_FUNCTION(822B29A8, sphere_test_surface_tree);
H3_GAME_FUNCTION(822B2A88, sphere_test_surface);
H3_GAME_FUNCTION(822B35A0, collision_surface_contains);
H3_GAME_FUNCTION(822DF868, movement_take_push_from_body);
H3_GAME_FUNCTION(822E8C10, engine_choose_ball_place);
H3_GAME_FUNCTION(822F49E0, character_apply_push);
H3_GAME_FUNCTION(822FB608, animation_frames_update);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FE548, node_mask_and);
H3_GAME_FUNCTION(822FFB18, data_make_check_sums_of_ends);
H3_GAME_FUNCTION(8231AE90, object_attach_to_marker);
H3_GAME_FUNCTION(823A97C0, engine_state_note_change);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_8260C448);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace match_news = h3::native::game::match_news;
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
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kUp = 0x8203AAE4;  // the direction (0, 0, 1)

    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    bool IsSame(uint32_t a, uint32_t b, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }
    // The address of one of an object's own functions: its first word is the address of their list
    uint32_t Method(uint32_t object, uint32_t which) { return Load32(Load32(object) + which * 4); }

    // One bit for each entry, 32 in a word
    void SetBit(uint32_t bits, uint32_t index, bool isOn)
    {
        const uint32_t at = bits + (index >> 5) * 4, bit = 1u << (index & 31);
        Store32(at, isOn ? Load32(at) | bit : Load32(at) & ~bit);
    }

    // A cache of resources: {.., +8 the table of its entries, .., +52 bits: which ones wait to be given up, .., +68 the pool that holds
    // the memory, +72 who is told about changes, +76 the store that knows where each one lies, +80 more lists of bits, .., +93 a number}.
    // An entry has 8 bytes {.., +2 bits, +3 how far it is, +4 its place in the pool}
    constexpr uint32_t kIsReady = 2, kIsWanted = 4, kIsNearlyReady = 8, kIsMade = 0x10, kIsHeld = 0x20;  // bits of +2
    // How far an entry is
    constexpr uint32_t kHasPlace = 1, kIsEmpty = 2, kIsLoaded = 3, kIsInUse = 4;

    // The number that the store knows an entry by: its index, and its check number turned around
    uint32_t StoreKey(uint32_t handle)
    {
        return 0x80000000 | ((~(handle >> 16) & 0x7FFF) << 16) | (handle >> 1 & 0x7FFF);
    }
    // Is it the second half of a pair?
    uint32_t IsSecond(uint32_t handle) { return handle >> 31; }
    uint32_t CacheEntry(uint32_t cache, uint32_t handle) { return Load32(Load32(cache + 8) + 68) + (handle & 0xFFFF) * 8; }

    // Describes one entry for other functions: {its handle, +4 the store's number, +8 is it a second half?, +9, +12 the lists of bits,
    // +16 the entry, +20 the store}
    void Describe(uint32_t to, uint32_t cache, uint32_t handle, uint32_t entry)
    {
        Store32(to, handle);
        Store32(to + 4, StoreKey(handle));
        Store8(to + 8, IsSecond(handle));
        Store8(to + 9, Load8(cache + 93));
        Store32(to + 12, cache + 80);
        Store32(to + 16, entry);
        Store32(to + 20, Load32(cache + 76));
    }
    // Takes an entry a step back. If it was in use, the list of those in use must know
    void StepBack(uint32_t cache, uint32_t handle, uint32_t entry, uint32_t to)
    {
        const uint32_t before = Load8(entry + 3);
        Store8(entry + 3, to);
        if (before == kIsInUse)
            SetBit(Load32(Load32(cache + 80) + 20), handle & 0xFFFF, false);
    }

    // Marks an animation channel as empty {+0 and +4 which one, +8 and +10 more numbers of it, +12, +14, +15, +16 is it new?, +17 is it
    // on?}
    void ClearChannel(uint32_t channel)
    {
        Store8(channel + 15, 0xFF);
        Store8(channel + 16, 0);
        Store8(channel + 17, 1);
        Store32(channel, kNone);
        Store32(channel + 4, kNone);
        Store16(channel + 8, 0xFFFF);
        Store16(channel + 10, 0xFFFF);
        Store16(channel + 12, 0);
        Store8(channel + 14, 0);
    }
}

// Is a stored entry still what it was? The console signs its files, and compares the sums of what is there now with the ones that were
// noted. An entry that was never filled is fine, too.
//   In:  r3 {the entry's handle, +4 its record {.., +6 a mark, +8 how many use it, .., +12 where the content lies}, +8 the store}
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(822AD0E0, store_entry_is_unharmed, {
    constexpr uint32_t kGetSize = 1, kGetSums = 2, kSumBytes = 20;
    const uint32_t check = ctx.r3.u32;
    GuestFrame frame(ctx, base, 176);
    // Two sums of 20 bytes each lie at +24 and +44
    const uint32_t content = frame.Address(0), noted = frame.Address(16), now = frame.Address(80);
    const uint32_t store = Load32(check + 8);
    const bool hasSums = True(CallIndirect(ctx, base, Method(store, kGetSums), store, Load32(check), noted));

    Copy(content, Load32(check + 4) + 12, 8);
    const uint32_t sameStore = Load32(check + 8);
    const uint32_t size = CallIndirect(ctx, base, Method(sameStore, kGetSize), sameStore, Load32(check));
    if (hasSums)
        return True(Call(ctx, base, data_make_check_sums_of_ends, Load32(content), size, 1u, now))
            && IsSame(noted + 24, now + 24, kSumBytes) && IsSame(noted + 44, now + 44, kSumBytes) ? 1 : 0;
    // Nothing is noted. That is right only for one that nobody has touched
    const uint32_t record = Load32(check + 4);
    return Load16(record + 6) == 0 && Short(record + 8) <= 0 ? 1 : 0;
})

// Looks at every entry of a cache of resources: asks which ones are ready and wanted now, lets the others go, and updates the lists of
// bits that the rest of the game reads.
//   In:  r3 the cache
//        r4 judge: the object that answers {its functions 1 to 3: is it ready? is it wanted? is it nearly ready?}
//        r5 lists: points to the lists {.., +16 when each was used last (8 bytes each), +20 bits: in use, .., +28 bits: may begin}
//        r6 changedOut: where to put 1 if something is ready now that wasn't before
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822ADB48, resource_cache_update, {
    constexpr uint32_t kGetPlace = 5;
    const uint32_t cache = ctx.r3.u32, judge = ctx.r4.u32, lists = ctx.r5.u32, changedOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 192);
    const uint32_t found = frame.Address(0), search = frame.Address(4), description = frame.Address(16);
    BeginTableSearch(search, Load32(cache + 8));
    bool isNew = false;
    const auto Next = [&] {
        // Go through all entries of the table that are in use
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(found, entry);
        return entry != 0;
    };
    while (Next())
    {
        const uint32_t handle = Load32(search + 4), index = handle & 0xFFFF, key = StoreKey(handle), entry = CacheEntry(cache, handle);
        const uint32_t store = Load32(cache + 76);
        Describe(description, cache, handle, entry);

        // Forget what was known, and ask again
        const uint32_t before = Load8(entry + 2);
        Store8(entry + 2, before & ~(kIsReady | kIsWanted | kIsNearlyReady));
        // The judge says it by the place where the resource lies in its file
        const uint32_t place = CallIndirect(ctx, base, Method(store, kGetPlace), store, key);
        const bool isReady = True(CallIndirect(ctx, base, Method(judge, 1), judge, place, key));
        const bool isWanted = True(CallIndirect(ctx, base, Method(judge, 2), judge, place, key));
        const bool isNearly = True(CallIndirect(ctx, base, Method(judge, 3), judge, place, key));
        const auto Mark = [&](uint32_t bit, bool isOn) { Store8(entry + 2, isOn ? Load8(entry + 2) | bit : Load8(entry + 2) & ~bit); };
        Mark(kIsReady, isReady);
        Mark(kIsWanted, isWanted);
        Mark(kIsNearlyReady, (Load8(entry + 2) & kIsHeld) != 0 && isNearly);
        const uint32_t now = Load8(entry + 2);
        if ((now & kIsHeld) != 0 && (before & (kIsReady | kIsNearlyReady)) == 0 && (isReady || isNearly))
            isNew = true;

        // The first half of a pair that is only nearly ready isn't in use yet
        const auto NotInUse = [&] {
            SetBit(Load32(Load32(lists) + 20), index, false);
            Store64(Load32(Load32(lists) + 16) + index * 8, ~uint64_t(0));
        };
        if (IsSecond(handle) == 0 && (now & kIsReady) == 0 && (now & kIsNearlyReady) != 0)
        {
            NotInUse();
            Call(ctx, base, effect_list_update_bits, cache, handle);
        }
        else if ((now & (kIsReady | kIsWanted)) == 0)
        {
            // Nobody needs it: let it go
            NotInUse();
            const uint32_t waiting = Load32(cache + 52);
            if (Bit(Load32(waiting + (index >> 5) * 4), index & 31))
                SetBit(waiting, index, false);
            Call(ctx, base, pooled_reference_drop, cache, handle);
        }
        else
            Call(ctx, base, effect_list_update_bits, cache, handle);
        const bool mayBegin = True(Call(ctx, base, sound_stream_may_start, description));
        SetBit(Load32(Load32(lists) + 28), index, mayBegin);
    }
    Store8(changedOut, isNew ? 1 : 0);
    return 0;
})

// A loaded resource is no longer in use. Whoever listens is told where it was.
//   In:  r3 the cache
//        r4 handle: the entry
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AE1F8, resource_cache_end_use, {
    constexpr uint32_t kTell = 1, kGetSize = 4, kGetPlace = 5;
    const uint32_t cache = ctx.r3.u32, handle = ctx.r4.u32;
    const uint32_t entry = CacheEntry(cache, handle), store = Load32(cache + 76), key = StoreKey(handle);
    GuestFrame frame(ctx, base, 96);
    const uint32_t description = frame.Address(0);
    Describe(description, cache, handle, entry);
    // Then there is nothing to do
    if (Load8(entry + 3) != kIsInUse)
        return ctx.r3.u32;
    // What the game made itself never came from a file, so nobody listens for it
    const uint32_t content = Call(ctx, base, resource_piece_get_address, description);
    if ((Load8(entry + 2) & kIsMade) == 0)
    {
        const uint32_t size = CallIndirect(ctx, base, Method(store, kGetSize), store, key);
        const uint32_t place = CallIndirect(ctx, base, Method(store, kGetPlace), store, key);
        const uint32_t listener = Load32(cache + 72);
        CallIndirect(ctx, base, Method(listener, kTell), listener, place, size, content);
    }
    StepBack(cache, handle, entry, kIsLoaded);
    return ctx.r3.u32;
})

// Takes a loaded resource out of the memory: addresses inside others that point to it are set to 0, and its place in the pool is given
// back.
//   In:  r3 the cache
//        r4 handle: the entry, or -1
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822AE338, resource_cache_unload, {
    constexpr uint32_t kGetContent = 0, kGetAddresses = 6, kGetFixes = 7, kGetMoreFixes = 8;
    const uint32_t cache = ctx.r3.u32, handle = ctx.r4.u32;
    if (handle == kNone)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 208);
    const uint32_t place = frame.Address(0), description = frame.Address(16), content = frame.Address(48), whole = frame.Address(80);
    const uint32_t entry = CacheEntry(cache, handle), store = Load32(cache + 76), key = StoreKey(handle), isSecond = IsSecond(handle);
    Describe(description, cache, handle, entry);
    if (Load8(entry + 3) != kIsLoaded)
        return ctx.r3.u32;

    if ((Load8(entry + 2) & kIsMade) == 0)
    {
        // Undo what was done to its content when it was loaded. `whole` describes that: 8 bytes for each part
        const auto Ask = [&](uint32_t which, uint32_t to) { CallIndirect(ctx, base, Method(store, which), to, store, key, isSecond); };
        Ask(kGetContent, whole);
        Call(ctx, base, resource_piece_get_memory, whole + 8, description);
        Call(ctx, base, async_result_get, whole + 16, description);
        Ask(kGetFixes, whole + 24);
        CallIndirect(ctx, base, Method(store, kGetMoreFixes), whole + 32, store, key);
        Call(ctx, base, resource_forget_interop_parts, whole);

        // The places in it that hold an address: {how many, +4 where they are listed, 8 bytes each}
        const uint32_t addresses = content + 16;
        Ask(kGetContent, content);
        Call(ctx, base, resource_piece_get_memory, content + 8, description);
        CallIndirect(ctx, base, Method(store, kGetAddresses), addresses, store, key);
        // Set them to 0, so that nothing points to something that is gone
        if (Load32(content + 4) != 0)
        {
            Copy(place, content, 8);
            const int32_t count = int32_t(Load32(addresses));
            const uint32_t list = Load32(addresses + 4), begin = Load32(place);
            for (int32_t i = 0; i < count; ++i)
                Store32(begin + Load32(list + uint32_t(i) * 8), 0);
        }
    }
    StepBack(cache, handle, entry, kIsEmpty);

    // Give its memory back; for a second half, the first half's, too
    const uint32_t entries = Load32(Load32(cache + 8) + 68), own = entries + (handle & 0xFFFF) * 8;
    if ((Load8(own + 2) & kIsHeld) != 0)
    {
        const uint32_t pool = Load32(cache + 68);
        if (isSecond != 0)
            Call(ctx, base, pooled_entry_release, pool, Load32(entries + ((key * 2 + 1) & 0xFFFF) * 8 + 4));
        Call(ctx, base, pooled_entry_release, Load32(cache + 68), Load32(own + 4));
    }
    StepBack(cache, handle, entry, kHasPlace);
    return ctx.r3.u32;
})

// If a room of the level is among the ones in a list, looks for a room next to it that isn't.
//   In:  r3 the room {which part of the level, +1 which room there}, two bytes
//   Out: r3 that room, or the same one if it isn't in the list or all its neighbors are
// (name unconfirmed)
H3_REPLACE_INT(822B0F98, room_find_neighbor_outside, {
    constexpr uint32_t kZoneSetBytes = 36, kListBytes = 44, kPartListBytes = 84, kPartBytes = 108, kRoomBytes = 220, kPortalBytes = 40;
    const uint32_t room = ctx.r1.u32 + 22;  // the caller leaves room for this
    Store16(room, ctx.r3.u32);
    const uint32_t which = Load8(room + 1), scenario = Load32(kScenario);
    const int32_t part = Byte(room);

    // The list for this part of the level. Only the loaded parts have one, so count those before it
    const uint32_t zoneSet = Load32(scenario + 88) + Load32(kZoneSet) * kZoneSetBytes;
    const uint32_t before = std::popcount(Load32(zoneSet + 12) & (ShiftBit(uint32_t(part)) - 1));
    const uint32_t lists = Load32(scenario + 64) + Load32(zoneSet + 4) * kListBytes;
    const uint32_t inList = Load32(Load32(lists + 24) + before * kPartListBytes + 64);
    const auto IsInList = [&](int32_t index) { return Bit(Load32(inList + uint32_t(index >> 5) * 4), uint32_t(index) & 31); };
    if (!IsInList(int32_t(which)))
        return ctx.r3.u32;

    // Look through the openings of this room {.., +2 the rooms on both sides}
    const uint32_t partData = TagData(Load32(Load32(scenario + 24) + uint32_t(part) * kPartBytes + 12));
    const uint32_t roomData = Load32(partData + 184) + which * kRoomBytes, portals = Load32(partData + 112), own = Load32(roomData + 64);
    const int32_t count = int32_t(Load32(roomData + 60));
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t portal = portals + uint32_t(Short(own + uint32_t(i) * 2)) * kPortalBytes;
        const uint32_t other = Load16(portal + (Short(portal + 2) == int32_t(which) ? 0 : 2));
        if (!IsInList(int16_t(other)))
        {
            Store8(room + 1, other);
            return Load16(room);
        }
    }
    return ctx.r3.u32;
})

// Changes the way in which a character moves: on the ground, through the air, dead, led by its animation, or in a leap with the sword. Ends the
// old way and prepares the numbers of the new one.
//   In:  r3 movement: {.., +2 the way (byte), +4 the character, +8 numbers whose meaning depends on the way}
//        r4: the new way, 1 to 6 (byte)
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B1610, character_movement_set_way, {
    constexpr uint32_t kOnGround = 1, kFlies = 2, kIsDead = 3, kIsLed = 4, kIsLedAtWall = 5, kLunges = 6;
    const uint32_t movement = ctx.r3.u32, way = ctx.r4.u32 & 0xFF, numbers = movement + 8;
    const uint32_t before = Load8(movement + 2);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t place = frame.Address(0);
    // Bit 4 of a leap: it had another body than usual
    const bool hadOtherBody = before == kLunges && Bit(Load32(numbers), 4);
    const auto Clear = [&](uint32_t vector) { Copy(vector, kZeroVector, 12); };

    // End the old one
    switch (before)
    {
    case kIsLed:
    case kIsLedAtWall:
        Call(ctx, base, movement_take_push_from_body, numbers, Load32(movement + 4));
        break;
    case kLunges:
        Call(ctx, base, character_apply_push, numbers, Load32(movement + 4));
        break;
    }
    Store8(movement + 2, way);

    // Begin the new one
    switch (way)
    {
    case kOnGround:
        // {its own speed, +12 what it stands on, .., +100 the direction up of the ground}
        Store32(numbers + 12, kNone);
        Clear(numbers);
        Store8(numbers + 98, 0);
        Copy(numbers + 100, kUp, 12);
        Store8(numbers + 99, 0);
        Call(ctx, base, record_reset_with_default, numbers, 1u);
        break;
    case kFlies:
        Store32(numbers, 0);
        Clear(numbers + 4);
        break;
    case kIsDead:
        // {the direction up of what it lies on, .., +20 and +32 how it moves, .., +44 to +52 what it lies on, ..}
        Copy(numbers, kUp, 12);
        Clear(numbers + 32);
        for (uint32_t i = 12; i <= 18; ++i)
            Store8(numbers + i, 0);
        Clear(numbers + 20);
        Store32(numbers + 48, kNone);
        Store32(numbers + 52, kNone);
        Clear(numbers + 56);
        Store32(numbers + 44, kNone);
        ctx.r3.u64 = numbers + 20;
        break;
    case kIsLed:
    case kIsLedAtWall:
        // It begins where the character is
        Call(ctx, base, object_get_origin, Load32(movement + 4), place);
        Copy(numbers, place, 12);
        Clear(numbers + 12);
        Clear(numbers + 24);
        Store8(numbers + 41, 0);
        Store8(numbers + 40, way == kIsLedAtWall ? 1 : 0);
        Store16(numbers + 36, 0xFFFF);
        Store16(numbers + 38, 0xFFFF);
        ctx.r3.u64 = kZeroVector;
        break;
    case kLunges:
        StoreFloat(numbers + 4, Real(kZero));
        Store32(numbers, 0);
        Store32(numbers + 8, kNone);
        Store32(numbers + 12, kNone);
        Clear(numbers + 16);
        Clear(numbers + 28);
        Store32(numbers + 108, 0);
        break;
    }

    // Some ways need another body for the physics, so it is made again
    const uint32_t now = Load8(movement + 2);
    const auto HasOwnBody = [](uint32_t w) { return w == kIsDead || w == kIsLed || w == kIsLedAtWall; };
    if (before != now && (hadOtherBody || HasOwnBody(before) || HasOwnBody(now)))
        Call(ctx, base, object_restart_body, Load32(movement + 4), 0u);
    return ctx.r3.u32;
})

// Finds the surfaces that a ball touches: the level's surfaces that lie in one plane are sorted in a tree, where each line splits them
// into two halves. Follows one half with a loop, and calls itself for the other.
//   In:  r3 test: {.., +4 the level's shape {.., +52 the lines}, .., +20 the ball's radius, .., +548 its middle in that plane}
//        r4 node: where in the tree, with bit 15 set if it is a surface
//        r5 more: handed on to sphere_test_surface
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822B29A8, sphere_test_surface_tree, {
    constexpr uint32_t kIsSurface = 0x8000;
    const uint32_t test = ctx.r3.u32, more = ctx.r5.u32;
    uint32_t node = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    while ((node & kIsSurface) == 0)
    {
        // A line: {its direction x, y, how far away, +12 what is on each side}
        const uint32_t line = Load32(Load32(test + 4) + 52) + (node & 0x7FFF) * 16;
        const double x = Real(test + 548), y = Real(test + 552), radius = Real(test + 20);
        const double away = Single(Single(Real(line + 4) * y + Single(Real(line) * x)) - Real(line + 8));
        const bool touchesFirst = !(away > radius), touchesSecond = !(away < -radius);
        if (touchesFirst)
            Call(ctx, base, sphere_test_surface_tree, test, uint32_t(Short(line + 12)), more);
        // Is something of the other half within its radius?
        if (!touchesSecond)
            return ctx.r3.u32;
        node = uint32_t(Short(line + 14));
    }
    return Call(ctx, base, sphere_test_surface, test, node & 0x7FFF, more);
})

// Finds the surface of the level where a line goes through a plane.
//   In:  r3 the level's shape {.., +16 planes, .., +28 lists of planes {.., +2 how many, +4 the first}, .., +40 {a plane with bit 15 for
//        its back side, +2 its tree of surfaces}, .., +64 surfaces, 12 bytes each}; f1 how far along the line; r4 bits: surfaces that can
//        break and still stand, or 0; r5 and r6 are passed on; r7 where the line begins; r8 its direction; r9 which list; r10 which plane;
//        10th: 1 if the surface needn't be there exactly
//   Out: r3 the surface, or -1
// (name unconfirmed)
H3_REPLACE_INT(822B3340, collision_find_surface_on_plane, {
    // For a plane that faces mostly along x, y or z: which two coordinates count, for its front and its back side
    constexpr uint32_t kAxisPairs = 0x8203AB30, kIsBack = 0x8000;
    const uint32_t shape = ctx.r3.u32, standing = ctx.r4.u32, more = ctx.r5.u32, evenMore = ctx.r6.u32, from = ctx.r7.u32;
    const uint32_t direction = ctx.r8.u32, list = Load32(shape + 28) + ctx.r9.u32 * 8;
    const int32_t wanted = ctx.r10.s32;
    const bool mustAsk = Load8(ctx.r1.u32 + 95) != 0;  // is there one more thing that the surface must pass?
    const double along = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t flat = frame.Address(0), point = frame.Address(8);
    const uint32_t first = Load32(list + 4), end = first + Load16(list + 2), references = Load32(shape + 40);
    for (uint32_t i = first; i < end; ++i)
    {
        const uint32_t reference = references + i * 4;
        const uint32_t which = Load16(reference);
        if (int32_t(which & 0x7FFF) != wanted)
            continue;
        // Along which axis does the plane face most?
        const uint32_t plane = Load32(shape + 16) + uint32_t(wanted) * 16;
        const double x = std::fabs(Real(plane)), y = std::fabs(Real(plane + 4)), z = std::fabs(Real(plane + 8));
        const uint32_t axis = !(z < y) && !(z < x) ? 2 : !(y < x) ? 1 : 0;
        const bool facesForward = Real(plane + axis * 4) > Real(kZero), isBack = (which & kIsBack) != 0;

        // The point on the line, and its two coordinates in the plane
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(point + k, Single(Real(direction + k) * along + Real(from + k)));
        const uint32_t side = isBack != facesForward ? 1 : 0, pair = kAxisPairs + (axis * 2 + side) * 6;
        StoreFloat(flat, Real(point + uint32_t(Short(pair)) * 4));
        StoreFloat(flat + 4, Real(point + uint32_t(Short(pair + 2)) * 4));
        const uint32_t surface = Call(ctx, base, bsp2d_find_leaf, shape + 48, flat, uint32_t(Short(reference + 2)));

        // A broken pane isn't there any more
        const auto Stands = [&] {
            if (standing == 0)
                return true;
            const int32_t pane = Short(Load32(shape + 64) + surface * 12 + 4);
            return pane == -1 || Bit(Load32(standing + uint32_t(pane >> 5) * 4), uint32_t(pane) & 31);
        };
        if (!Stands())
            continue;
        if (!mustAsk)
            return surface;
        if (True(Call(ctx, base, collision_surface_contains, shape, more, evenMore, surface, axis, side, flat)))
            return surface;
    }
    return kNone;
})

// Finds the entry for an object in a list of lights that follow objects, or makes one.
//   In:  r3 list: {.., +132 how many, +136 the entries, 708 bytes each: {the object, .., +540 a strength, +544 numbers}}
//        r4 the object
//        r5 mayAdd: 1 to make an entry if there is none
//   Out: r3 = which one, or -1
// (name unconfirmed)
H3_REPLACE_INT(822B8EE0, object_light_find_or_add, {
    constexpr uint32_t kEntryBytes = 708, kMost = 64, kHasLight = 0x01000000;
    const uint32_t list = ctx.r3.u32, object = ctx.r4.u32, mayAdd = ctx.r5.u32, countAt = list + 132;
    const auto Entry = [&](int32_t which) { return list + 136 + uint32_t(which) * kEntryBytes; };
    const auto Find = [&](uint32_t what) {
        for (int32_t i = 0; i < int32_t(Load32(countAt)); ++i)
            if (Load32(Entry(i)) == what)
                return i;
        return int32_t(-1);
    };
    // Is there one already?
    if (const int32_t found = Find(object); found != -1)
        return uint32_t(found);
    if (!True(mayAdd))
        return kNone;

    // Behind the last one; when the list is full, where one has ended
    int32_t added = int32_t(Load32(countAt));
    if (added < int32_t(kMost))
        Store32(countAt, uint32_t(added) + 1);
    else
        added = Find(kNone);
    if (added == -1)
        return kNone;
    // The object has to know that a light belongs to it
    const uint32_t entry = Entry(added), bits = Data(ctx, object) + 4;
    Store32(bits, Load32(bits) | kHasLight);
    Store32(entry, object);
    StoreFloat(entry + 540, Real(kOne));
    for (uint32_t i = 544; i < 652; i += 4)  // three lists of nine numbers
        Store32(entry + i, 0);
    return uint32_t(added);
})

// Are the objects of a list inside a volume of the level?
//   In:  r3 the volume; r4 the list's handle; r5 1: are all of them? 0: is one of them?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(822BA2C8, volume_contains_objects_of_list, {
    const uint32_t volume = ctx.r3.u32, list = ctx.r4.u32, all = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t nextAt = frame.Address(0);
    if (list == kNone)
        return all;
    Store32(nextAt, Load32(TlsElement(ctx, tls::kObjectLists, list, 12) + 8));
    uint32_t object = Call(ctx, base, object_list_get_next, list, nextAt), next = object != kNone ? Load32(nextAt) : kNone;
    while (object != kNone)
    {
        const bool isInside = True(Call(ctx, base, marker_volume_contains_point, uint32_t(int32_t(int16_t(volume))),
            Data(ctx, object) + 32));
        if (isInside != True(all))
            return isInside ? 1 : 0;  // one is enough to know
        // The list goes on in a table of links {.., +4 the object, +8 the next link}
        object = kNone;
        if (next == kNone)
            continue;
        const uint32_t links = TlsSlot(ctx, tls::kObjectListEntries), link = Load32(links + 68) + (next & 0xFFFF) * Load32(links + 36);
        object = Load32(link + 4);
        next = Load32(link + 8);
    }
    return all;
})

// Prepares a store for many small pieces of memory: they are sorted into 16 classes by size, and each piece is taken from the class that
// is just large enough.
//   In:  r3 the store
//   Out: r3 the store
// (name unconfirmed)
H3_REPLACE_INT(822E0168, small_memory_store_initialize, {
    constexpr uint32_t kFunctions = 0x82001990;
    constexpr uint32_t kBlocks = 3328, kFree = 2620, kClassSize = 2688, kClassOfSmall = 2756, kClassOfLarge = 3272;
    constexpr uint32_t kLock = 0x384D50, kCounts = 0x384D80;
    constexpr uint32_t kSpin = 4000;  // how often to try again before it waits for the lock
    // The largest piece of each class
    constexpr int32_t kLargestOf[] = {8, 16, 32, 48, 64, 96, 128, 160, 192, 256, 320, 512, 1024, 2048, 4096, 8192};
    const auto ClassOf = [&](int32_t size) {
        for (uint32_t i = 0; i < 16; ++i)
            if (size <= kLargestOf[i])
                return i + 1;
        return kNone;
    };
    const uint32_t store = ctx.r3.u32, lock = store + kLock, counts = store + kCounts;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, sub_8260C448, store);
    Store32(store, kFunctions);
    for (uint32_t i = 0; i < 17; ++i)
        Store32(store + kBlocks + i * 4, 0);

    // A lock for each of two uses, and numbers about how much is taken
    Call(ctx, base, named_lock_add_to_list, lock, kSpin);
    Call(ctx, base, __imp__RtlInitializeCriticalSectionAndSpinCount, lock + 12, kSpin);
    Store64(lock + 40, ~uint64_t(0));
    Store32(store + 2608, 0);
    Store32(store + 2612, 0);
    Store32(counts, 0);
    Store32(store + 2616, 0);
    Store32(counts + 4, 0);
    for (uint32_t i = 0; i < 8; ++i)
        Store64(counts + 8 + i * 8, 0);
    Store32(counts + 72, 0);
    Call(ctx, base, memory_fill, counts + 76, 0u, 68u);
    for (uint32_t i = 0; i < 17; ++i)
        Store32(store + kFree + (16 - i) * 4, 0);

    // Which class for each size: up to 512 one entry for every byte, above that one for every 1024 bytes. The last size that is noted for
    // a class is its largest
    for (int32_t size = 0; size <= 512; ++size)
    {
        const uint32_t which = ClassOf(size);
        Store8(store + kClassOfSmall + uint32_t(size), which);
        Store32(store + kClassSize + which * 4, uint32_t(size));
    }
    for (int32_t size = 1024; size < 9216; size += 1024)
    {
        const uint32_t which = ClassOf(size);
        Store32(store + kClassOfLarge + (uint32_t(size) / 1024 - 1) * 4, which);
        Store32(store + kClassSize + which * 4, uint32_t(size));
    }
    for (uint32_t i = 3304; i <= 3316; i += 4)
        Store32(store + i, 0);
    Store32(store + 3320, 8192);
    Store32(store + 3324, 64);
    return store;
})

// Oddball: gives the player with the ball the points for carrying it, and announces when only 50, 25 or 10 are left to win.
//   In:  r3 the player
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822E8A28, oddball_add_carrying_points, {
    constexpr uint32_t kPlayerBytes = 880;
    const uint32_t player = ctx.r3.u32;
    const int32_t points = Short(Load32(kOddballRules) + 438);
    GuestFrame frame(ctx, base, 80);
    const uint32_t event = frame.Address(0);
    if (points == 0 || player == kNone)
        return player;
    // Add the points, and look whether that has changed the result
    const uint32_t before = Call(ctx, base, engine_get_points_of_player, player);
    Call(ctx, base, player_add_points, player, uint32_t(points));
    const uint32_t now = Call(ctx, base, engine_get_points_of_player, player);
    if (before == now)
        return now;

    // Is it one of the numbers to announce? Not if the whole game is hardly longer than that
    const int32_t toWin = int32_t(Call(ctx, base, game_engine_get_points_to_win)), left = int32_t(uint32_t(toWin) - now);
    uint32_t which = kNone;
    if (toWin > 10 && left == 10)
        which = match_news::oddball::k10PointsToWin;
    if (toWin > 25 && left == 25)
        which = match_news::oddball::k25PointsToWin;
    if (toWin > 50 && left == 50)
        which = match_news::oddball::k50PointsToWin;
    if (which == kNone)
        return uint32_t(toWin);
    // Tell it to everybody
    return match_news::Send(ctx, base, event,
        { .kind = match_news::kOddball, .which = which, .player = player, .team = Load32(TlsElement(ctx, kPlayers, player, kPlayerBytes) + 312) });
})

// Chooses where a ball comes back: one of the places that the map has for it, by chance among the ones that come first in their order, and
// not where another ball lies or came from.
//   In:  r4 where to put the place; r5 where to put the ball's tag; r6 where to put the place's object, or 0
//   Out: r3 = 1 if there is one
// (name unconfirmed)
H3_REPLACE_INT(822E8C10, engine_choose_ball_place, {
    constexpr uint32_t kTypes = 1088, kSearchBits = 128;        // which types of objects can be such a place
    constexpr uint32_t kIsBallPlace = 14, kWeaponKind = 0x77656170;  // "weap"
    constexpr uint32_t kHomes = 57760;           // slot; where each ball came from, 12 bytes each
    constexpr uint32_t kStillThere = 0x82033BC0, kTooClose = 0x82058714;  // squares: 0.25 and 0.01
    constexpr uint32_t kMost = 8;
    const uint32_t placeOut = ctx.r4.u32, tagOut = ctx.r5.u32, objectOut = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 208);
    const uint32_t place = frame.Address(0), ballPlace = frame.Address(16), search = frame.Address(32), choices = frame.Address(64);
    BeginObjectSearch(search, kTypes);
    Store32(search + 12, kSearchBits);
    const auto SquareAway = [](uint32_t a, uint32_t b) {
        const double x = Single(Real(a) - Real(b)), y = Single(Real(a + 4) - Real(b + 4)), z = Single(Real(a + 8) - Real(b + 8));
        return Single(x * x + Single(z * z + Single(y * y)));
    };
    // Does a ball that nobody has still lie at its home, and is that here?
    const auto IsTaken = [&] {
        for (uint32_t i = 0; i < 5; ++i)
        {
            const uint32_t ball = Call(ctx, base, engine_record_find, i);
            if (ball == 0 || Load32(ball) == kNone || Load32(ball + 8) != kNone)
                continue;
            const uint32_t home = TlsSlot(ctx, tls::kGameEngineGlobals) + kHomes + i * 12;
            Call(ctx, base, object_get_origin, Load32(ball), ballPlace);
            if (SquareAway(home, ballPlace) < Real(kStillThere) && SquareAway(home, place) < Real(kTooClose))
                return true;
        }
        return false;
    };
    int32_t count = 0, firstOrder = 0x7FFFFFFF;
    while (True(Call(ctx, base, multiplayer_object_iterator_next, search)))
    {
        const uint32_t object = Load32(search + 20), data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
        if (data == 0 || Short(data + 340) == -1)
            continue;
        // What it is for in games against others {.., +2 which kind, .., +12 its order}
        const uint32_t use = data + uint32_t(Short(data + 340));
        if (use == 0 || Load8(use + 2) != kIsBallPlace)
            continue;
        const int32_t order = Byte(use + 12);
        if (order > firstOrder)
            continue;
        Call(ctx, base, object_get_origin, object, place);
        if (IsTaken())
            continue;
        if (order < firstOrder)
        {
            // Better than all until now: begin again
            count = 0;
            firstOrder = order;
        }
        else if (uint32_t(count) >= kMost)
            break;
        Store32(choices + uint32_t(count) * 4, object);
        ++count;
    }
    if (count <= 0)
        return 0;

    const uint32_t which = NextRandomBelow(TlsSlot(ctx, kRandomSeed), count);
    const uint32_t chosen = Load32(choices + uint32_t(int32_t(int16_t(which))) * 4);
    // What appears there must be a weapon (the ball is one)
    const uint32_t made = Load32(TagData(Load32(Data(ctx, chosen))) + 240);
    if (Load32(made + 60) == kNone || Load32(made + 48) != kWeaponKind)
        return 0;
    Call(ctx, base, object_get_origin, chosen, placeOut);
    Store32(tagOut, Load32(made + 60));
    if (objectOut != 0)
        Store32(objectOut, chosen);
    return 1;
})

// Brings a ball back to one of its places.
//   In:  r3 which ball
//   Out: r3 = 1 if that worked
// (name unconfirmed)
H3_REPLACE_INT(822E90A0, engine_ball_return, {
    constexpr uint32_t kTimers = 57820, kHomes = 57760;  // slot; what the game knows about each ball
    constexpr uint32_t kHowPut = 0x00040004, kHasMoved = 2048, kBallsChanged = 384;
    const uint32_t which = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t placeObject = frame.Address(0), tag = frame.Address(4), place = frame.Address(8);
    const uint32_t ball = Call(ctx, base, engine_record_find, uint32_t(int32_t(int16_t(which))));
    if (ball == 0 || Load32(ball) == kNone || !True(Call(ctx, base, engine_choose_ball_place, which, place, tag, placeObject)))
        return 0;
    // Put it there, and tell the other consoles
    Call(ctx, base, game_engine_put_object_at_place, Load32(ball), place);
    Call(ctx, base, object_attach_to_marker, Load32(placeObject), kHowPut, Load32(ball), kHowPut);
    Call(ctx, base, object_changed, Load32(ball), kHasMoved);
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
    Store16(engine + kTimers + which * 2, 0);
    Copy(engine + kHomes + which * 12, place, 12);
    Call(ctx, base, engine_state_note_change, kBallsChanged);
    return 1;
})

// Works out four numbers of the curve by which a sound's loudness comes back after it was turned down. The formula solves four equations at
// once; each step is rounded as in the original, so the steps can't be put together.
//   In:  r3 the sound's state; f1, f2, f3 three numbers that shape the curve
//   Out: +1176 to +1188 the four numbers
// (name unconfirmed)
H3_REPLACE_INT(822F9D08, sound_loudness_make_curve, {
    const uint32_t state = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double a = ctx.f1.f64, b = ctx.f2.f64, c = ctx.f3.f64;
    // The rounded steps: x * y, x * y + z, x * y - z and z - x * y
    const auto Times = [](double x, double y) { return Single(x * y); };
    const auto Plus = [](double x, double y, double z) { return Single(x * y + z); };
    const auto Minus = [](double x, double y, double z) { return Single(x * y - z); };
    const auto From = [](double z, double x, double y) { return Single(-(x * y - z)); };
    const auto Sum = [](double x, double y) { return Single(x + y); };
    const auto Without = [](double x, double y) { return Single(x - y); };

    const double ab = Times(a, b), ac = Times(a, c), bc = Times(b, c), aa = Times(a, a), cc = Times(c, c);
    const double aaa = Times(aa, a), aab = Times(aa, b), acc = Times(ac, c), bcc = Times(bc, c), abc = Times(ab, c);
    const double aaab = Times(aaa, b), accTimes8 = Times(acc, 8), acTimes8 = Times(ac, 8), ccTimes6 = Times(cc, 6);
    const double b2 = Times(b, 2), b8 = Times(b, 8), c2 = Times(c, 2);

    // What all four are divided by
    const double part1 = Times(Plus(Sum(c2, 11), c, 2), a);
    double part2 = Minus(Times(Without(b8, 8), c), c, Times(abc, 9));
    part2 = From(Plus(ac, 9, part2), c, 8);
    part2 = From(Plus(bc, 8, part2), ab, 9);
    const double part3 = Without(Minus(aaa, a, Plus(aaa, 3, acTimes8)), accTimes8);
    const double whole = Sum(Plus(part1, a, From(part3, Times(aaa, c), 3)), ccTimes6);
    const double scale = Single(1 / whole);

    // The first two
    const double slope = Plus(b, 3, From(Plus(bc, 3, Without(Minus(a, 4, Times(c, 3)), 3)), ab, 4));
    double second = Without(Plus(bc, 2, Minus(bcc, 2, Times(cc, 2))), c2);
    second = Without(Sum(Plus(aa, 3, From(second, aab, 3)), b2), 2);
    const double secondScaled = Times(second, scale);
    StoreFloat(state + 1180, secondScaled);
    StoreFloat(state + 1176, Times(Times(slope, scale), -0.5));

    // The third
    const double third = Sum(Without(Plus(a, 9, part2), 8), b8);
    StoreFloat(state + 1184, Times(Times(Times(third, scale), a), -0.5));

    // The fourth
    const double inner = From(Plus(Times(Sum(b2, aab), a), a, Minus(Times(aa, c), 9, accTimes8)), aaab, 3);
    const double outer = Times(Times(Times(Sum(c2, 2), a), a), b);
    const double fourth = From(Plus(outer, c, inner), Times(aaab, c), 3);
    StoreFloat(state + 1188, Times(Sum(Without(fourth, acTimes8), ccTimes6), scale));
    return ctx.r3.u32;
})

// Moves an animation and the two others that are mixed into it, each as much as it counts.
//   In:  r3 animation: {.., +8 which, .., +24 which picture of it, .., +32 two others (4 bytes each), +40 how much each counts (2 bytes each)}
//        f1 strength: how much all of them count
//        r4, r6, r7, r8 and r10: handed on to animation_frames_update
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FB1A8, animation_with_blends_update, {
    constexpr uint32_t kNothingLeft = 8192;  // the main one has all of the weight
    const uint32_t animation = ctx.r3.u32;
    const uint32_t a = ctx.r4.u32, b = ctx.r6.u32, c = ctx.r7.u32, d = ctx.r8.u32, e = ctx.r10.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 160);
    const uint32_t mainWeight = frame.Address(16);
    if (!AnimationIsPlaying(animation))
        return ctx.r3.u32;
    const auto Update = [&](uint32_t which, double at, double weight) {
        Store32(frame.Address(12), e);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = at;
        ctx.f2.f64 = weight;
        ctx.r6.u64 = a;
        ctx.r8.u64 = b;
        ctx.r9.u64 = c;
        ctx.r10.u64 = d;
        Call(ctx, base, animation_frames_update, animation, which);
    };
    // First the main one
    Update(Load32(animation + 8), Real(animation + 24), strength);
    Call(ctx, base, animation_blend_get_base_weight, mainWeight, animation);
    if (Load16(mainWeight) == kNothingLeft)
        return ctx.r3.u32;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t blend = animation + 32 + i * 4, weightAt = animation + 40 + i * 2;
        // Not there, or it doesn't count
        if (Load16(blend + 2) >= 0x8000 || Short(weightAt) <= 0)
            continue;
        // They have different lengths, but must be equally far in their steps
        const uint32_t tag = TagData(Load32(animation));
        const uint32_t other = Call(ctx, base, animation_graph_get_animation, tag, Load32(blend));
        uint32_t own = 0;
        if (Load16(animation + 10) < 0x8000)
            own = Call(ctx, base, animation_graph_get_animation, TagData(Load32(animation)), Load32(animation + 8));
        ctx.f1.f64 = Real(animation + 24);
        Call(ctx, base, animation_frame_in_other, own, other);
        const double at = ctx.f1.f64;
        Call(ctx, base, short_to_real_scaled, weightAt);
        const double weight = Single(ctx.f1.f64 * strength);
        Update(Load32(blend), at, weight);
    }
    return ctx.r3.u32;
})

// How do the legs of a creature move in one of its animations: does the animation move the creature, or the other way around?
//   In:  r3 the creature's animations {.., +72 all of them, 28 bytes each, .., +92 a sorted table of kinds}; r4 which animation; r5 its
//        kind
//   Out: r3 = 2 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FC658, animation_get_leg_mode, {
    constexpr uint32_t kAnyKind = 200, kMovesIt = 1;
    const uint32_t graph = ctx.r3.u32, animation = ctx.r4.u32, kind = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // An exception for this kind, or else for any kind: {.., +28 how many, +32 {which animation, +2 the answer}}
    const auto Find = [&]() -> int32_t {
        for (const uint32_t wanted : {kind, kAnyKind})
            if (const uint32_t entry = Call(ctx, base, animation_table_find, graph + 92, wanted, 40u); entry != 0)
                for (int32_t i = 0; i < int32_t(Load32(entry + 28)); ++i)
                    if (const uint32_t exception = Load32(entry + 32) + uint32_t(i) * 4; Short(exception) == int32_t(animation))
                        return Short(exception + 2);
        // No: what the animation itself says
        return Short(Load32(graph + 72) + animation * 28 + 24);
    };
    return Find() == int32_t(kMovesIt) ? 2 : 0;
})

// Prepares the part of an object's memory that holds its animations: marks all channels in it as empty.
//   In:  r3 is passed on; r4 the object's data; r5 what is where {.., +4 how many bytes, +8 a function to call at the end, .., +20 five
//        lists: where each begins in the data, and how many entries it has}
// (name unconfirmed)
H3_REPLACE_INT(822FD128, mixing_board_initialize, {
    const uint32_t board = ctx.r3.u32, data = ctx.r4.u32, plan = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (int32_t(Load32(plan + 4)) <= 0)
        return ctx.r3.u32;
    // Does something for each entry of one of the lists
    const auto ForAll = [&](uint32_t list, uint32_t bytes, auto prepare) {
        const int32_t count = int32_t(Load32(list + 4));
        const uint32_t begin = count > 0 ? Load32(list) + data : 0;
        for (int32_t i = 0; i < count && begin != 0; ++i)
            prepare(begin + uint32_t(i) * bytes);
        return begin;
    };
    const double zero = Real(kZero), one = Real(kOne);
    // How strong each group of channels is, and where that goes
    ForAll(plan + 20, 12, [&](uint32_t weight) {
        for (uint32_t i = 0; i < 8; i += 2)
            Store16(weight + i, 0);
        Store8(weight + 9, 0);
        Store8(weight + 8, 0);
        Store8(weight + 10, 0);
        Store8(weight + 11, 0xFF);
    });
    // Animations with others mixed in
    ForAll(plan + 28, 52, [&](uint32_t channel) { Call(ctx, base, animation_state_record_clear, channel); });
    // Simple ones
    ForAll(plan + 36, 24, [&](uint32_t channel) {
        ClearChannel(channel);
        StoreFloat(channel + 20, zero);
    });
    // Ones with a direction
    ForAll(plan + 44, 52, [&](uint32_t channel) {
        ClearChannel(channel);
        for (uint32_t i = 20; i <= 48; i += 4)
            StoreFloat(channel + i, zero);
    });
    // Ones that come on top of others
    const uint32_t last = ForAll(plan + 52, 92, [&](uint32_t channel) {
        ClearChannel(channel);
        for (uint32_t i = 28; i < 64; i += 4)
            Store32(channel + i, 0);
        StoreFloat(channel + 72, zero);
        Store32(channel + 64, kNone);
        Store32(channel + 68, kNone);
        for (uint32_t i = 84; i <= 88; i += 2)
            Store16(channel + i, 0);
        Store8(channel + 91, 0);
        Store8(channel + 90, 0);
        for (uint32_t i = 20; i <= 26; i += 2)
            Store16(channel + i, 0xFFFF);
        StoreFloat(channel + 76, zero);
        StoreFloat(channel + 80, one);
    });
    ctx.r3.u64 = last;
    if (const uint32_t finish = Load32(plan + 8); finish != 0)
        CallIndirect(ctx, base, finish, board);
    return ctx.r3.u32;
})

// Describes round light from one direction by three numbers: how much of it is even, how much comes from that side, and how sharp its edge
// is. (The first zonal parts of spherical harmonics, for a disc in the sky.)
//   In:  f1 angle: half the angle that the disc takes
//        r5 out: where to put the three numbers
//   Out: r3 = a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82300760, sh_disc_light_make, {
    constexpr uint32_t kPi = 0x82058708, kFive = 0x82000DB0, kThree = 0x82000C68, kMinusHalf = 0x820254E4;
    const uint32_t out = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto Root = [](uint32_t at) { return Single(std::sqrt(std::bit_cast<double>(Load64(at)))); };
    const double angle = ctx.f1.f64, rootOfPi = Root(kPi);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    ctx.f1.f64 = angle;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);

    // Sums over the disc: sine squared for the part from one side, and (cosine squared - 1) * cosine for the edge
    const double less = Single(Single(cosine * cosine) - Real(kOne));
    const double fromSide = Single(Root(kThree) * Single(sine * sine));
    const double edge = Single(Single(Root(kFive) * less) * cosine);
    // Each with the number that belongs to it: 1, 1/2 and -1/2 times the root of pi
    StoreFloat(out, Single(-(cosine * rootOfPi - rootOfPi)));
    StoreFloat(out + 4, Single(Single(fromSide * rootOfPi) * Real(kHalf)));
    StoreFloat(out + 8, Single(Single(edge * rootOfPi) * Real(kMinusHalf)));
    return ctx.r3.u32;
})

// Puts two lists of bones together: only the bones that are in both. A list that is missing stands for all bones.
//   In:  r3 first, r4 second: the lists, one bit for each of 256 bones, or 0
//        r5 out: where to put the result
//   Out: r3 = 1 if there was a list at all. If not, the result has no bones
// (name unconfirmed)
H3_REPLACE_INT(82302918, node_masks_combine, {
    constexpr uint32_t kMaskBytes = 32;
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32, out = ctx.r5.u32;
    if (first == 0 && second == 0)
    {
        for (uint32_t i = 0; i < kMaskBytes; i += 4)
            Store32(out + i, 0);
        return 0;
    }
    GuestFrame frame(ctx, base, 16);
    // Begin with one of them, and take away what isn't in the other one
    Copy(out, first != 0 ? first : second, kMaskBytes);
    if (first != 0 && second != 0 && first != second)
        Call(ctx, base, node_mask_and, out, second);
    return 1;
})
