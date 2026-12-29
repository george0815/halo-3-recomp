// Functions that make a new element in one of the game's lists and fill it in: a script's thread, a particle system, what
// an actor knows about somebody...
//
// The game keeps almost everything in "data arrays": lists of a fixed size, whose elements are used again. An element is
// named by a handle: the lower half is its number, the upper half a "salt" that changes each time, so that an old handle
// is noticed. Making one is always the same (datum_new): find a free place, mark it as used, empty it, give it a salt.
// Here each kind of element gets its contents.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(82120380, object_list_new);
H3_GAME_FUNCTION(82120400, object_list_link_new);
H3_GAME_FUNCTION(82142920, particle_system_new_random);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(8245F268, particle_emitter_try_get);
H3_GAME_FUNCTION(82460FF8, contrail_profile_try_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    namespace da = h3::native::cseries::data_array;

    // Whether there may be one more of a kind of effect. How many there may be depends on how important it is; the game's settings have a list
    // for each kind, with 16 bytes for each importance
    //   settingsOffset: where in the settings the address of the list is
    bool HasRoom(uint32_t table, uint32_t settingsOffset, uint32_t importance)
    {
        const uint32_t lists = Load32(Load32(kEffectLimits) + 4), most = Load32(Load32(lists + settingsOffset) + importance * 16 + 12);
        return Load32(table + da::kActualCount) + 1 <= most;
    }

    // Makes a new system of contrails, light volumes or beams: they are all made the same way.
    //   table: where the thread's list of tables has theirs; settingsOffset: see HasRoom; roomAt: one byte for each importance that says
    //   whether there was room the last time; bytes: how large one is; flagsAt: where its flags begin; flagBits: which of the flags it has
    //   at the beginning, and the mask of those
    uint32_t MakeSystem(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t settingsOffset, uint32_t roomAt, uint32_t bytes, uint32_t flagsAt,
        uint32_t flagBits, uint32_t mask)
    {
        const uint32_t importance = ctx.r3.u32 & 0xFF, owner = ctx.r4.u32, tag = ctx.r5.u32, event = ctx.r6.u32, number = ctx.r7.u32,
                       kind = ctx.r9.u32;
        // There are too many already. Note that, for whoever measures it
        if (!HasRoom(TlsSlot(ctx, table), settingsOffset, importance))
        {
            Store8(roomAt + importance, 0);
            return kNone;
        }
        const uint32_t system = Call(ctx, base, datum_new, TlsSlot(ctx, table)), data = TlsElement(ctx, table, system, bytes), rest = data + flagsAt;
        const double zero = Real(kZero);
        // To whom it belongs and what it is, as the caller says (named after the same things of a particle system)
        Store32(data + 4, tag);
        Store8(data + 8, event);
        Store8(data + 9, importance);
        Store16(data + 10, number);
        Store32(data + 16, owner);
        // It has no first part yet, and is 0 seconds old
        Store32(rest - 4, kNone);
        Store16(rest, Load16(rest) & ~mask | flagBits);
        Store8(rest + 2, kind);
        Store8(rest + 3, 0xFF);
        StoreFloat(rest + 4, zero);
        StoreFloat(rest + 8, zero);
        StoreFloat(rest + 12, zero);
        Store32(rest + 16, 0);
        Store8(roomAt + importance, 1);
        return system;
    }

    // Makes a new row of something that the graphics chip moves, behind the one before it: trails and particles do it the same way.
    //   table, settingsOffset, roomAt: as above; find: the function that gives the data of a row, or 0 when there is none
    template <typename Find>
    uint32_t MakeRow(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t settingsOffset, uint32_t roomAt, const Find& find)
    {
        const uint32_t importance = ctx.r3.u32 & 0xFF, before = ctx.r4.u32;
        // There are too many already. Note that, for whoever measures it
        if (!HasRoom(TlsSlot(ctx, table), settingsOffset, importance))
        {
            Store8(roomAt + importance, 0);
            return kNone;
        }
        // 20 bytes each {+4 the next one, +8 the one before, +12 its number, +14 how much is in it, +16 a real number}
        const uint32_t row = Call(ctx, base, datum_new, TlsSlot(ctx, table)), data = TlsElement(ctx, table, row, 20);
        StoreFloat(data + 16, Real(kZero));
        Store16(data + 12, row);
        Store8(data + 14, 0);
        Store32(data + 4, kNone);
        Store32(data + 8, before);
        // The one before gets a link to it
        const uint32_t dataBefore = Call(ctx, base, find, before);
        if (dataBefore != 0)
            Store32(dataBefore + 4, row);
        Store8(roomAt + importance, 1);
        return row;
    }
}

// Makes a new thread for a script: it remembers where the script is, while it waits for something.
//   In:  r3 kind; r4 which script, or NONE
//   Out: r3 = thread, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(820AADA8, hs_thread_record_new, {
    const uint32_t kind = ctx.r3.u32, script = ctx.r4.u32;
    constexpr uint32_t kDormant = 1, kSleeps = 0xFFFFFFFE;
    GuestFrame frame(ctx, base, 48);
    const uint32_t thread = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kScriptThreads));
    if (thread == kNone)
        return kNone;
    const uint32_t data = TlsElement(ctx, tls::kScriptThreads, thread, 1316);
    // Nothing on its stack yet, and no result
    Store16(data + 16, 0);
    Store32(data + 36, kNone);
    Store32(data + 40, kNone);
    Store32(data + 44, 0);
    Store32(data + 48, kNone);
    Store32(data + 52, 0);
    // Then who it belongs to, and everything else at its beginning
    Store8(data + 28, kind);
    Store16(data + 2, script);
    Store16(data + 4, 0xFFFF);
    Store32(data + 24, thread);
    Store32(data + 32, 0);
    Store8(data + 29, 0);
    Store8(data + 30, 0);
    Store8(data + 31, 0);
    // A script that is "dormant" sleeps until another one wakes it. In the level a script has 52 bytes
    const bool isDormant = script != kNone && Load16(Load32(Load32(kScenario) + 1016) + script * 52 + 32) == kDormant;
    Store32(data + 8, isDormant ? kSleeps : 0);
    return thread;
})

// Makes an empty list of objects for a script.
//   Out: r3 = list, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82120380, object_list_new, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t list = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kObjectLists));
    if (list == kNone)
        return kNone;
    // Nobody uses it yet, it has no first entry; and the scripts have to know that there is something to clean up
    const uint32_t data = TlsElement(ctx, tls::kObjectLists, list, 12);
    Store16(data + 6, 0);
    Store32(data + 8, kNone);
    Store8(TlsSlot(ctx, tls::kScriptRuntime) + 2, 1);
    return list;
})

// Adds an object to a script's list.
//   In:  r3 list; r4 object
//   Out: r3 = the new entry, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82120400, object_list_link_new, {
    const uint32_t list = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t data = TlsElement(ctx, tls::kObjectLists, list, 12), entries = TlsSlot(ctx, tls::kObjectListEntries),
                   entry = Call(ctx, base, datum_new, entries);
    if (entry != kNone)
    {
        // Put it at the head of the list: it points to the one that was first
        const uint32_t entryData = Element(entries, entry, Load32(entries + 36));
        Store32(entryData + 4, object);
        Store32(entryData + 8, Load32(data + 8));
        Store32(data + 8, entry);
    }
    // One more
    Store16(data + 6, Load16(data + 6) + 1);
    return entry;
})

// Makes a list with the units of all players, for scripts: "players()".
//   Out: r3 = list, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82120288, players_list_new, {
    GuestFrame frame(ctx, base, 112);
    const uint32_t list = Call(ctx, base, object_list_new);
    if (list == kNone)
        return kNone;
    // Note all players who have a body
    const uint32_t units = frame.Address(0);
    uint32_t count = 0;
    for (uint32_t player = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kPlayers), kNone); player != kNone;)
    {
        const uint32_t players = TlsSlot(ctx, tls::kPlayers), unit = Load32(Element(players, player, 880) + 40);
        if (unit != kNone)
            Store32(units + count++ * 4, unit);
        // On to the next one: a handle is its number, and above that what is at the beginning of its data
        const uint32_t number = Call(ctx, base, data_next_index, players, (player + 1) & 0xFFFF);
        player = number == kNone ? kNone : Load16(Load32(players + 68) + Load32(players + 36) * number) << 16 | number;
    }
    // Each one is added at the head: so begin with the last one, that they come in the right order
    while (count > 0)
        Call(ctx, base, object_list_link_new, list, Load32(units + --count * 4));
    return list;
})

// Gives an effect a place to remember a surface on which its particles appear, if its definition wants that.
//   In:  r3 a record about it {+8 tag, +124 the place}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8223B868, effect_geometry_sample_new_if_flagged, {
    const uint32_t effect = ctx.r3.u32;
    constexpr uint32_t kHadRoom = 0x8319A42C, kWantsSample = 1 << 10,
                       kWantsSampleToo = 1 << 11;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 32);
    const uint32_t definition = TagData(Load32(effect + 8));
    if ((Load32(definition) & (kWantsSample | kWantsSampleToo)) == 0)
        return ctx.r3.u32;
    // There are too many already. Note that, for whoever measures it
    const uint32_t samples = TlsSlot(ctx, tls::kEffectSamples), importance = Load8(definition + 20);
    if (!HasRoom(samples, 72, importance))
    {
        Store8(kHadRoom + importance, 0);
        return ctx.r3.u32;
    }
    Store32(effect + 124, Call(ctx, base, datum_new, samples));
    Store8(kHadRoom + Load8(definition + 20), 1);
    return ctx.r3.u32;
})

// Adds a number to a list that belongs to something (an impact, probably). The list is made with the first one.
//   In:  r3 owner {+8 what it is about, +16 its list}; r4 number
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821B9E60, value_list_append, {
    const uint32_t owner = ctx.r3.u32, number = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load32(owner + 16) == kNone)
    {
        // It has none yet: take a new, empty one, and note in it whom it belongs to
        const uint32_t about = Load32(owner + 8), list = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kImpactLists)),
                       data = TlsElement(ctx, tls::kImpactLists, list, 136);
        Store32(data + 132, about);
        Store16(data + 2, 0);
        Store32(owner + 16, list);
    }
    // The first word is for the count (+2); the numbers come after it
    const uint32_t data = TlsElement(ctx, tls::kImpactLists, Load32(owner + 16), 136);
    Store32(data + (SignedShort(data + 2) + 1) * 4, number);
    Store16(data + 2, Load16(data + 2) + 1);
    return ctx.r3.u32;
})

// Makes the record of a new physics body.
//   In:  r3 the object it belongs to
//   Out: r3 = physics body
// (name unconfirmed)
H3_REPLACE_INT(82250618, physics_body_record_new, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kIsNotToBeFreed = 0x80000000;  // for lists of the physics library: their room doesn't come from the heap
    GuestFrame frame(ctx, base, 32);
    const uint32_t bodies = Load32(kPhysicsBodies), body = Call(ctx, base, datum_new, bodies), data = Element(bodies, body, 144);
    // Nothing is known about it yet: NONE in every link, and 0 in every counter
    Store32(data + 8, object);
    Store32(data + 4, 0);
    Store8(data + 12, 0xFF);
    Store8(data + 13, 0xFF);
    Store8(data + 14, 0);
    Store32(data + 16, kNone);
    // Two lists of the physics library {where its entries are, how many, how many have room}. The entries of the first have
    // room for one right behind it, and that one is a list itself, with room for four
    const auto BeginList = [](uint32_t list, uint32_t entries, uint32_t room) {
        Store32(list, entries);
        Store32(list + 4, 0);
        Store32(list + 8, kIsNotToBeFreed | room);
    };
    const uint32_t contacts = data + 32;
    BeginList(contacts, contacts + 12, 1);
    BeginList(contacts + 12, 0, 0);
    BeginList(contacts + 24, contacts + 36, 4);
    Store32(contacts + 76, 0);
    BeginList(data + 116, 0, 0);
    FillWords(data + 128, 0, 3);
    return body;
})

// Makes a record in which an actor notes what it knows about somebody ("prop reference").
//   In:  r3 the prop: what a whole group of actors knows about it {+2 and +4 what it is, +8 the object}
//   Out: r3 = prop reference, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82557150, prop_reference_new, {
    const uint32_t propId = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t prop = TlsElement(ctx, tls::kProps, propId, 196), reference = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kPropReferences));
    if (reference == kNone)
        return kNone;
    const uint32_t data = TlsElement(ctx, tls::kPropReferences, reference, 60);
    const double zero = Real(kZero);
    // Which object it is, and what kind
    Store8(data + 2, Load16(prop + 2));
    Store32(data + 16, Load32(prop + 8));
    Store8(data + 28, Load16(prop + 4));
    // Nothing is known yet: it was never seen, and counts as very far away until somebody looks
    Store8(data + 3, 0);
    Store8(data + 4, 0);
    Store8(data + 5, 0);
    Store8(data + 6, 0xFF);
    Store8(data + 7, 0);
    StoreFloat(data + 24, zero);
    Store8(data + 29, 0);
    Store8(data + 30, 4);
    Store8(data + 31, 0);
    Store16(data + 32, 0);
    Store16(data + 34, 0);
    StoreFloat(data + 52, Real(kLargest));
    StoreFloat(data + 56, zero);
    // Nothing is linked to it yet
    Store32(data + 8, kNone);
    Store32(data + 12, kNone);
    Store32(data + 20, kNone);
    FillWords(data + 36, kNone, 4);
    return reference;
})

// Makes a new point of a contrail (the trail of a rocket or a banshee), with four random numbers by which it differs from the others.
//   In:  r3 the contrail {+28 its random seed}
//   Out: r3 = point, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(822B5E68, contrail_profile_new_random, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t contrail = ctx.r3.u32;
    constexpr uint32_t kHadRoom = 0x8319A443, kReal65535 = 0x82000A80;  // whether there was room the last time; 65535.0
    GuestFrame frame(ctx, base, 48);
    const uint32_t point = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kContrailProfiles));
    if (point == kNone)
    {
        // There are too many. Note that, for whoever measures it
        Store8(kHadRoom, 0);
        return kNone;
    }
    const uint32_t data = TlsElement(ctx, tls::kContrailProfiles, point, 76);
    Store32(data + 4, kNone);
    StoreFloat(data + 12, Real(kZero));
    Store32(data + 8, 0);
    for (uint32_t i = 0; i < 4; i++)
    {
        // The upper half of the random number, 0 to 65535, to 0 to 1 and back again: it stays the same, but for rounding
        const uint32_t random = NextRandom(contrail + 28) >> 16;
        Store64(frame.Address(0), random);
        const uint32_t number = ToWhole(Single(Single(ToReal(random) * Real(kRandomToUnit)) * Real(kReal65535)));
        Store32(frame.Address(0), number);
        Store16(data + 20 + i * 2, number);
    }
    Store8(kHadRoom, 1);
    return point;
})

// Makes a new particle system.
//   In:  r3 its definition {+0 how important, +16 what to draw it with, +34 flags, +76 how many emitters}; r4 to r8 what it belongs to; r9 its
//          random seed
//   Out: r3 = particle system, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82142920, particle_system_new_random, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t definition = ctx.r3.u32, effect = ctx.r4.u32, tag = ctx.r5.u32, number = ctx.r6.u32, event = ctx.r7.u32, place = ctx.r8.u32,
                   seed = ctx.r9.u32;
    constexpr uint32_t kHadRoom = 0x8319A434, kIsOff = 1 << 5;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 112);
    const uint32_t importance = Load8(definition), picture = Load32(definition + 16), systems = TlsSlot(ctx, tls::kParticleSystems);
    // This one is turned off, there is nothing to draw it with, or it has no emitters
    if ((Load16(definition + 34) & kIsOff) != 0 || picture == kNone || TagData(picture) == 0 || int32_t(Load32(definition + 76)) <= 0)
        return kNone;
    // There are too many already. Note that, for whoever measures it
    if (!HasRoom(systems, 432, importance))
    {
        Store8(kHadRoom + importance, 0);
        return kNone;
    }
    const uint32_t system = Call(ctx, base, datum_new, systems), data = TlsElement(ctx, tls::kParticleSystems, system, 88);
    // How it begins: a few flags, and one that goes by two of the definition's
    Store16(data + 8, Load16(data + 8) & 0xFF84 | 0x79);
    const uint32_t ofDefinition = Load16(definition + 34);
    Store16(data + 8, (ofDefinition >> 12 & 1) != 0 || (ofDefinition & 1) != 0 ? Load16(data + 8) | 4 : Load16(data + 8) & 0xFFFB);
    // Four random numbers from 0 to 1, by which it will differ from others of its kind
    Store32(data + 44, seed);
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t random = NextRandom(data + 44) >> 16;
        Store64(frame.Address(0), random);
        StoreFloat(data + 48 + i * 4, Single(ToReal(random) * Real(kRandomToUnit)));
    }
    // What the caller has given, and "none" for the links to others
    Store32(data + 20, effect);
    Store32(data + 12, tag);
    Store16(data + 10, number);
    Store8(data + 16, event);
    Store8(data + 17, Load8(definition));
    Store16(data + 18, place);
    FillWords(data + 64, kNone, 4);
    Store16(data + 86, 0);
    Store8(kHadRoom + importance, 1);
    return system;
})

// Makes a new particle system from a record that describes it: for one that begins later than its effect.
//   In:  r3 record {+4 the effect, +8 effect's tag, +16 event, +18 place, +20 flags, +28 seed, +56 which system of the event, the rest is
//          copied}
//   Out: r3 = particle system, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82236820, particle_system_new_from_record, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t record = ctx.r3.u32;
    constexpr uint32_t kFlagA = 4, kFlagB = 8, kFlagC = 2;
    GuestFrame frame(ctx, base, 16);
    // From the effect to the event (68 bytes each) to the system (92 bytes each)
    const uint32_t tag = Load32(record + 8), event = Load8(record + 16), number = Load32(record + 56);
    const uint32_t definition = Load32(Load32(TagData(tag) + 48) + event * 68 + 60) + number * 92;
    const uint32_t system =
        Call(ctx, base, particle_system_new_random, definition, Load32(record + 4), tag, number, event, Load16(record + 18), Load32(record + 28));
    // There is no room: remember that too
    if (system == kNone)
    {
        Store32(kLastParticleSystem, kNone);
        return kNone;
    }
    // Copy the rest of the record. One number has a point there, but is stored as a whole number here
    const uint32_t data = TlsElement(ctx, tls::kParticleSystems, system, 88), flags = Load32(record + 20);
    Store16(data + 32, Load16(record + 24));
    Store16(data + 34, Load16(record + 26));
    Store32(data + 24, ToWhole(Real(record + 36)));
    Store32(data + 28, Load32(record + 60));
    StoreFloat(data + 36, Real(record + 40));
    StoreFloat(data + 40, Real(record + 44));
    Store32(data + 80, Load32(record + 48));
    Store16(data + 84, Load32(record + 52));
    // Some flags sit in other places here. The last one is only turned on, never off
    Store16(data + 8, (flags & kFlagA) != 0 ? Load16(data + 8) | 0x80 : Load16(data + 8) & 0xFF7F);
    Store16(data + 8, (flags & kFlagB) != 0 ? Load16(data + 8) | 0x100 : Load16(data + 8) & 0xFEFF);
    if ((flags & kFlagC) != 0)
        Store16(data + 8, Load16(data + 8) | 4);
    Store32(kLastParticleSystem, system);
    return system;
})

// Makes a new system of light volumes (light one can see from the side, like that of a torch in fog).
//   In:  r3 how important; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(821460C0, light_volume_system_new, {
    constexpr uint32_t kHadRoom = 0x8319A448, kFlags = 7, kFlagMask = 0xF;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 96);
    return MakeSystem(ctx, base, tls::kLightVolumeSystems, 352, kHadRoom, 44, 24, kFlags, kFlagMask);
})

// Makes the record of a sound that an object plays without end: an engine, for example.
//   In:  r3 object; r4 sound
//   Out: r3 = record, or NONE
// (name unconfirmed)
H3_REPLACE_INT(821FE518, looping_sound_entry_new, {
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // Without an object there is nothing to play it
    if (object == kNone)
        return kNone;
    const uint32_t playing = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLoopingSounds));
    if (playing == kNone)
        return kNone;
    // It isn't playing yet. It begins at 0, and belongs to the object
    const uint32_t data = TlsElement(ctx, tls::kLoopingSounds, playing, 28);
    Store8(data + 3, 2);
    Store8(data + 2, 3);
    Store16(data + 4, 0x201);
    StoreFloat(data + 8, Real(kZero));
    Store32(data + 12, object);
    Store32(data + 16, kNone);
    Store16(data + 6, 0xFFFF);
    Store32(data + 20, sound);
    return playing;
})

// Makes a new system of contrails (trails).
//   In:  r3 how important; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(822B4840, contrail_system_new_if_room, {
    constexpr uint32_t kHadRoom = 0x8319A438, kFlags = 3, kFlagMask = 0x1F;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 96);
    return MakeSystem(ctx, base, tls::kContrailSystems, 192, kHadRoom, 48, 28, kFlags, kFlagMask);
})

// Makes a new row of the points of trails that the graphics chip moves.
//   In:  r3 how important; r4 the row before it, or NONE
//   Out: r3 = row, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82461308, contrail_gpu_row_new_if_room, {
    GuestFrame frame(ctx, base, 48);
    return MakeRow(ctx, base, tls::kContrailGpuRows, 252, 0x8319A4F4, contrail_profile_try_get);
})

// Makes a new row of particles that the graphics chip moves.
//   In:  r3 how important; r4 the row before it, or NONE
//   Out: r3 = row, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82145B68, particle_gpu_row_new_if_room, {
    GuestFrame frame(ctx, base, 48);
    return MakeRow(ctx, base, tls::kParticleGpuRows, 512, 0x8319A4EC, particle_emitter_try_get);
})

// Makes a new particle emitter for one of the places of a particle system, and the record of its particles that the graphics chip moves.
//   In:  r3 how important; r4 the place; r5 which emitter of the definition, probably
//   Out: r3 = emitter, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(821432E0, particle_emitter_and_row_new, {
    const uint32_t importanceOf = ctx.r3.u32, place = ctx.r4.u32, number = ctx.r5.u32;
    constexpr uint32_t kHadRoom = 0x8319A460;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 80);
    const uint32_t importance = importanceOf & 0xFF, emitters = TlsSlot(ctx, tls::kParticleEmitters);
    // There are too many already. Note that, for whoever measures it
    if (!HasRoom(emitters, 472, importance))
    {
        Store8(kHadRoom + importance, 0);
        return kNone;
    }
    // The emitter: it has no particles yet
    const uint32_t emitter = Call(ctx, base, datum_new, emitters), data = TlsElement(ctx, tls::kParticleEmitters, emitter, 144);
    StoreFloat(data + 88, Real(kZero));
    Store16(data + 2, 0);
    Store16(data + 4, 0);
    Store32(data + 8, kNone);
    Store32(data + 12, kNone);
    Store32(data + 20, place);
    Store32(data + 24, number);
    // The record for the graphics chip: the system of that place, and the emitter. It has no first row yet
    const uint32_t system = Load32(TlsElement(ctx, tls::kParticleLocations, place, 96) + 20);
    const uint32_t onChip = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kParticleGpu)), onChipData = TlsElement(ctx, tls::kParticleGpu, onChip, 24);
    Store32(onChipData + 4, system);
    Store32(onChipData + 8, number);
    Store32(onChipData + 12, emitter);
    Store32(onChipData + 16, kNone);
    Store16(onChipData + 20, 0);
    Store32(data + 16, onChip);
    Call(ctx, base, memory_fill, data + 28, 255, 60);
    Store8(kHadRoom + importance, 1);
    return emitter;
})

// Makes a new system of beams (the Spartan laser, a sentinel's beam).
//   In:  r3 how important; r4 to r7 and r9 what it belongs to
//   Out: r3 = system, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(822B6B58, beam_system_new_if_room, {
    constexpr uint32_t kHadRoom = 0x8319A454, kFlags = 7, kFlagMask = 0xF;  // whether there was room the last time, one byte for each importance
    GuestFrame frame(ctx, base, 96);
    return MakeSystem(ctx, base, tls::kBeamSystems, 112, kHadRoom, 44, 24, kFlags, kFlagMask);
})

// Makes a record for something that several actors do together: board a vehicle, or fight from cover.
//   In:  r3 actor who begins it; r4 what they do; r5 the actor's own state {+36 the record, +40, +42, +44 whether it takes part}
//   Out: r3 = record, or NONE when there are too many
// (name unconfirmed)
H3_REPLACE_INT(82558F60, joint_state_new, {
    const uint32_t actorId = ctx.r3.u32, activity = ctx.r4.u32, state = ctx.r5.u32;
    constexpr uint32_t kPlaces = 10, kBeginner = 3;
    GuestFrame frame(ctx, base, 48);
    const uint32_t together = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kJointStates));
    if (together == kNone)
        return kNone;
    // Ten places {+4 actor, +8 what it does there}: the first one is for who begins it, the others are free
    const uint32_t data = TlsElement(ctx, tls::kJointStates, together, 204);
    for (uint32_t i = 1; i < kPlaces; i++)
    {
        Store32(data + i * 12 + 4, kNone);
        Store16(data + i * 12 + 8, 0);
    }
    // What they do, and that one actor takes part so far
    Store32(data + 4, actorId);
    Store16(data + 8, kBeginner);
    Store16(data + 124, activity);
    Store16(data + 126, 1);
    Store8(data + 128, 0);
    Store32(data + 132, 0);
    Store32(data + 136, kNone);
    Store16(data + 140, 0);
    // That one takes part now
    Store8(state + 44, 1);
    Store32(state + 36, together);
    Store16(state + 42, 0);
    Store16(state + 40, 0);
    return together;
})
