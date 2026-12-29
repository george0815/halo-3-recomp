// Functions that go through the game's lists, and that delete elements from them.
//
// Elements often belong together in chains: each one holds the handle of the next. Some are shared: they count by how many
// they are used, and are only deleted when that is 0. And before something is deleted, all who point to it have to forget
// it.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820A8BF0, ai_iterator_next_marked);
H3_GAME_FUNCTION(820E33D0, data_list_delete_with_references);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::vectors;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
}

// Goes on to the next actor, or to the next one that is active.
//   In:  r3 cursor {+0 actor, +4 its iterator, +16 1 for active ones only, +20 handle}
//   Out: r3 = actor's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820A8BF0, ai_iterator_next_marked, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The AI is turned off
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return 0;
    // Go on until one fits: only active ones (+9), if that is wanted
    uint32_t found = 0;
    while (true)
    {
        const uint32_t actor = Call(ctx, base, data_iterator_next, cursor + 4);
        Store32(cursor, actor);
        if (actor == 0)
            break;
        if (Load8(cursor + 16) == 0 || Load8(Load32(cursor) + 9) != 0)
        {
            found = Load32(cursor);
            break;
        }
    }
    Store32(cursor + 20, Load32(cursor + 8));
    return found;
})

// Notes which members of a squad are there: one bit each.
//   In:  r3 squad; r4 where to put the bits; r5 how many there can be
//   Out: r3 = 1, or 0 when the AI is off
// (name unconfirmed)
H3_REPLACE_INT(820D5C88, squad_actor_bits_get, {
    const uint32_t squad = ctx.r3.u32, bits = ctx.r4.u32, most = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    // 32 bits in each word, rounded up
    Call(ctx, base, memory_fill, bits, 0, uint32_t(int32_t(most + 31) >> 5) * 4);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return 0;
    // All active actors
    const uint32_t cursor = frame.Address(0);
    BeginTableSearch(cursor + 4, TlsSlot(ctx, tls::kActors));
    Store8(cursor + 16, 1);
    while (const uint32_t actor = Call(ctx, base, ai_iterator_next_marked, cursor))
    {
        // Only those of this squad, and only the members below the limit
        const uint32_t squadOfActor = Signed8(Load8(actor + 880)), member = Load8(actor + 881), word = bits + member / 32 * 4;
        if (squadOfActor != kNone && squadOfActor == squad && int32_t(member) < int32_t(most))
            Store32(word, Load32(word) | 1u << (member % 32));
    }
    return 1;
})

// Goes on to the next element of a list of the AI.
//   In:  r3 cursor {+0 element, +4 its iterator, +16 handle}
//   Out: r3 = element's address, 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820A9460, ai_iterator_next, {
    const uint32_t cursor = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    // The AI is turned off
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) == 0)
        return 0;
    // Note its address and its handle for the caller
    const uint32_t element = Call(ctx, base, data_iterator_next, cursor + 4);
    Store32(cursor, element);
    Store32(cursor + 16, Load32(cursor + 8));
    return element;
})

// Goes on to the next player who is still in the game.
//   In:  r3 cursor {+0 player, +4 its iterator}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_INT(820A7970, players_iterator_next_active, {
    const uint32_t cursor = ctx.r3.u32;
    constexpr uint32_t kHasLeft = 2;
    GuestFrame frame(ctx, base, 32);
    do
        // Skip those who have left
        Store32(cursor, Call(ctx, base, data_iterator_next, cursor + 4));
    while (Load32(cursor) != 0 && (Load32(Load32(cursor) + 4) & kHasLeft) != 0);
    return Load32(cursor) != 0;
})

// Deletes a thread of a script. Command scripts that run in it have to forget it first.
//   In:  r3 thread
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820ABB28, script_datum_delete_clearing_references, {
    const uint32_t thread = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
    {
        // The original keeps the present one on the stack, next to the search
        const uint32_t present = frame.Address(0), search = frame.Address(4);
        BeginTableSearch(search, TlsSlot(ctx, tls::kCommandScripts));
        while (const uint32_t script = Call(ctx, base, data_iterator_next, search))
        {
            Store32(present, script);
            if (Load32(script + 12) == thread)
                Store32(script + 12, kNone);
        }
        Store32(present, 0);
    }
    return Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kScriptThreads), thread);
})

// Notes whether players are still waiting to come into the game.
//   In:  r3 where to put "somebody is out" (byte); r4 where to put "nobody is in" (byte)
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821DEE60, players_scan_flags, {
    const uint32_t somebodyIsOutAt = ctx.r3.u32, nobodyIsInAt = ctx.r4.u32;
    constexpr uint32_t kComesSoon = 8;
    GuestFrame frame(ctx, base, 64);
    const uint32_t present = frame.Address(0), search = frame.Address(4);
    // "Nobody is in" is true until one is, and "somebody is out" is false until one is
    BeginTableSearch(search, TlsSlot(ctx, tls::kPlayers));
    Store8(nobodyIsInAt, 1);
    Store8(somebodyIsOutAt, 0);
    while (const uint32_t player = Call(ctx, base, data_iterator_next, search))
    {
        Store32(present, player);
        // This one has a body, or is about to get one
        if (Load32(player + 40) != kNone || (Load32(player + 4) & kComesSoon) != 0)
            Store8(nobodyIsInAt, 0);
        else
            Store8(somebodyIsOutAt, 1);
    }
    Store32(present, 0);
    return 0;
})

// Deletes a record about a sound's place in the world; the sound forgets it first.
//   In:  r4 record {+36 the address of its sound, which has the record at +8}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F6298, linked_datum_delete, {
    const uint32_t piece = ctx.r4.u32;
    constexpr uint32_t kPieceBytes = 40;
    const uint32_t sound = Load32(Element(Load32(kSoundPieces), piece, kPieceBytes) + 36);
    Store32(sound + 8, kNone);
    return Call(ctx, base, datum_delete, Load32(kSoundPieces), piece);
})

// Lets go of a sound that several can share: it is deleted when nobody needs it any more.
//   In:  r3 sound's record {+2 how many need it (upper six bits), +3 flags}, or NONE
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821F7BB0, counted_datum_release, {
    const uint32_t sound = ctx.r3.u32;
    constexpr uint32_t kSoundBytes = 28, kOthers = 3, kIsNeeded = 2;
    if (sound == kNone)
        return sound;
    // One less needs it
    const uint32_t entry = Element(Load32(kSoundImpulses), sound, kSoundBytes), count = ((Load8(entry + 2) >> 2) - 1) & 63;
    Store8(entry + 2, count << 2 | (Load8(entry + 2) & kOthers));
    if (count == 0)
        // It was the last one that needed it
        Store8(entry + 3, Load8(entry + 3) & ~kIsNeeded);
    if ((Load8(entry + 2) >> 2) != 0)
        return sound;
    return Call(ctx, base, datum_delete, Load32(kSoundImpulses), sound);
})

// Lets an actor stop following somebody closely ("tracking").
//   In:  r4 prop reference: what the actor knows about somebody {+20 what it remembers of them, +28 how well it sees them}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82120020, prop_reference_release_target, {
    const uint32_t reference = ctx.r4.u32;
    constexpr uint32_t kReferenceBytes = 60;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = TlsElement(ctx, tls::kPropReferences, reference, kReferenceBytes);
    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kTrackings), Load32(entry + 20));
    Store32(entry + 20, kNone);
    // It doesn't see them any more, unless it still really does (1 or 2)
    const int32_t sees = int8_t(Load8(entry + 28));
    if (sees < 1 || sees > 2)
        Store8(entry + 28, 0);
    return ctx.r3.u32;
})

// Takes a number out of a list that belongs to something. An empty list is deleted.
//   In:  r3 owner {+16 its list}; r4 number
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82247ED0, value_list_remove_and_release, {
    const uint32_t owner = ctx.r3.u32, number = ctx.r4.u32;
    constexpr uint32_t kListBytes = 136;
    GuestFrame frame(ctx, base, 16);
    if (Load32(owner + 16) == kNone)
        return owner;
    // {+2 how many, +4 the numbers}. The last one takes the place of the one that goes, so there is no gap
    const uint32_t list = TlsElement(ctx, tls::kImpactLists, Load32(owner + 16), kListBytes);
    const int32_t count = int16_t(Load16(list + 2));
    for (int32_t i = 1; i <= count; i++)
        if (Load32(list + uint32_t(i) * 4) == number)
        {
            Store32(list + uint32_t(i) * 4, Load32(list + uint32_t(count) * 4));
            Store16(list + 2, Load16(list + 2) - 1);
            break;
        }
    // Not empty yet: it stays
    const uint32_t lists = TlsSlot(ctx, tls::kImpactLists), handle = Load32(owner + 16);
    if (Load16(Element(lists, handle, kListBytes) + 2) != 0)
        return lists;
    Call(ctx, base, datum_delete, lists, handle);
    Store32(owner + 16, kNone);
    return ctx.r3.u32;
})

// Deletes all places in the world where an effect happens.
//   In:  r3 effect {+4 flags, +8 its definition, +92 the first place for each kind of place in the definition}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82234870, effect_release_attachments, {
    const uint32_t effectId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t effect = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffects), effectId);
    if (effect == 0)
        return effectId;
    // Of which kind is it? The places are counted apart for each of the two: 12 bytes, +8 how many
    const uint32_t kind = Load32(effect + 4) >> 14 & 1, definition = TagData(Load32(effect + 8));
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 32)); i++)
    {
        const uint32_t first = effect + 92 + i * 4;
        uint32_t place = Load32(first);
        while (place != kNone)
        {
            // Is it still there? If not, its chain ends here
            const uint32_t entry = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffectLocations), place);
            if (entry == 0)
                break;
            const uint32_t next = Load32(entry + 8);
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kEffectLocations), place);
            const uint32_t counter = TlsSlot(ctx, tls::kEffectCounts) + kind * 12 + 8;
            Store32(counter, Load32(counter) - 1);
            place = next;
        }
        Store32(first, kNone);
    }
    return ctx.r3.u32;
})

// ---------------------------------------------------------------------------

namespace
{
    namespace ppc = h3::native::cseries::ppc;
}

// Copies where the bodies are that the physics library moves, for those who need it: position and turning.
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(821075A0, transform_records_refresh, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kRows = 4, kRowBytes = 12, kLibraryRowBytes = 16;
    GuestFrame frame(ctx, base, 32);
    const uint32_t present = frame.Address(0), search = frame.Address(4);
    BeginTableSearch(search, TlsSlot(ctx, tls::kPhysicsProxies));
    while (const uint32_t proxy = Call(ctx, base, data_iterator_next, search))
    {
        Store32(present, proxy);
        // Only one that has a body. At +8 comes a matrix: scale (1), three directions, position
        const uint32_t body = Load32(proxy + 4);
        if (body == 0)
            continue;
        StoreFloat(proxy + 8, Real(kOne));
        // The library keeps four numbers in each row, we only need three
        for (uint32_t i = 0; i < kRows; i++)
            WriteVector(proxy + 12 + i * kRowBytes, ReadVector(body + 176 + i * kLibraryRowBytes));
    }
    Store32(present, 0);
    return 0;
})

// Takes a light out of all areas of the level it shines into.
//   In:  r3 light {+2 flags, +12 the first of its areas}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8210DC58, reference_record_release_list, {
    const uint32_t light = ctx.r3.u32;
    constexpr uint32_t kLightBytes = 228, kIsInAreas = 2;
    GuestFrame frame(ctx, base, 16);
    const uint32_t entry = TlsElement(ctx, tls::kLights, light, kLightBytes);
    if ((Load16(entry + 2) & kIsInAreas) == 0)
        return light;
    // Two lists belong together: "in which areas is this light" and "which lights are in this area"
    Call(ctx, base, data_list_delete_with_references, Load32(ctx.r13.u32) + tls::kClusterLights, light, entry + 12);
    // (The original takes flag 8 away here, not the 2 that it has asked for)
    Store16(entry + 2, Load16(entry + 2) & ~8u);
    return ctx.r3.u32;
})
