// Functions that change an object: wake it, throw it away when there are too many, make others forget it, set flags, fill
// in values from its definition; and some about how bipeds move and vehicles lie still.
//
// Each object has a short header (16 bytes, with flags at +2) and its data.
//
// "Slot" in some names is a barrel of a weapon: a weapon's data has 52 bytes for each from +388 on.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A9548, vehicle_get_physics_type);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(82112298, object_recycling_group_remove);
H3_GAME_FUNCTION(82200008, object_looping_sound_clear_flag);
H3_GAME_FUNCTION(8220A238, rules_find_object);
H3_GAME_FUNCTION(8234D358, weapon_barrel_ask_for_shot);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadFloat;
    using objects::LoadS16;
    using objects::RawTagAddress;
    using objects::Single;
    using objects::TlsSlot;
    using objects::LoadS8;
    using objects::ShiftBit;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kTlsObjectGlobals = 176;    // "object globals"

    // The object's definition tag (guest address, no checks).
    uint32_t DefinitionTag(uint32_t data) { return RawTagAddress(Load32(data)); }

    // A group of objects that are used again when there are too many: how many there are (+2), and the first one (+4)
    uint32_t RecyclingGroup(const PPCContext& ctx, uint32_t group)
    {
        return Load32(TlsSlot(ctx, tls::kRecyclingGroups) + 68) + (group & 0xFFFF) * 20;
    }

    // Object data: +292 recycling group, +296 next member of that group.
    constexpr uint32_t kRecyclingGroup = 292;
    constexpr uint32_t kRecyclingNext = 296;
}

// Wakes an object, and all those it is attached to: an object at rest isn't updated until something happens to it.
//   In:  r3 object
//   Out: r3 = the object when it was awake already, else NONE
// (name unconfirmed)
H3_REPLACE_INT(820E2C20, object_wake, {
    uint32_t object = ctx.r3.u32;
    // Flag 2 of the header is "awake"
    if (Load8(ObjectEntry(ctx, object) + 2) & 2)
        return object;
    if (object == kNone)
        return object;
    while (object != kNone)
    {
        const uint32_t header = ObjectEntry(ctx, object);
        Store8(header + 2, uint8_t(Load8(header + 2) | 2));
        // On to what it is attached to
        object = Load32(Load32(header + 12) + 16);
    }
    return kNone;
})

// Moves an object from one recycling group to another. Such a group holds things that lie about, such as dropped
// weapons; when it gets too large, the game takes some away.
//   In:  r3 object; r4 the member before it in the old group, or NONE; r5 old group, or NONE; r6 new group, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82362D08, object_recycling_group_move, {
    const uint32_t object = ctx.r3.u32, previous = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    const uint32_t data = Data(ctx, object);
    // Take it out: what pointed at it now points at the next one, and there is one member less
    if (from != kNone)
    {
        uint32_t group = RecyclingGroup(ctx, from);
        const uint32_t next = Load32(data + kRecyclingNext);
        if (previous == kNone)
            Store32(group + 4, next);
        else
            Store32(Data(ctx, previous) + kRecyclingNext, next);
        Store16(group + 2, uint16_t(Load16(group + 2) - 1));
        Store32(data + kRecyclingGroup, kNone);
        Store32(data + kRecyclingNext, kNone);
    }
    // Put it in front of the new group's list, and count it
    if (to != kNone)
    {
        uint32_t group = RecyclingGroup(ctx, to);
        const uint16_t count = uint16_t(Load16(group + 2) + 1);
        const uint32_t first = Load32(group + 4);
        // The object is the first one now, and the old first one comes after it
        Store32(group + 4, object);
        Store16(group + 2, count);
        Store32(data + kRecyclingGroup, to);
        Store32(data + kRecyclingNext, first);
    }
    return object;
})

namespace
{
    // Takes an object out of such a group. (The code of object_recycling_group_remove)
    uint32_t RecyclingGroupRemove(const PPCContext& ctx, uint32_t object)
    {
        uint32_t groupIndex = Load32(Data(ctx, object) + kRecyclingGroup);
        // It is in no group
        if (groupIndex == kNone)
            return object;
        uint32_t group = RecyclingGroup(ctx, groupIndex);
        uint32_t member = Load32(group + 4);
        uint32_t previous = kNone;
        // Look for it in the group's list, and remember the one before
        while (member != kNone)
        {
            uint32_t data = Data(ctx, member);
            uint32_t next = Load32(data + kRecyclingNext);
            // Take it out, as in object_recycling_group_move
            if (member == object)
            {
                // The one before it now points to the one after it; without one before, the group itself does
                if (previous == kNone)
                    Store32(group + 4, next);
                else
                    Store32(Data(ctx, previous) + kRecyclingNext, Load32(data + kRecyclingNext));
                Store16(group + 2, uint16_t(Load16(group + 2) - 1));
                // It belongs to no group any more
                Store32(data + kRecyclingGroup, kNone);
                Store32(data + kRecyclingNext, kNone);
                break;
            }
            previous = member;
            member = next;
        }
        return object;
    }
}

// Takes an object out of its recycling group.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82112298, object_recycling_group_remove, {
    return RecyclingGroupRemove(ctx, ctx.r3.u32);
})

// Says that an object may be thrown away after some time (a dropped weapon, a dead body), or that it may not any
// more.
//   In:  r3 object {+282 flags: 1 never, 2 in the list, 4 counted; +284 next in the list; +288 until when it has to
//        stay}; r4 1 or 0; r5 ticks it has to stay
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820FCAA0, object_recycling_candidate_set, {
    constexpr uint32_t kTlsGameTime = 188;
    const uint32_t object = ctx.r3.u32;
    const uint32_t tls = Load32(ctx.r13.u32);
    const uint32_t elements = Load32(Load32(tls + objects::kTlsObjects) + 68);
    // << 4 multiplies by 16, the size of a header
    const uint32_t header = elements + ((object << 4) & 0x000FFFF0);
    const uint32_t data = Load32(header + 12);
    const uint32_t globals = Load32(tls + kTlsObjectGlobals);
    // It may be thrown away: put it in front of the list, unless it is there already
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        const uint8_t flags = Load8(data + 282);
        if ((flags & 2) == 0 && (flags & 1) == 0)
        {
            Store32(data + 284, Load32(globals + 8));
            Store32(globals + 8, object);
            Store8(data + 282, Load8(data + 282) | 2);
            const uint8_t headerFlags = Load8(header + 2);
            // Count only those that are really in the world
            if ((headerFlags & 1) != 0 && (headerFlags & 0x80) == 0 && (Load8(data + 282) & 4) == 0)
            {
                Store32(globals + 4, Load32(globals + 4) + 1);
                Store8(data + 282, Load8(data + 282) | 4);
            }
            Store32(data + 292, kNone);
            Store32(data + 296, kNone);
        }
        // Keep the later one of the two times
        const int32_t current = int32_t(Load32(data + 288));
        const int32_t until = int32_t(Load32(Load32(tls + kTlsGameTime) + 12) + ctx.r5.u32);
        Store32(data + 288, uint32_t(current > until ? current : until));
        return object;
    }
    // It may not. It isn't in the list, so there is nothing to do
    if ((Load8(data + 282) & 2) == 0)
        return object;
    uint32_t link = globals + 8;
    // Find what points at it, and let that point at the next one
    while (Load32(link) != object)
    {
        const uint32_t other = Load32(elements + ((Load32(link) << 4) & 0x000FFFF0) + 12);
        link = other + 284;
    }
    Store32(link, Load32(data + 284));
    Store32(data + 284, kNone);
    // Count one less. 251 is all bits except 4, and 253 all except 2
    if ((Load8(data + 282) & 4) != 0)
    {
        Store32(globals + 4, Load32(globals + 4) - 1);
        Store8(data + 282, Load8(data + 282) & 251);
    }
    Store8(data + 282, Load8(data + 282) & 253);
    return Call(ctx, base, object_recycling_group_remove, object);
})

// An object is about to be deleted. A biped forgets it, if it holds on to it or stands on it.
//   In:  r3 biped {+1098 to +1123 what it stands on, +1218 how it is supported, +1232 what it holds on to}; r4 the other
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(82110EE8, biped_forget_object, {
    const uint32_t other = ctx.r4.u32;
    const uint32_t data = Data(ctx, ctx.r3.u32);
    if (Load8(data + 1218) == 6 && Load32(data + 1232) == other)
        Store32(data + 1232, kNone);
    // It doesn't stand on that one
    if (Load32(data + 1116) != other)
        return ctx.r3.u32;
    // It does: now it stands on nothing
    Store16(data + 1098, 0xFFFF);
    Store32(data + 1104, kNone);
    Store16(data + 1108, 0xFFFF);
    Store16(data + 1110, 0xFFFF);
    Store32(data + 1112, kNone);
    Store32(data + 1116, kNone);
    Store32(data + 1120, kNone);
    Store32(data + 1100, kNone);
    return ctx.r3.u32;
})

// Sets or clears a flag of an object. A dead one never has it.
//   In:  r3 object; r4 1 to set it, 0 to clear it
//   Out: r3 as it came
// (name unconfirmed; we don't know yet what the flag means)
H3_REPLACE_INT(820D3CE0, object_set_flag_364, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    // Dead
    if ((Load32(data + 276) >> 2) & 1)
        set = false;
    const uint16_t flags = Load16(data + 364);
    Store16(data + 364, set ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// Asks a barrel of a weapon for a shot, or takes that back. The barrel fires in weapon_update, as soon as it can.
//   In:  r3 weapon; r4 which barrel, or -1; r5 1 to ask, 0 to take it back
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8234D358, weapon_barrel_ask_for_shot, {
    const int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    // No barrel
    if (slot == -1)
        return ctx.r3.u32;
    // Where the barrel's flags are: 52 bytes for each barrel, from +440 on
    const uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52) + 440;
    // Change only this flag
    const uint16_t flags = Load16(at);
    Store16(at, (ctx.r5.u32 & 0xFF) ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// The trigger of a weapon's barrel was let go: the barrel notes that, unless it is firing.
//   In:  r3 weapon; r4 which barrel, 0 or 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8234D3B8, weapon_barrel_let_go, {
    const int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    if (slot < 0 || slot >= 2)
        return ctx.r3.u32;
    const uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52);
    if (Load8(at + 437) == 1)
        return ctx.r3.u32;
    // 0xFFBF is all bits except this one
    Store16(at + 440, uint16_t(Load16(at + 440) & 0xFFBF));
    return ctx.r3.u32;
})

// An object is about to be deleted. A turret forgets it.
//   In:  r3 vehicle {+1096 flags, +1112 the object that it holds}; r4 object
//   Out: r3 = the kind of vehicle
// (name unconfirmed)
H3_REPLACE_INT(820EDCE8, vehicle_forget_object, {
    constexpr uint32_t kTurret = 5;
    const uint32_t vehicle = ctx.r3.u32, object = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, vehicle), kind = Call(ctx, base, vehicle_get_physics_type, vehicle);
    // Only a turret holds on to objects. Does it hold one now, and is that the one?
    if (kind == kTurret && (Load16(data + 1096) >> 7 & 1) != 0 && Load32(data + 1112) == object)
        Store32(data + 1112, kNone);
    return kind;
})

// Sets flag 8 of an object when more than half of what touches it belongs to the same group as itself.
//   In:  r3 object {+164 group, +172 flags}; r4 lists of what touches it
//   Out: r3 as it came
// (name unconfirmed; the purpose is a guess)
H3_REPLACE_INT(820F30F8, object_update_shared_reference_flag, {
    const uint32_t data = Data(ctx, ctx.r3.u32), list = ctx.r4.u32;
    const uint32_t flags = Load32(data + 172);
    // It has to have flag 2 or 4
    if (!((flags >> 1) & 1) && !((flags >> 2) & 1))
        return ctx.r3.u32;
    const uint32_t reference = Load32(data + 164);
    if (reference == kNone)
        return ctx.r3.u32;
    if ((Load32(data + 172) >> 3) & 1)
        return ctx.r3.u32;
    uint32_t counts = Load32(list + 4);
    // Count those with the same group, in both lists
    uint32_t matches = 0;
    int32_t n = int32_t(Load32(counts + 60));
    // A line has 172 bytes in the first list
    if (n > 0)
        for (uint32_t i = 0, at = list + 272; i < uint32_t(n); i++, at += 172)
            matches += Load32(at) == reference;
    // And 236 in the second
    n = int32_t(Load32(counts + 72));
    if (n > 0)
        for (uint32_t i = 0, at = list + 3024; i < uint32_t(n); i++, at += 236)
            matches += Load32(at) == reference;
    counts = Load32(list + 4);
    const int32_t total = int32_t(Load32(counts + 72) + Load32(counts + 60));
    // Half or less
    if (int32_t(matches * 2) <= total)
        return ctx.r3.u32;
    Store32(data + 172, Load32(data + 172) | 8);
    return ctx.r3.u32;
})

// Makes the scripts forget an object. They have room for 32.
//   In:  r3 object, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820FCCF8, object_scripting_forget, {
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return object;
    const uint32_t data = Data(ctx, object);
    // The flag says whether they know it at all
    if (!((Load32(data + 172) >> 11) & 1))
        return object;
    uint32_t at = TlsSlot(ctx, tls::kObjectScripting) + 640;
    for (uint32_t i = 0; i < 32; i++, at += 4)
        if (Load32(at) == object)
            Store32(at, kNone);
    // All bits except this one
    Store32(data + 172, Load32(data + 172) & ~0x800u);
    return object;
})

// Takes away an object's name. The level gives names to some objects, so that scripts can find them.
//   In:  r3 object {+156 number of its name, or -1}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820FCA20, object_name_forget, {
    const uint32_t object = ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    // It has none
    if (Load16(data + 156) == 0xFFFF)
        return object;
    const uint32_t scenario = Load32(kScenario);
    // Now it has none. The level's list of names has to forget the object, too
    Store16(data + 156, 0xFFFF);
    if (int32_t(Load32(scenario + 176)) <= 0)
        return object;
    const uint32_t names = TlsSlot(ctx, tls::kNamedObjects);
    // The list says for each name which object has it
    for (int32_t i = 0; i < int32_t(Load32(scenario + 176)); i = int16_t(i + 1))
        if (Load32(names + uint32_t(i) * 4) == object)
            Store32(names + uint32_t(i) * 4, kNone);
    return object;
})

// Makes the campaign's list of a level's own objects forget one.
//   In:  r3 object {+22 its place in the level's list, or -1}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(823208C8, object_type_slot_forget, {
    // Multiplayer (2) doesn't have such a list
    if (Load32(TlsSlot(ctx, tls::kGameGlobals) + 16) == 2)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const int32_t slot = LoadS16(data + 22);
    if (slot == -1)
        return ctx.r3.u32;
    const int32_t type = LoadS8(data + 154);
    const uint32_t globals = TlsSlot(ctx, tls::kObjectGlobals);
    // Each type has its own part of the list. +588 is 147 words
    const uint32_t first = Load32(globals + uint32_t(type + 147) * 4);
    if (first == kNone)
        return ctx.r3.u32;
    // +644 is 161 words
    Store32(globals + (uint32_t(slot) + first + 161) * 4, kNone);
    return ctx.r3.u32;
})

// Chooses which variant of its model an object has ("major" or "minor" grunt, for example).
//   In:  r3 object {+186 the answer}; r4 the variant's name, or 0 for the usual one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8231BDA0, object_set_model_variant_index, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t definition = DefinitionTag(data);
    uint32_t name = ctx.r4.u32;
    if (name == 0)
        name = Load32(definition + 48);
    const uint32_t model = Load32(definition + 64);
    // 255 is NONE
    uint8_t index = 0xFF;
    if (model != kNone)
    {
        const uint32_t tag = RawTagAddress(model);
        const int32_t count = int32_t(Load32(tag + 100));
        if (name == 0)
        {
            // The first one, if there are any
            if (count > 0)
                index = 0;
        }
        else if (count > 0)
        {
            // Look for the name; each entry has 56 bytes
            uint32_t at = Load32(tag + 104);
            for (int32_t i = 0; i < count; i++, at += 56)
                if (Load32(at) == name)
                {
                    index = uint8_t(i);
                    break;
                }
        }
    }
    Store8(data + 186, index);
    return ctx.r3.u32;
})

// An object that the level's maker has placed: copies a flag from its tag. We don't know yet what the flag means.
//   In:  r3 object
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8231FF40, object_base_place, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t definition = DefinitionTag(data);
    if (int32_t(Load32(definition + 160)) <= 0)
        return ctx.r3.u32;
    const uint8_t flags = Load8(data + 187);
    const bool set = (Load32(Load32(definition + 164)) >> 3) & 1;
    // 0xFB is all bits except 4
    Store8(data + 187, set ? uint8_t(flags | 4) : uint8_t(flags & 0xFB));
    return ctx.r3.u32;
})

// Sets a value of an object from its definition; which of two depends on one of its flags.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed; we don't know yet what the value is)
H3_REPLACE_INT(82342748, object_reset_real_448, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t definition = DefinitionTag(data);
    const uint32_t source = ((Load32(data + 4) >> 3) & 1) ? definition + 568 : definition + 556;
    StoreFloat(data + 448, Real(source));
    return ctx.r3.u32;
})

// The slide of a weapon opens to throw out a case (its "ejection port"). weapon_update closes it again little by little.
//   In:  r3 weapon {.., from +436 52 bytes for each barrel {.., +20 how far it is open, 1 completely}}; r4 which barrel; r5 1 when the next round
//        gets into the barrel, 0 with the shot: only one of the two opens it, the weapon's file says which
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82350348, weapon_barrel_open_slide, {
    ppc::FlushModeOff flushModeOff(ctx);
    const int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    const uint32_t data = Data(ctx, ctx.r3.u32);
    // The barrel's definition (308 bytes each)
    const uint32_t entry = Load32(DefinitionTag(data) + 1120) + uint32_t(slot * 308);
    const double zero = LoadFloat(kZero);
    // It doesn't have this at all
    if (!(Real(entry + 220) > zero))
        return ctx.r3.u32;
    // Only at the time that the definition says: with the shot, or without
    const bool bit = (Load32(entry) >> 4) & 1;
    const bool flag = (ctx.r5.u32 & 0xFF) != 0;
    if (bit != flag)
        return ctx.r3.u32;
    StoreFloat(data + uint32_t(slot * 52) + 456, Real(kOne));
    return ctx.r3.u32;
})

// Sets how many rounds a weapon has: in it, and in reserve.
//   In:  r3 weapon {+570 in reserve, +574 loaded}; r5 loaded; r6 both together
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8234B418, weapon_magazine_set_rounds, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t definition = DefinitionTag(data);
    // It has no magazine: a sword, say
    if (int32_t(Load32(definition + 1092)) <= 0)
        return ctx.r3.u32;
    const uint32_t block = Load32(definition + 1096);
    int32_t low = int16_t(uint16_t(ctx.r5.u32));
    if (low < 0)
        low = 0;
    low = int16_t(uint16_t(low));
    // What isn't loaded is in reserve; neither can be below 0
    int32_t span = int32_t(int16_t(uint16_t(ctx.r6.u32))) - low;
    if (span < 0)
        span = 0;
    span = int16_t(uint16_t(span));
    // And neither more than the definition allows
    uint16_t limit = Load16(block + 10);
    Store16(data + 574, low > int16_t(limit) ? limit : uint16_t(low));
    limit = Load16(block + 12);
    Store16(data + 570, span > int16_t(limit) ? limit : uint16_t(span));
    return ctx.r3.u32;
})

// Chooses which of two animation graphs (sets of animations) the arms of an object's model use.
//   In:  r3 object {+1022 where the record is}; r4 1 for the second one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82353218, object_set_model_state_tags, {
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t record = data + uint32_t(int32_t(LoadS16(data + 1022)));
    const uint32_t model = RawTagAddress(Load32(DefinitionTag(data) + 64));
    uint32_t tag = kNone;
    if (ctx.r4.u32 & 0xFF)
        tag = Load32(model + 228);
    // There may be only the first
    if (tag == kNone)
    {
        tag = Load32(model + 212);
        if (tag == kNone)
            return ctx.r3.u32;
    }
    // Keep the graph, one of its values, and one of the model's
    const uint32_t value = Load32(RawTagAddress(tag) + 32);
    Store32(record, tag);
    Store32(record + 4, value);
    Store32(record + 8, Load32(model + 236));
    return ctx.r3.u32;
})

// Tells an object's animation that a sound that belongs to it has ended.
//   In:  r3 object; r4 sound
//   Out: r3 = the object's data, or 0
// (name unconfirmed)
H3_REPLACE_INT(82200008, object_looping_sound_clear_flag, {
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // The object has to exist, and to have animations
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (Load8(TlsSlot(ctx, tls::kLoopingSounds) + 41) == 0 || data == 0 || Load16(Data(ctx, object) + 336) == 0xFFFF)
        return data;
    const uint32_t state = data + SignedShort(data + 336), kind = Load32(state + 116);
    if (kind > 2)
        return data;
    // A table says where the wanted channel is in this kind of animation state
    const uint32_t board = kMixingBoards + kind * 300;
    if (int32_t(Load32(board + 56)) <= 0)
        return data;
    const uint32_t channel = Load32(board + 52) + state + 176;
    // Does it still play this sound? 0xFB is all bits except 4
    if (Load32(channel + 64) == Load32(Element(Load32(kPlayedSounds), sound, 192) + 12))
        Store8(channel + 91, Load8(channel + 91) & 0xFB);
    return data;
})

// Tells an object's animation that a sound that belongs to it has ended, and takes the sound out of a list of 32 that belong to objects.
//   In:  r3 object, or NONE; r4 sound
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82200110, object_looping_sound_release, {
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (object != kNone)
        Call(ctx, base, object_looping_sound_clear_flag, object, sound);
    // Find it in the list, and empty its place
    const uint32_t list = TlsSlot(ctx, tls::kScriptedSounds);
    for (uint32_t entry = list; entry != list + 32 * 16; entry += 16)
    {
        if (Load32(entry + 8) == sound)
        {
            Store32(entry + 8, kNone);
            break;
        }
    }
    return ctx.r3.u32;
})

// After a saved game was loaded, the data of the objects can be at another address than before. This sets the addresses right.
//   In:  r3 where the data is now, or 0 when there is none
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82317548, objects_pool_connect, {
    const uint32_t pool = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objectTable = TlsSlot(ctx, tls::kObjects);
    Store32(Load32(ctx.r13.u32) + 8, pool);
    if (objectTable == 0 || Load8(objectTable + 41) == 0)
        return pool;
    // Go through all objects. The header of each knows its data's address, and its place counted from the start
    const uint32_t search = frame.Address(4);
    BeginTableSearch(search, objectTable);
    for (;;)
    {
        const uint32_t entry = Call(ctx, base, data_iterator_next, search);
        Store32(frame.Address(0), entry);
        if (entry == 0)
            return 0;
        // Without any data they get the address 0
        const uint32_t offset = Load32(entry + 8), address = pool == 0 || offset == 0 ? 0 : offset + pool;
        if (pool == 0 || Load32(entry + 12) != address)
            Store32(entry + 12, address);
    }
})

// Notes whether a weapon belongs to a player; in some kinds of games also which player had the flag or ball last.
//   In:  r3 object {+352 flags, +364 who has it}
//   Out: r3 as it came, or the address of the line that was changed
// (name unconfirmed)
H3_REPLACE_INT(8235CC78, weapon_update_owner_flags, {
    const uint32_t object = ctx.r3.u32;
    constexpr uint32_t kModeOffset = 0x13D4C;
    GuestFrame frame(ctx, base, 16);
    const uint32_t header = ObjectEntry(ctx, object), data = Load32(header + 12);
    // Does somebody have it, and is that a player's body?
    const bool isOfPlayer = Load8(data + 353) != 0 && Load32(Data(ctx, Load32(data + 364)) + 380) != kNone;
    Store8(data + 352, isOfPlayer ? Load8(data + 352) | 2 : Load8(data + 352) & 0xFD);
    // Type 2 is a weapon, so bit 2, which is 4. And only a weapon that matters to the game, like the flag
    if ((ShiftBit(Load8(header + 3)) & 4) == 0 || (Load16(data + 372) >> 6 & 1) == 0)
        return ctx.r3.u32;
    // Is one of the ten kinds of multiplayer games played?
    const int32_t mode = int32_t(Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kModeOffset));
    if (mode < 1 || mode > 10 || Load32(kGameEngines + uint32_t(mode) * 4) == 0)
        return ctx.r3.u32;
    // Find its line in the list of things that matter
    const uint32_t line = Call(ctx, base, rules_find_object, object), owner = Load32(line + 8);
    if (owner != kNone)
        Store32(line + 12, Load32(Data(ctx, owner) + 380));
    return line;
})

namespace
{
    // Of a stick that is pushed nearly all the way, take 1 or -1
    double SnapToFull(double pushed)
    {
        constexpr uint32_t kSnapThreshold = 0x820009D0;  // 0.92
        const double zero = Real(kZero), full = pushed == zero ? 0.0 : pushed < zero ? -1.0 : 1.0;
        return Single(ppc::Fsel(Single(std::fabs(pushed) - Real(kSnapThreshold)), full, pushed));
    }
}

// Works out what a biped wants to do in this tick, for the physics that moves it: how fast forward or back, how fast to the side, how quickly it
// gets there.
//   In:  r3 the result (358 bytes) {+8 its body, +12 flags: 4 may not crouch, 16 keeps its speed, +236 where the stick is pushed, forward and
//          to the side, +340 the speeds}; r4 the biped's values from before; r5 1 to stay as it is; r6 1 to walk slowly; r7 kept for later; f1 kept
//          for later; f2 how far it crouches, 0 to 1
//   Out: r3 = address + 92, from copying
// (name unconfirmed)
H3_REPLACE_INT(820E6E60, object_motion_state_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t state = ctx.r3.u32, source = ctx.r4.u32, staysAsIs = ctx.r5.u32, walksSlowly = ctx.r6.u32, forLater = ctx.r7.u32;
    constexpr uint32_t kMayNotCrouch = 4, kKeepsSpeed = 16;
    GuestFrame frame(ctx, base, 80);
    const double laterReal = ctx.f1.f64, howCrouched = ctx.f2.f64;
    // Copy where it is, how it moves, and so on
    Copy(state + 84, source + 36, 8);
    Call(ctx, base, memory_copy, state + 92, source + 44, 52);
    Copy(state + 144, source + 108, 12);
    const double zero = Real(kZero), one = Real(kOne);
    StoreFloat(state + 156, laterReal);
    StoreFloat(state + 172, zero);
    Store8(state + 176, forLater);
    Copy(state + 160, state + 260, 12);
    // And flag that the state is new
    Store8(state + 4, 1);
    const uint32_t flags = Load32(state + 12);
    const double crouched = (flags & kMayNotCrouch) != 0 ? zero : howCrouched;
    if ((Load32(Load32(state + 8)) >> 2 & 1) == 0 || True(staysAsIs))
    {
        // Nobody controls it: as fast as you like, so only the physics counts
        if ((flags & (kKeepsSpeed | kMayNotCrouch)) == 0)
            StoreFloat(state + 352, Real(kLargest));
        return ctx.r3.u32;
    }
    // Where the stick is pushed. In a corner the two together can be longer than 1
    double forward = Real(state + 236), toSide = Real(state + 240);
    const double squared = Single(toSide * toSide + Single(forward * forward));
    if (squared > one)
    {
        const double scale = Single(one / Single(std::sqrt(squared)));
        forward = Single(scale * forward);
        toSide = Single(scale * toSide);
    }
    // The original turns the 1 or -1 on the stack from a whole number into a real one. The second one stays there
    const auto Sign = [&](double pushed) { return uint64_t(int64_t(pushed == zero ? 0 : pushed < zero ? -1 : 1)); };
    Store64(frame.Address(0), Sign(toSide));
    forward = SnapToFull(forward);
    toSide = SnapToFull(toSide);
    // The game's globals have a speed for each direction, for running and for crouching. Take what is between the two, by how far it crouches
    const uint32_t speeds = Load32(Load32(kGameGlobalsTag) + 348);
    const double upright = Single(one - crouched);
    const auto Between = [&](uint32_t running, uint32_t crouching) {
        return Single(Real(speeds + running) * upright + Single(Real(speeds + crouching) * crouched));
    };
    const bool goesForward = forward > zero;
    StoreFloat(state + 340, goesForward ? Between(4, 20) : Between(8, 24));
    StoreFloat(state + 348, zero);
    StoreFloat(state + 344, Between(12, 28));
    StoreFloat(state + 352, Between(16, 32));
    StoreFloat(state + 356, Real(speeds + 36));
    if (True(walksSlowly))
    {
        // Walking slowly has its own speed, and never goes backward or to the side
        StoreFloat(state + 340, goesForward ? Real(speeds) : zero);
        StoreFloat(state + 344, zero);
    }
    // And times how far the stick is pushed
    const double speedForward = Real(state + 340), speedToSide = Real(state + 344);
    StoreFloat(state + 340, Single(speedForward * forward));
    StoreFloat(state + 344, Single(speedToSide * toSide));
    Copy(state + 160, state + 284, 12);
    return ctx.r3.u32;
})

// Remembers what a biped stands on: a piece of the level or an object, where it touches, and how steep that is.
//   In:  r3 biped {+1098 to +1159 the result}; r4 cursor over its contacts {+8 group, +10 number}
//   Out: r3 as it came, or the address of the direction
// (name unconfirmed)
H3_REPLACE_INT(8210D7C8, biped_remember_ground_contact, {
    constexpr uint32_t kFallbackVector = 0x8203AAE4;  // (0, 0, 1): up
    const uint32_t object = ctx.r3.u32, event = ctx.r4.u32;
    const uint32_t data = Data(ctx, object);
    const uint32_t index = Load32(data + 160);
    // It has no body in the physics
    if (index == kNone || ((Load32(data + 172) >> 9) & 1) || Load16(event + 8) == 0xFFFF)
        return object;
    // Find the contact (68 bytes each) in its group (72 bytes each)
    const uint32_t element = Load32(Load32(kPhysicsBodies) + 68) + (index & 0xFFFF) * 144;
    // Does the event name a contact that is really there?
    const int32_t group = LoadS16(event + 8), entryIndex = LoadS16(event + 10);
    if (group < 0 || group >= int32_t(Load32(element + 36)) || entryIndex < 0)
        return object;
    const uint32_t groupAt = Load32(element + 32) + uint32_t(group) * 72;
    if (entryIndex >= int32_t(Load32(groupAt + 4)))
        return object;
    const uint32_t entry = Load32(groupAt) + uint32_t(entryIndex) * 68;
    if (entry == 0)
        return object;
    // Which node of the object is it about, and which other object?
    const uint16_t node = uint16_t(int16_t(int8_t(Load8(entry + 67))));
    const uint32_t handle = Load32(entry);
    bool applied = false;
    if (handle != kNone)
    {
        // The upper 3 bits say what it is: 1 and 3 are pieces of the level
        const uint32_t kind = handle >> 29, low = handle & 0xFFFF;
        if (kind == 1 || kind == 3)
        {
            // Which piece it is, and of which part of the level
            Store32(data + 1112, kind == 3 ? low : kNone);
            Store32(data + 1104, kind == 3 ? (handle >> 16) & 0x1FFF : low);
            Store32(data + 1116, kNone);
            Store32(data + 1120, kNone);
            // And with which part of its body it stands there
            Store16(data + 1098, node);
            Store16(data + 1110, 0xFFFF);
            Store16(data + 1108, 0xFFFF);
            applied = true;
        }
    }
    // Otherwise an object, but only one that others can stand on
    if (!applied)
    {
        const uint32_t other = Load32(entry + 20);
        if (other != kNone && ((Load32(Data(ctx, other) + 4) >> 22) & 1))
        {
            Store32(data + 1112, kNone);
            Store32(data + 1116, other);
            Store32(data + 1104, kNone);
            Store32(data + 1120, kNone);
            Store16(data + 1098, node);
            Store16(data + 1108, 0xFFFF);
            Store16(data + 1110, 0xFFFF);
        }
    }
    // Where, and the direction away from the surface
    uint32_t point[3], vector[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        point[i] = Load32(entry + 24 + i * 4);
        vector[i] = Load32(entry + 36 + i * 4);
        Store32(data + 1148 + i * 4, point[i]);
    }
    for (uint32_t i = 0; i < 3; i++)
        Store32(data + 1136 + i * 4, vector[i]);
    // vector3d_normalize_with_fallback on the copied words (y first).
    float components[3];
    std::memcpy(components, vector, sizeof(components));
    const double x = components[0], y = components[1], z = components[2];
    // Make the direction one long: divide by its length, by Pythagoras
    double squared = Single(y * y);
    squared = Single(x * x + squared);
    squared = Single(z * z + squared);
    const double length = Single(std::sqrt(squared));
    // It has no length: straight up
    if (std::fabs(length) < Real(kAlmostNothing))
    {
        for (uint32_t i = 0; i < 3; i++)
            Store32(data + 1136 + i * 4, Load32(kFallbackVector + i * 4));
    }
    else
    {
        const double inverse = Single(Real(kOne) / length);
        double out[3] = { Single(x * inverse), Single(y * inverse), Single(z * inverse) };
        for (uint32_t i = 0; i < 3; i++)
            StoreFloat(data + 1136 + i * 4, out[i]);
    }
    // Flag 8: it stands on something
    Store16(data + 1096, uint16_t(Load16(data + 1096) | 8));
    for (uint32_t i = 0; i < 3; i++)
        Store32(data + 1124 + i * 4, point[i]);
    return data + 1136;
})

// Marks a resource of the GPU as used, and gives those back that its owner had before.
//   In:  r3 owner {+132 the new one, +144 the old ones, one bit each}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82178708, global_slot_mask_claim, {
    const uint32_t owner = ctx.r3.u32;
    // First the old ones: they are free again. There are seven words with one bit for each
    for (uint32_t i = 0; i < 28; i += 4)
        Store32(kTargetsInUse + i, Load32(kTargetsInUse + i) & ~Load32(owner + 144 + i));
    // Then the new one. >> 5 picks the word (32 bits in each), & 31 the bit
    const int32_t bit = int32_t(Load32(owner + 132));
    const uint32_t word = kTargetsInUse + uint32_t(bit >> 5) * 4;
    Store32(word, Load32(word) | (1u << (uint32_t(bit) & 31)));
    return owner;
})

// Adds how far an animation moves its object to a sum, by how strongly the animation counts.
//   In:  r3 animation {+52, +62, +69 whether it plays, +80 how strongly, +164 movement}; r5 sum {+16}; f1 factor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82110730, impulse_accumulate_scaled, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t source = ctx.r3.u32, out = ctx.r5.u32;
    // It doesn't move anything
    if ((Load16(source + 130) & 2) == 0)
        return source;
    // Or it doesn't play
    if (Load8(source + 69) == 0 || Load32(source + 52) == kNone || Load16(source + 62) >= 0x8000)
        return source;
    // How far it moves in this step: the direction, times how much
    const double factor = Single(Real(source + 80) * ctx.f1.f64);
    const double dx = Single(factor * Real(source + 164));
    const double dy = Single(Real(source + 168) * factor);
    const double dz = Single(Real(source + 172) * factor);
    const double x = Real(out + 16), y = Real(out + 20), z = Real(out + 24);
    // Add it to the place
    StoreFloat(out + 16, Single(x + dx));
    StoreFloat(out + 20, Single(y + dy));
    StoreFloat(out + 24, Single(z + dz));
    return source;
})

// Looks for something among the parts of a dead body: the first part whose number isn't 0.
//   In:  r3 object {+276 flag 4 dead, +326 and +328 its parts (8 bytes each)}; r4 where to put the number, or 0
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_INT(82562D28, object_get_first_marked_entry, {
    const uint32_t out = ctx.r4.u32;
    const uint32_t data = Data(ctx, ctx.r3.u32);
    bool found = false;
    uint16_t value = 0xFFFF;
    if ((Load32(data + 276) >> 2) & 1)
    {
        value = 32767;
        const int32_t count = int32_t(uint32_t(int32_t(LoadS16(data + 326))) >> 3);
        const uint32_t entries = data + uint32_t(int32_t(LoadS16(data + 328)));
        for (int32_t i = 0; i < count; i++)
        {
            // The lower 12 bits are the number
            const uint32_t bits = Load16(entries + uint32_t(i) * 8 + 4) & 0xFFF;
            if (bits != 0)
            {
                found = true;
                value = uint16_t(bits);
                break;
            }
        }
    }
    // Give the number out, if somebody wants it: -1 = none
    if (out != 0)
    {
        Store16(out, found ? value : uint16_t(0xFFFF));
    }
    return found ? 1u : 0u;
})

// Sets an object's health and shield to full: how much "full" is, and 1 (all of it) for both.
//   In:  r3 object {+240 full health, +244 full shield, +248 and +252 how much of them is left}; r4 and r5 where other numbers for full health
//          and shield are, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(823362D8, object_set_damage_reals, {
    const uint32_t object = ctx.r3.u32, health = ctx.r4.u32, shield = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Data(ctx, object), info = Call(ctx, base, object_get_damage_info, object);
    const double zero = Real(kZero), one = Real(kOne);
    // The definition says how much is full, unless the caller gives its own numbers. Without an entry about damage both are 0
    const double fullHealth = health != 0 ? Real(health) : info != 0 ? Real(info + 40) : zero;
    const double fullShield = shield != 0 ? Real(shield) : info != 0 ? Real(info + 124) : zero;
    StoreFloat(data + 240, fullHealth);
    StoreFloat(data + 244, fullShield);
    // What an object doesn't have can't be left of it
    StoreFloat(data + 248, fullHealth > zero ? one : zero);
    StoreFloat(data + 252, fullShield > zero ? one : zero);
    return info;
})

namespace
{
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;  // 3.0625

    // How fast an object moves, squared: that saves a square root. In the order of the original, because of the
    // rounding
    double VelocitySquared(uint32_t data)
    {
        // By Pythagoras, in the original's order. Without the root it is as good for comparing
        double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = Single(y * y);
        sum = Single(x * x + sum);
        return Single(z * z + sum);
    }
}

// Sets a weapon's barrel back: it isn't firing, and hasn't fired.
//   In:  r3 weapon {+436 the barrels, 52 bytes each}; r4 which barrel
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(8234E840, weapon_barrel_reset, {
    const uint32_t weapon = ctx.r3.u32, barrel = ctx.r4.u32;
    const uint32_t data = Data(ctx, weapon), at = data + Signed16(barrel) * 52;
    // It does nothing now, and does it since 0 ticks
    Store8(at + 436, 0);
    Store16(at + 442, 0);
    Store8(at + 437, 0);
    // Some kinds of barrels stay asked to fire
    if ((Load32(Load32(DefinitionTag(data) + 1120) + Signed16(barrel) * 308) >> 11 & 1) != 0)
        return weapon;
    return Call(ctx, base, weapon_barrel_ask_for_shot, weapon, barrel, 0);
})

// A character leaves the ground: ends its landing, if it is still busy with that.
//   In:  r3 biped {+358 where its record is}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82382F48, motor_ground_leave, {
    const uint32_t object = ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    const uint32_t record = data + uint32_t(int32_t(LoadS16(data + 358)));
    // It does nothing
    if (Load16(record + 32) == 0xFFFF)
        return object;
    Store16(record + 32, 0xFFFF);
    Store8(record + 34, 0);
    Store8(record + 35, 0);
    StoreFloat(data + 1684, Real(kZero));
    return object;
})

// Counts how long a vehicle has been lying still without all of its wheels on the ground: somebody may have to turn it over.
//   In:  r3 address of the counter; r4 vehicle {+120 how it moves, +1104 which wheels touch, one bit each}; r6 1 when that doesn't matter; f1
//          how much it is driven
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82366898, object_update_still_ticks, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t counter = ctx.r3.u32, vehicle = ctx.r4.u32, doesNotMatter = ctx.r6.u32;
    const uint32_t data = Data(ctx, vehicle);
    // How much is it driven, no matter in which direction?
    const double driven = ctx.f1.f64 < Real(kZero) ? -ctx.f1.f64 : ctx.f1.f64;
    uint32_t ticks = 0;
    if (!(driven > Real(kRealThousandth)) || True(doesNotMatter))
    {
        // (1 << count) - 1 has a bit for each of its wheels
        const uint32_t allWheels = ShiftBit(Load32(DefinitionTag(data) + 976)) - 1;
        // All wheels touch, or it moves: begin again with 0. 254 is as far as a byte should count
        if (Load16(data + 1104) != allWheels && !(VelocitySquared(data) > Real(kRealStillSpeedSquared)))
            ticks = std::min(Load8(counter) + 1u, 254u);
    }
    Store8(counter, ticks);
    return counter;
})

namespace
{
    using namespace cseries::vectors;
}

// Slows a vehicle that falls on its side: only the part of its movement that doesn't go up or down as seen from itself.
//   In:  r3 vehicle {+108 which way is up for it, +1104 which wheels touch, one bit each}; r4 direction; r5 the movement, which is changed; f1
//          how much is left, 0 to 1
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(823665F0, object_damp_velocity_against_normal, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t vehicle = ctx.r3.u32, direction = ctx.r4.u32, movement = ctx.r5.u32;
    const uint32_t data = Data(ctx, vehicle);
    const int32_t wheels = int32_t(Load32(DefinitionTag(data) + 976));
    const double zero = Real(kZero), left = ctx.f1.f64;
    if (wheels <= 0 || !(left > zero))
        return vehicle;
    // How many wheels are in the air? At least half of them have to be
    const uint32_t touching = Load16(data + 1104);
    uint32_t touches = 0;
    int32_t inTheAir = 0;
    for (int32_t i = 0; i < wheels; i++)
    {
        touches = ShiftBit(uint32_t(i)) & touching;
        if (touches == 0)
            inTheAir++;
    }
    if (inTheAir <= wheels >> 1)
        return touches;
    // How much does the movement go in that direction? Below 0 it goes the other way
    const Vector it = ReadVector(movement), wanted = ReadVector(direction), up = ReadVector(data + 108);
    const double along = Single(wanted.x * it.x + Single(wanted.y * it.y + Single(wanted.z * it.z)));
    if (!(along < zero))
        return touches;
    // Take the movement apart: the part along the vehicle's own up stays, and the rest gets smaller
    const Vector kept = {Single(up.x * along), Single(up.y * along), Single(up.z * along)};
    const auto Slowed = [&](double whole, double part) { return Single(Single(Single(whole - part) * left) + part); };
    WriteVector(movement, {Slowed(it.x, kept.x), Slowed(it.y, kept.y), Slowed(it.z, kept.z)});
    return touches;
})

// Notes whether a vehicle boosts now (bit 16 of +1096). While it must, it goes straight ahead, whatever the stick says.
//   In:  r3 vehicle {+392 what the driver presses, +496 where the driver steers, +992 and +996 the boost, see unit_get_boost}; r4 1
//        to go straight ahead in any case
//   Out: r3 = 1 when it set the direction back, else 0
// (name unconfirmed)
H3_REPLACE_INT(820F0D58, unit_update_boosting_flag, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kResetVector = 0x8203AACC;  // (1, 0, 0): forward
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const uint32_t tag = DefinitionTag(data);
    const bool forced = (ctx.r4.u32 & 0xFF) != 0 || (Load32(data + 392) & 0x800) != 0;
    // 0xFFEF is all bits except this one
    const uint16_t flags = uint16_t(Load16(data + 1096) & 0xFFEF);
    Store16(data + 1096, flags);
    // Its definition doesn't allow it
    if (((Load32(tag + 248) >> 28) & 1) == 0)
        return 0;
    if (!forced && !(Real(data + 992) > Real(kZero)))
        return 0;
    const bool above = Real(data + 992) > Real(data + 996);
    Store16(data + 1096, above ? uint16_t(flags | 16) : flags);
    if (!forced)
        return 0;
    // (1, 0, 0) is straight ahead
    Copy(data + 496, kResetVector, 12);
    return 1;
})
