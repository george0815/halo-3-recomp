// Functions that go through one of the game's lists: all players, all objects, all sounds... and do or look for something.
//
// Such a loop needs a cursor (an "iterator"): a small record on the stack that says which list it is and where in it one
// is. Each step asks for the next element, and gets 0 at the end.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/countdown_bytes.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_menus.h"
#include "types/variables_sound.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(820A7970, players_iterator_next_active);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(8212CD58, countdown_bytes_update);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(822355C0, effect_event_chain_delete);
H3_GAME_FUNCTION(823A9FD8, player_rules_changed);
H3_GAME_FUNCTION(82523CE8, vocalization_unlink);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kDeadline = 0x8319A3E8;  // when to note it again, in milliseconds
    constexpr uint32_t kDefaultPlacement = 0x827832DC;  // what is taken when there is none

    // On to the next entry of a table that is in use, after the given one. NONE at the end
    uint32_t NextInUse(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        return index == kNone ? kNone : Load16(Load32(table + 68) + Load32(table + 36) * index) << 16 | index;
    }

    // Whether a film session runs: the game has begun, isn't about to end, and a film is recorded or played
    bool FilmSessionRuns(const PPCContext& ctx)
    {
        const uint32_t game = TlsSlot(ctx, tls::kGameGlobals);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }
}

// Goes on to the next element that has something at +40: to the next player with a body.
//   In:  r3 cursor {+0 the element, +4 the search}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821DAD90, iterator_next_skipping_unowned, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    for (;;)
    {
        const uint32_t element = Call(ctx, base, data_iterator_next, cursor + 4);
        Store32(cursor, element);
        if (element == 0)
            return 0;
        // This one has something there: done. Otherwise look at the next one
        if (Load32(Load32(cursor) + 40) != kNone)
            return 1;
    }
})

// Finds a player's unit that is about to leave the area where it is allowed to be, or the like (flag 8 of its state).
//   In:  r3 where to put the unit
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(821D9DF8, players_find_flagged_unit, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // In the campaign this can be turned off
    const uint32_t game = TlsSlot(ctx, tls::kGameGlobals), options = Load32(game + 16) == 1 ? Load32(game + 340) : 0;
    if ((options >> 1 & 1) != 0)
        return 0;
    // Go over all players. The last one that is found stays
    uint32_t isFound = 0;
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPlayers));
    for (;;)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), player);
        if (player == 0)
            return isFound;
        const uint32_t unit = Load32(player + 40);
        if (unit != kNone && (Load32(Data(ctx, unit) + 276) >> 3 & 1) != 0)
        {
            isFound = 1;
            Store32(out, unit);
        }
    }
})

// Goes on to the next part of a tag's data (a "resource") that isn't loaded.
//   In:  r3 cursor {+0 the list, +68 element, +72 the search, +76 its last handle, +84 1 at the end, +96 1 to take also those that nobody
//          asked for}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822ABF40, pool_walk_next_unloaded, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(cursor + 84) != 0)
        return ctx.r3.u32;
    do
    {
        const uint32_t element = Call(ctx, base, data_iterator_next, cursor + 72);
        Store32(cursor + 68, element);
        if (element == 0)
            Store8(cursor + 84, 1);
        else
        {
            // 20 bytes each: +2 flags, +3 how far it is loaded, +6 how much it is wanted. Those of the level itself (flag 8) that nobody asks for can
            // wait
            const uint32_t entry = Element(Load32(cursor), Load32(cursor + 76), 20), wanted = Load16(entry + 6);
            const bool canWait = wanted == 0 && (Load8(entry + 2) & 8) != 0;
            if ((Load8(cursor + 96) != 0 || !canWait) && Load8(entry + 3) < 2 && (wanted == 2 || canWait))
                return ctx.r3.u32;
        }
    } while (Load8(cursor + 84) == 0);
    return ctx.r3.u32;
})

// Marks all resources that are needed as "to be loaded", unless they are already on their way.
//   In:  r3 cache {+8 the list}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(822AE030, cache_elements_mark_used, {
    const uint32_t cache = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, Load32(cache + 8));
    // Go over all elements
    for (;;)
    {
        const uint32_t next = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), next);
        if (next == 0)
            return 0;
        const uint32_t handle = Load32(search + 4), element = Element(Load32(cache + 8), handle, 8), flags = Load8(element + 2);
        // Is it wanted? The highest bit of a handle is set for those that belong to the level itself
        if (((flags & 2) != 0 || int32_t(handle) >= 0 && (flags & 8) != 0) && Load8(element + 3) == 0)
            Store8(element + 3, 1);
    }
})

// Throws away all notes that a sound is needed, and lets go of the sounds.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821F9F28, pending_sounds_release_all, {
    GuestFrame frame(ctx, base, 64);
    // Go over all the sounds that wait
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, Load32(kPendingSounds));
    for (;;)
    {
        const uint32_t next = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), next);
        if (next == 0)
            return 0;
        const uint32_t note = Load32(search + 4), entry = Element(Load32(kPendingSounds), note, 20), sound = Load32(entry + 8);
        if (sound != kNone)
        {
            // Its sound counts by how many it is used (the upper six bits). When nobody needs it any more, it goes away
            const uint32_t used = Element(Load32(kSoundImpulses), sound, 28);
            Store8(used + 2, Load8(used + 2) - 4);
            if ((Load8(used + 2) & 0xFC) == 0)
            {
                Store8(used + 3, Load8(used + 3) & 0xFD);
                Call(ctx, base, datum_delete, Load32(kSoundImpulses), sound);
            }
            Store32(entry + 8, kNone);
        }
        Call(ctx, base, datum_delete, Load32(kPendingSounds), note);
    }
})

// Ends something that a character says.
//   In:  r3 what is said {+4 who speaks}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82523D68, vocalization_delete, {
    const uint32_t line = ctx.r3.u32;
    const uint32_t table = TlsSlot(ctx, tls::kSpokenLines), speaker = Load32(Element(table, line, 92) + 4);
    if (speaker != kNone)
    {
        // The one who speaks has to forget it. The number at +1022 says where in the object's data the block about speaking is
        const uint32_t data = Data(ctx, speaker), speech = data + SignedShort(data + 1022);
        if (Load32(speech + 20) == line)
            Store32(speech + 20, kNone);
    }
    // Free its entry in the table
    return Call(ctx, base, datum_delete, table, line);
})

// Whether something has been waiting for more than half a second: loading from the disc, for example.
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8208DB10, pending_count_timed_out, {
    constexpr uint32_t kWaits = kNamesWanted + 7224, kWaitsSince = kNamesWanted + 7228;
    GuestFrame frame(ctx, base, 32);
    // Three places count what is waiting
    if (Load32(kNamesWanted) == 0 && Load32(kNamesWanted + 2408) == 0 && Load32(kNamesWanted + 4816) == 0)
    {
        Store8(kWaits, 0);
        return 0;
    }
    // It has just begun: note the time
    if (Load8(kWaits) == 0)
        Store32(kWaitsSince, Call(ctx, base, system_milliseconds));
    const uint32_t since = Load32(kWaitsSince);
    Store8(kWaits, 1);
    return Call(ctx, base, system_milliseconds) > since + 500 ? 1 : 0;
})

// Turns an object's "persistent" flag on or off: the game shouldn't clear away such an object to make room.
//   In:  r3 unit; r4 1 on, 0 off
//   Out: r3 = the object's data, 0 when it is gone, or NONE as it came
// (name unconfirmed)
H3_REPLACE_INT(820FC7C8, object_set_persistent, {
    const uint32_t object = ctx.r3.u32, isPersistent = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (object == kNone)
        return kNone;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (data == 0)
        return 0;
    // Change only this flag
    Store8(data + 282, True(isPersistent) ? Load8(data + 282) | 1 : Load8(data + 282) & 0xFE);
    return data;
})

// Finds the entry for a number in a table: which function has to deal with it.
//   In:  r3 number; r4 table {number, function, two more}, 0xFFFF at the end; r5 where to put whether it was found; r6 and r7 where to put the
//          two more, or 0
//   Out: r3 = the function; the first one when it wasn't found
// (name unconfirmed)
H3_REPLACE_INT(821AC628, keyed_handler_find, {
    const uint32_t number = ctx.r3.u32, table = ctx.r4.u32, foundAt = ctx.r5.u32, secondAt = ctx.r6.u32, thirdAt = ctx.r7.u32;
    constexpr uint32_t kMinute = 60000;
    GuestFrame frame(ctx, base, 64);
    // Until it is found, the answer is the first function
    uint32_t function = Load32(table + 4), second = 0, third = 0;
    bool isFound = false;
    for (uint32_t entry = table; Load16(entry) != 0xFFFF && !isFound; entry += 16)
    {
        if (Load16(entry) != (number & 0xFFFF))
            continue;
        isFound = true;
        function = Load32(entry + 4);
        second = Load32(entry + 8);
        third = Load32(entry + 12);
    }
    if (!isFound && (number & 0xFFFF) != 0)
    {
        // An unknown number: note that it was seen, once a minute at most
        const uint32_t now = Call(ctx, base, system_milliseconds);
        if (now > Load32(kDeadline))
            Store32(kDeadline, now + kMinute);
    }
    Store8(foundAt, isFound ? 1 : 0);
    if (secondAt != 0)
        Store32(secondAt, second);
    if (thirdAt != 0)
        Store32(thirdAt, third);
    return function;
})

// Gives of what an object mostly consists (metal, flesh...): for sounds and dust when it falls.
//   In:  r3 where to put it; r4 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8225E1F8, object_get_main_material_type, {
    const uint32_t out = ctx.r3.u32, object = ctx.r4.u32;
    constexpr uint32_t kBipeds = 1;
    GuestFrame frame(ctx, base, 32);
    const uint32_t usual = Load16(kDefaultPlacement);
    Store16(out, usual);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data));
    // A biped can have one for when it lives and one for when it is dead
    if (Call(ctx, base, object_try_and_get_and_verify_type, object, kBipeds) != 0)
        Store16(out, Load16(definition + ((Load32(data + 276) & 4) != 0 ? 938 : 936)));
    // Otherwise the first one its model has
    const uint32_t model = Load32(definition + 64);
    if (Load16(out) == usual && model != kNone && Load32(TagData(model) + 136) != 0)
        Store16(out, Load16(Load32(TagData(model) + 140) + 222));
    return out;
})

// Gives an actor's unit a place in the list of those whom scripts make more or less visible.
//   In:  r3 actor; r4 passed on
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(824FF158, ai_unit_slot_add, {
    const uint32_t actorId = ctx.r3.u32, passedOn = ctx.r4.u32;
    constexpr uint32_t kPlaces = 8;
    GuestFrame frame(ctx, base, 16);
    const uint32_t actors = TlsSlot(ctx, tls::kActors), actor = Element(actors, actorId, 2700), places = TlsSlot(ctx, tls::kAiGlobals) + 1020;
    // Find a free place, if there is one
    uint32_t number = 0;
    while (number < kPlaces && Load32(places + number * 16) != kNone)
        number++;
    if (number == kPlaces)
        return actors;
    // Fill it: whom it is about, what the caller gave, and its counters at 0
    const uint32_t place = places + number * 16;
    Store16(place + 8, 0);
    Store32(place, Load32(actor + 20));
    Store32(place + 4, passedOn);
    StoreFloat(place + 12, Real(kZero));
    Store16(place + 10, 0);
    // Mark the unit: it is in the list. Somebody without a body needs nothing more
    const uint32_t unit = Load32(actor + 20);
    if (unit == kNone)
        return kNone;
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, unit, kNone);
    if (data != 0)
        Store8(data + 282, Load8(data + 282) | 1);
    return data;
})

// Lets a player's screen show for a moment that something was done (a vote, for example), with full strength.
//   In:  r3 which player; r4 who, or NONE
//   Out: r3 = 0, or 1 while a film plays
// (name unconfirmed)
H3_REPLACE_INT(82277890, engine_player_marker_set, {
    const uint32_t player = ctx.r3.u32, who = ctx.r4.u32;
    constexpr uint32_t kStrengths = 15972 * 4, kPlayersShown = 65536 - 1632;
    GuestFrame frame(ctx, base, 16);
    const uint32_t isPlayback = Call(ctx, base, game_is_playback);
    if (True(isPlayback))
        return isPlayback;
    // Only when the player sees through their own eyes
    if ((ShiftBit(Load32(TlsSlot(ctx, tls::kDirectors) + player * 12 + 1412)) & 3) == 0 || who == kNone)
        return isPlayback;
    // How strong, and one bit for who
    const uint32_t engine = TlsSlot(ctx, tls::kGameEngineGlobals);
    StoreFloat(engine + kStrengths + player * 4, Real(kOne));
    Store8(engine + kPlayersShown, Load8(engine + kPlayersShown) | ShiftBit(player));
    return isPlayback;
})

// Goes on to the next sound that has something special (flag 0x20), and tells about it.
//   In:  r3 cursor {the last sound}; r4 where to put it {+0 and +4 two words, +8 a real number, +12 a word, +16 a flag}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(821F7F60, sound_iterator_next_marked, {
    const uint32_t cursor = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    uint32_t element = 0;
    do
    {
        // The next one that is in use, after the one that the cursor is at (292 bytes each)
        const uint32_t table = Load32(kLoopingSoundTable), handle = NextInUse(ctx, base, table, Load32(cursor));
        Store32(cursor, handle);
        if (handle == kNone)
            return 0;
        element = Element(Load32(kLoopingSoundTable), handle, 292);
    } while ((Load8(element + 92) & 0x20) == 0);
    // Tell the caller about it
    const uint32_t flags = Load8(element + 92), kind = Signed8(Load8(element + 94));
    StoreFloat(out + 8, Real(element + 20));
    const uint32_t first = Load32(element + 4), third = Load32(element + 8);
    Store32(out, first);
    Store32(out + 4, kind);
    Store32(out + 12, third);
    Store8(out + 16, flags & 1);
    return 1;
})

// Empties what all machines (doors, lifts) know about the ways that lead through them, before it is worked out again.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821BE940, objects_zone_entries_reset, {
    constexpr uint32_t kMachines = 1 << 7;
    GuestFrame frame(ctx, base, 80);
    const uint32_t search = frame.Address(0);
    BeginObjectSearch(search, kMachines);
    // Go through all of them, one after another
    for (;;)
    {
        const uint32_t isFound = Call(ctx, base, object_iterator_next, search);
        if (!True(isFound))
            return isFound;
        // No first entry, none in all, and no last one
        const uint32_t data = Data(ctx, Load32(search + 20));
        Store16(data + 562, 0xFFFF);
        Store16(data + 564, 0);
        Store16(data + 566, 0xFFFF);
    }
})

// Finds an object with something at +354 among weapons and equipment, in the active part of the level.
//   In:  r3 where to put it
//   Out: r3 = 1 when there is one, else 0
// (name unconfirmed)
H3_REPLACE_INT(8235C388, item_find_with_count_354, {
    const uint32_t out = ctx.r3.u32;
    constexpr uint32_t kWeaponsAndEquipment = 1 << 2 | 1 << 3, kIsActive = 1;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(0);
    // Go through those in the active part of the level, until one has something there
    BeginObjectSearch(search, kWeaponsAndEquipment);
    Store32(search + 8, kIsActive);
    while (True(Call(ctx, base, object_iterator_next, search)))
    {
        if (Short(Load32(search) + 354) > 0)
        {
            Store32(out, Load32(search + 20));
            return 1;
        }
    }
    return 0;
})

// Notes that no player is new any more: all have got everything about the game (see any_player_is_new).
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(820A86B0, players_note_none_is_new, {
    constexpr uint32_t kIsNew = 0x2000;
    GuestFrame frame(ctx, base, 32);
    // Go through all players who are in the game
    const uint32_t cursor = frame.Address(0);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, tls::kPlayers));
    for (;;)
    {
        const uint32_t isFound = Call(ctx, base, players_iterator_next_active, cursor);
        if (!True(isFound))
            return isFound;
        // Only store when there is something to change
        const uint32_t flagsAt = Load32(cursor) + 4, flags = Load32(flagsAt);
        if ((flags & kIsNew) != 0)
            Store32(flagsAt, flags & ~kIsNew);
    }
})

// Gives how long ago a film ended, in seconds.
//   In:  r3 where to put it, or 0
//   Out: r3 = 1, or 0 when no film has ended
// (name unconfirmed)
H3_REPLACE_INT(821E15F0, session_seconds_get, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (!FilmSessionRuns(ctx) || !True(Call(ctx, base, game_is_playback)) || Load8(kFilmHasEnded) == 0)
        return 0;
    if (out == 0)
        return 1;
    // Milliseconds, divided by 1000
    const uint32_t since = Call(ctx, base, system_milliseconds) - Load32(kFilmEndTime);
    Store64(frame.Address(0), since);
    StoreFloat(out, Single(Single(double(since)) * Real(kRealThousandth)));
    return 1;
})

// Gives how many ticks are left until a film has reached the tick to which it is wound forward.
//   In:  r3 where to put it
//   Out: r3 = 1, or 0 when it isn't being wound forward
// (name unconfirmed)
H3_REPLACE_INT(821E1D88, session_ticks_left, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (!FilmSessionRuns(ctx) || !True(Call(ctx, base, game_is_playback)) || Load32(kFilmFile) != 0)
        return 0;
    // The wanted tick less the present one
    const uint32_t wanted = Load32(kFilmForwardTick), now = Load32(kFilmTick);
    if (wanted == kNone || int32_t(wanted) < int32_t(now))
        return 0;
    Store32(out, wanted - now);
    return 1;
})

// Hides the effects at an object from one player, or shows them again: one's own muzzle flash, for example, as others see it.
//   In:  r3 object; r4 player; r5 1 to hide, 0 to show
//   Out: r3 = NONE
// (name unconfirmed)
H3_REPLACE_INT(82234D78, effects_player_mask_set, {
    const uint32_t object = ctx.r3.u32, player = ctx.r4.u32, hides = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t bit = ShiftBit(player);
    // Go over all effects that belong to the object. Each has one bit for each player
    uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), kNone);
    while (handle != kNone)
    {
        const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156), hiddenFrom = Signed8(Load8(effect + 65));
        if (Load32(effect + 48) == object)
        {
            // Only some kinds can be hidden (flag 0x80)
            if (True(hides) && (Load32(effect + 4) >> 7 & 1) != 0)
                Store8(effect + 65, hiddenFrom | bit);
            else if (!True(hides) && (hiddenFrom & bit) != 0)
                Store8(effect + 65, hiddenFrom & ~bit);
        }
        handle = NextInUse(ctx, base, TlsSlot(ctx, tls::kEffects), handle);
    }
    return kNone;
})

// Brings the records about other players on the screen (the HUD) up to date.
//   In:  r3 eight records (40 bytes each) {+0 is shown, +1 was set since last time}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8212CC30, players_screen_bytes_update, {
    const uint32_t records = ctx.r3.u32;
    constexpr uint32_t kCampaign = 1;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 8; i++)
    {
        // This one wasn't set since last time
        const uint32_t record = records + i * 40;
        if (Load8(record + 1) == 0)
            Store8(record, 0);
    }
    // The rest is only for a campaign with several players
    if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) != kCampaign || !True(Call(ctx, base, game_has_several_coop_players)))
        return ctx.r3.u32;
    // Go over the players in the game; each has 24 bytes with counters. Count them down
    const uint32_t cursor = frame.Address(0);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, tls::kPlayers));
    for (uint32_t number = 0; True(Call(ctx, base, players_iterator_next_active, cursor)); number++)
        Call(ctx, base, countdown_bytes_update, TlsSlot(ctx, tls::kChudGlobalData) + 336 + number * 24);
    return ctx.r3.u32;
})

// Takes a mark (0x1000) away from all players who are in the game, and tells the others in a network game.
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820A7888, players_flag_12_clear, {
    constexpr uint32_t kMark = 0x1000;
    GuestFrame frame(ctx, base, 32);
    // The console that runs the game does it
    if (Load8(TlsSlot(ctx, tls::kGameGlobals) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t cursor = frame.Address(0);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, tls::kPlayers));
    while (True(Call(ctx, base, players_iterator_next_active, cursor)))
    {
        const uint32_t flagsAt = Load32(cursor) + 4, flags = Load32(flagsAt);
        if ((flags & kMark) != 0)
        {
            // Take the mark away, and note that the others in a network game have to hear about it
            Store32(flagsAt, flags & ~kMark);
            Call(ctx, base, player_rules_changed, Load32(cursor + 8));
        }
    }
    return ctx.r3.u32;
})

// Deletes an event of an effect, and all that come after it.
//   In:  r3 event {+8 the next one}, or NONE; r4 which kind, for counting
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(822355C0, effect_event_chain_delete, {
    const uint32_t event = ctx.r3.u32, kind = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (event == kNone)
        return ctx.r3.u32;
    // First those behind it: the function calls itself
    const uint32_t next = Load32(TlsElement(ctx, tls::kEffectEvents, event, 20) + 8);
    if (next != kNone)
        Call(ctx, base, effect_event_chain_delete, next, kind);
    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kEffectEvents), event);
    // One less of its kind
    const uint32_t countAt = TlsSlot(ctx, tls::kEffectCounts) + (kind & 0xFF) * 12 + 4;
    Store32(countAt, Load32(countAt) - 1);
    return ctx.r3.u32;
})

// Ends what an object says when it is deleted; and what is said to it or about it.
//   In:  r3 object
//   Out: r3 as it came, or what the last function left
// (name unconfirmed)
H3_REPLACE_INT(82524418, object_vocalizations_delete, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kCanSpeak = 6179, kIsAboutSomebody = 3;
    GuestFrame frame(ctx, base, 80);
    if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kCanSpeak) == 0)
        return ctx.r3.u32;
    // There are two lists: what is said now, and what waits
    for (uint32_t number = 0; number < 2; number++)
    {
        const uint32_t list = TlsSlot(ctx, tls::kSpeechTimers) + number * 2012;
        for (uint32_t line = Load32(list + 2000), next; line != kNone; line = next)
        {
            const uint32_t element = TlsElement(ctx, tls::kSpokenLines, line, 92);
            next = Load32(element + 88);
            // It speaks itself, or somebody speaks to it. The latter may go on, if it doesn't need the other
            bool ends = Load32(element + 4) == object;
            if (!ends && Load32(element + 44) == object)
            {
                ends = Load8(element + 72) == 0;
                if (!ends)
                    Store32(element + 44, kNone);
            }
            if (!ends)
            {
                if (Load32(element + 48) == kIsAboutSomebody && Load32(element + 56) == object)
                    Store32(element + 56, kNone);
                continue;
            }
            // Take it out of its list
            Call(ctx, base, vocalization_unlink, list, line);
            const uint32_t speaker = Load32(TlsElement(ctx, tls::kSpokenLines, line, 92) + 4);
            if (speaker != kNone)
            {
                // The one who speaks has to forget it. The number at +1022 says where in the object's data the block about speaking is
                const uint32_t data = Data(ctx, speaker), speech = data + SignedShort(data + 1022);
                if (Load32(speech + 20) == line)
                    Store32(speech + 20, kNone);
            }
            // Then delete the entry
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kSpokenLines), line);
        }
    }
    return ctx.r3.u32;
})
