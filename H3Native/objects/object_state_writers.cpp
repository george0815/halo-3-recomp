// Functions that change an object: wake it, throw it away when there are too many, make others forget it, set flags, fill
// in values from its definition; and some about how bipeds move and vehicles lie still.
//
// Each object has a short header (16 bytes, with flags at +2) and its data. These versions keep what they want to change in
// "stores", and it is written at the end. When a value that was just changed is read again, that goes through "memory",
// which knows the changes.
//
// "Slot" in some names is a barrel of a weapon: a weapon's data has 52 bytes for each from +388 on.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;
    using h3::native::cseries::StoreOverlay;
    using objects::kNone;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::LoadS16;

    constexpr uint32_t kTlsRecyclingGroups = 240;  // "recycling_group", 20-byte elements
    constexpr uint32_t kTlsObjectScripting = 300;  // "object scripting"
    constexpr uint32_t kTlsObjectGlobals = 176;    // "object globals"
    constexpr uint32_t kTlsObjectNameList = 560;   // "object name list"
    constexpr uint32_t kTlsGameGlobals = 128;      // +16 game mode (2 multiplayer)
    constexpr uint32_t kTlsLoopingSounds = 4;      // "object looping sounds" data array
    constexpr uint32_t kScenario = 0x827CFF08;  // the level's definition (the "scenario")
    constexpr uint32_t kRealZero = 0x8202251C;     // 0x82020000 + 8700 + 800
    constexpr uint32_t kRealOne = 0x820221FC;      // 0x82020000 + 8700

    // A longer list can't be right (it may go round in a circle): then the original function handles it
    constexpr uint32_t kMaxChain = 4096;

    // The object's header (objects data array element) and data.
    uint32_t Header(const PPCContext& ctx, uint32_t object) { return objects::ObjectHeader(ctx, object); }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return objects::ObjectData(ctx, object); }

    // The object's definition tag (guest address, no checks).
    uint32_t DefinitionTag(uint32_t data) { return objects::RawTagAddress(Load32(data)); }

    // For the check: also compare these bytes, in case we have forgotten a store
    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // A group of objects that are used again when there are too many: how many there are (+2), and the first one (+4)
    uint32_t RecyclingGroup(const PPCContext& ctx, uint32_t group)
    {
        return Load32(objects::TlsSlot(ctx, kTlsRecyclingGroups) + 68) + (group & 0xFFFF) * 20;
    }

    // Object data: +292 recycling group, +296 next member of that group.
    constexpr uint32_t kRecyclingGroup = 292;
    constexpr uint32_t kRecyclingNext = 296;
}

// Wakes an object, and all those it is attached to: an object at rest isn't updated until something happens to it.
//   In:  r3 object
//   Out: r3 = the object when it was awake already, else NONE
// (name unconfirmed)
H3_REPLACE_STORES(820E2C20, object_wake, {
    uint32_t object = ctx.r3.u32;
    // Flag 2 of the header is "awake"
    if (Load8(Header(ctx, object) + 2) & 2)
        return object;
    if (object == kNone)
        return object;
    StoreOverlay memory(stores);
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        // Too many: they must be going round in a circle
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t header = Header(ctx, object);
        Watch(stores, run, header, 4);
        memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 2));
        // On to what it is attached to
        object = memory.Load32(memory.Load32(header + 12) + 16);
    }
    return kNone;
})

// Moves an object from one recycling group to another. Such a group holds things that lie about, such as dropped
// weapons; when it gets too large, the game takes some away.
//   In:  r3 object; r4 the member before it in the old group, or NONE; r5 old group, or NONE; r6 new group, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82362D08, object_recycling_group_move, {
    uint32_t object = ctx.r3.u32, previous = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t data = Data(ctx, object);
    Watch(stores, run, data + kRecyclingGroup, 8);
    // Take it out: what pointed at it now points at the next one, and there is one member less
    if (from != kNone)
    {
        uint32_t group = RecyclingGroup(ctx, from);
        Watch(stores, run, group, 8);
        uint32_t next = memory.Load32(data + kRecyclingNext);
        if (previous == kNone)
            memory.Store32(group + 4, next);
        else
            memory.Store32(Data(ctx, previous) + kRecyclingNext, next);
        memory.Store16(group + 2, uint16_t(memory.Load16(group + 2) - 1));
        memory.Store32(data + kRecyclingGroup, kNone);
        memory.Store32(data + kRecyclingNext, kNone);
    }
    // Put it in front of the new group's list, and count it
    if (to != kNone)
    {
        uint32_t group = RecyclingGroup(ctx, to);
        Watch(stores, run, group, 8);
        uint16_t count = uint16_t(memory.Load16(group + 2) + 1);
        uint32_t first = memory.Load32(group + 4);
        // The object is the first one now, and the old first one comes after it
        memory.Store32(group + 4, object);
        memory.Store16(group + 2, count);
        memory.Store32(data + kRecyclingGroup, to);
        memory.Store32(data + kRecyclingNext, first);
    }
    return object;
})

namespace
{
    // Takes an object out of such a group. (The code of object_recycling_group_remove)
    std::optional<uint32_t> RecyclingGroupRemove(StoreOverlay& memory, const PPCContext& ctx, GuestStores& stores, Run run, uint32_t object)
    {
        uint32_t groupIndex = memory.Load32(Data(ctx, object) + kRecyclingGroup);
        // It is in no group
        if (groupIndex == kNone)
            return object;
        uint32_t group = RecyclingGroup(ctx, groupIndex);
        uint32_t member = memory.Load32(group + 4);
        uint32_t previous = kNone;
        // Look for it in the group's list, and remember the one before
        for (uint32_t steps = 0; member != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t data = Data(ctx, member);
            uint32_t next = memory.Load32(data + kRecyclingNext);
            // Take it out, as in object_recycling_group_move
            if (member == object)
            {
                Watch(stores, run, group, 8);
                Watch(stores, run, data + kRecyclingGroup, 8);
                // The one before it now points to the one after it; without one before, the group itself does
                if (previous == kNone)
                    memory.Store32(group + 4, next);
                else
                    memory.Store32(Data(ctx, previous) + kRecyclingNext, memory.Load32(data + kRecyclingNext));
                memory.Store16(group + 2, uint16_t(memory.Load16(group + 2) - 1));
                // It belongs to no group any more
                memory.Store32(data + kRecyclingGroup, kNone);
                memory.Store32(data + kRecyclingNext, kNone);
                break;
            }
            previous = member;
            member = next;
        }
        return object;
    }
}

// Takes an object out of its recycling group. See RecyclingGroupRemove above.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82112298, object_recycling_group_remove, {
    StoreOverlay memory(stores);
    return RecyclingGroupRemove(memory, ctx, stores, run, ctx.r3.u32);
})

// Says that an object may be thrown away after some time (a dropped weapon, a dead body), or that it may not any
// more.
//   In:  r3 object {+282 flags: 1 never, 2 in the list, 4 counted; +284 next in the list; +288 until when it has to
//        stay}; r4 1 or 0; r5 ticks it has to stay
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820FCAA0, object_recycling_candidate_set, {
    constexpr uint32_t kTlsGameTime = 188;
    uint32_t object = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t elements = memory.Load32(memory.Load32(tls + objects::kTlsObjects) + 68);
    // << 4 multiplies by 16, the size of a header
    uint32_t header = elements + ((object << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    uint32_t globals = memory.Load32(tls + kTlsObjectGlobals);
    // It may be thrown away: put it in front of the list, unless it is there already
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        uint8_t flags = memory.Load8(data + 282);
        if ((flags & 2) == 0 && (flags & 1) == 0)
        {
            memory.Store32(data + 284, memory.Load32(globals + 8));
            memory.Store32(globals + 8, object);
            memory.Store8(data + 282, memory.Load8(data + 282) | 2);
            uint8_t headerFlags = memory.Load8(header + 2);
            // Count only those that are really in the world
            if ((headerFlags & 1) != 0 && (headerFlags & 0x80) == 0 && (memory.Load8(data + 282) & 4) == 0)
            {
                memory.Store32(globals + 4, memory.Load32(globals + 4) + 1);
                memory.Store8(data + 282, memory.Load8(data + 282) | 4);
            }
            memory.Store32(data + 292, kNone);
            memory.Store32(data + 296, kNone);
        }
        // Keep the later one of the two times
        int32_t current = int32_t(memory.Load32(data + 288));
        int32_t until = int32_t(memory.Load32(memory.Load32(tls + kTlsGameTime) + 12) + ctx.r5.u32);
        memory.Store32(data + 288, uint32_t(current > until ? current : until));
        return object;
    }
    // It may not. It isn't in the list, so there is nothing to do
    if ((memory.Load8(data + 282) & 2) == 0)
        return object;
    uint32_t link = globals + 8;
    // Find what points at it, and let that point at the next one
    for (uint32_t steps = 0; memory.Load32(link) != object; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t other = memory.Load32(elements + ((memory.Load32(link) << 4) & 0x000FFFF0) + 12);
        link = other + 284;
    }
    memory.Store32(link, memory.Load32(data + 284));
    memory.Store32(data + 284, kNone);
    // Count one less. 251 is all bits except 4, and 253 all except 2
    if ((memory.Load8(data + 282) & 4) != 0)
    {
        memory.Store32(globals + 4, memory.Load32(globals + 4) - 1);
        memory.Store8(data + 282, memory.Load8(data + 282) & 251);
    }
    memory.Store8(data + 282, memory.Load8(data + 282) & 253);
    return RecyclingGroupRemove(memory, ctx, stores, run, object);
})

// An object is about to be deleted. A biped forgets it, if it holds on to it or stands on it.
//   In:  r3 biped {+1098 to +1123 what it stands on, +1218 how it is supported, +1232 what it holds on to}; r4 the other
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(82110EE8, biped_forget_object, {
    uint32_t other = ctx.r4.u32;
    uint32_t data = Data(ctx, ctx.r3.u32);
    Watch(stores, run, data + 1096, 28);
    Watch(stores, run, data + 1232, 4);
    if (Load8(data + 1218) == 6 && Load32(data + 1232) == other)
        stores.Store32(data + 1232, kNone);
    // It doesn't stand on that one
    if (Load32(data + 1116) != other)
        return ctx.r3.u32;
    // It does: now it stands on nothing
    stores.Store16(data + 1098, 0xFFFF);
    stores.Store32(data + 1104, kNone);
    stores.Store16(data + 1108, 0xFFFF);
    stores.Store16(data + 1110, 0xFFFF);
    stores.Store32(data + 1112, kNone);
    stores.Store32(data + 1116, kNone);
    stores.Store32(data + 1120, kNone);
    stores.Store32(data + 1100, kNone);
    return ctx.r3.u32;
})

// Sets or clears a flag of an object. A dead one never has it.
//   In:  r3 object; r4 1 to set it, 0 to clear it
//   Out: r3 as it came
// (name unconfirmed; we don't know yet what the flag means)
H3_REPLACE_STORES(820D3CE0, object_set_flag_364, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    // Dead
    if ((Load32(data + 276) >> 2) & 1)
        set = false;
    uint16_t flags = Load16(data + 364);
    stores.Store16(data + 364, set ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// Sets or clears flag 1 of a weapon's barrel.
//   In:  r3 weapon; r4 which barrel, or -1; r5 1 to set it, 0 to clear it
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8234D358, weapon_barrel_set_flag_1, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    // No barrel
    if (slot == -1)
        return ctx.r3.u32;
    // Where the barrel's flags are: 52 bytes for each barrel, from +440 on
    uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52) + 440;
    // Change only this flag
    uint16_t flags = Load16(at);
    stores.Store16(at, (ctx.r5.u32 & 0xFF) ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// Clears flag 0x40 of a weapon's barrel, unless the barrel is in state 1.
//   In:  r3 weapon; r4 which barrel, 0 or 1
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8234D3B8, weapon_barrel_clear_flag_40, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    if (slot < 0 || slot >= 2)
        return ctx.r3.u32;
    uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52);
    if (Load8(at + 437) == 1)
        return ctx.r3.u32;
    // 0xFFBF is all bits except this one
    stores.Store16(at + 440, uint16_t(Load16(at + 440) & 0xFFBF));
    return ctx.r3.u32;
})

// An object is about to be deleted. A turret forgets it.
//   In:  r3 vehicle {+1112 the object}; r4 object
//   Out: r3 = what kind of vehicle it is (see vehicles/vehicle_definitions.cpp)
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(820EDCE8, vehicle_forget_object, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t entry = DefinitionTag(data) + 784;
    uint32_t type = 11;
    // The definition has ten lists; only the one of its own kind isn't empty
    for (uint32_t i = 0; i < 10; i++, entry += 12)
        if (Load32(entry) != 0)
        {
            type = i;
            break;
        }
    // Only for a turret (5), if it holds an object now and that is the one
    if (type == 5 && ((Load16(data + 1096) >> 7) & 1) && Load32(data + 1112) == ctx.r4.u32)
    {
        Watch(stores, run, data + 1112, 4);
        stores.Store32(data + 1112, kNone);
    }
    return type;
})

// Sets flag 8 of an object when more than half of what touches it belongs to the same group as itself.
//   In:  r3 object {+164 group, +172 flags}; r4 lists of what touches it
//   Out: r3 as it came
// (name unconfirmed; the purpose is a guess)
H3_REPLACE_STORES(820F30F8, object_update_shared_reference_flag, {
    uint32_t data = Data(ctx, ctx.r3.u32), list = ctx.r4.u32;
    uint32_t flags = Load32(data + 172);
    // It has to have flag 2 or 4
    if (!((flags >> 1) & 1) && !((flags >> 2) & 1))
        return ctx.r3.u32;
    uint32_t reference = Load32(data + 164);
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
    int32_t total = int32_t(Load32(counts + 72) + Load32(counts + 60));
    // Half or less
    if (int32_t(matches * 2) <= total)
        return ctx.r3.u32;
    stores.Store32(data + 172, Load32(data + 172) | 8);
    return ctx.r3.u32;
})

// Makes the scripts forget an object. They have room for 32.
//   In:  r3 object, or NONE
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820FCCF8, object_scripting_forget, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return object;
    uint32_t data = Data(ctx, object);
    // The flag says whether they know it at all
    if (!((Load32(data + 172) >> 11) & 1))
        return object;
    uint32_t at = objects::TlsSlot(ctx, kTlsObjectScripting) + 640;
    Watch(stores, run, at, 128);
    for (uint32_t i = 0; i < 32; i++, at += 4)
        if (Load32(at) == object)
            stores.Store32(at, kNone);
    // All bits except this one
    stores.Store32(data + 172, Load32(data + 172) & ~0x800u);
    return object;
})

// Takes away an object's name. The level gives names to some objects, so that scripts can find them.
//   In:  r3 object {+156 number of its name, or -1}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820FCA20, object_name_forget, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    // It has none
    if (Load16(data + 156) == 0xFFFF)
        return object;
    uint32_t scenario = Load32(kScenario);
    // Now it has none. The level's list of names has to forget the object, too
    stores.Store16(data + 156, 0xFFFF);
    if (int32_t(Load32(scenario + 176)) <= 0)
        return object;
    uint32_t names = objects::TlsSlot(ctx, kTlsObjectNameList);
    // The list says for each name which object has it
    for (int32_t i = 0; i < int32_t(Load32(scenario + 176)); i = int16_t(i + 1))
        if (Load32(names + uint32_t(i) * 4) == object)
            stores.Store32(names + uint32_t(i) * 4, kNone);
    return object;
})

// Makes the campaign's list of a level's own objects forget one.
//   In:  r3 object {+22 its place in the level's list, or -1}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(823208C8, object_type_slot_forget, {
    // Multiplayer (2) doesn't have such a list
    if (Load32(objects::TlsSlot(ctx, kTlsGameGlobals) + 16) == 2)
        return ctx.r3.u32;
    uint32_t data = Data(ctx, ctx.r3.u32);
    int32_t slot = LoadS16(data + 22);
    if (slot == -1)
        return ctx.r3.u32;
    int32_t type = objects::LoadS8(data + 154);
    uint32_t globals = objects::TlsSlot(ctx, kTlsObjectGlobals);
    // Each type has its own part of the list. +588 is 147 words
    uint32_t first = Load32(globals + uint32_t(type + 147) * 4);
    if (first == kNone)
        return ctx.r3.u32;
    // +644 is 161 words
    stores.Store32(globals + (uint32_t(slot) + first + 161) * 4, kNone);
    return ctx.r3.u32;
})

// Chooses which variant of its model an object has ("major" or "minor" grunt, for example).
//   In:  r3 object {+186 the answer}; r4 the variant's name, or 0 for the usual one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8231BDA0, object_set_model_variant_index, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    uint32_t name = ctx.r4.u32;
    if (name == 0)
        name = Load32(definition + 48);
    uint32_t model = Load32(definition + 64);
    // 255 is NONE
    uint8_t index = 0xFF;
    if (model != kNone)
    {
        uint32_t tag = objects::RawTagAddress(model);
        int32_t count = int32_t(Load32(tag + 100));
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
    stores.Store8(data + 186, index);
    return ctx.r3.u32;
})

// An object that the level's maker has placed: copies a flag from its tag. We don't know yet what the flag means.
//   In:  r3 object
//   Out: r3 as it came
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(8231FF40, object_base_place, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    if (int32_t(Load32(definition + 160)) <= 0)
        return ctx.r3.u32;
    uint8_t flags = Load8(data + 187);
    bool set = (Load32(Load32(definition + 164)) >> 3) & 1;
    // 0xFB is all bits except 4
    stores.Store8(data + 187, set ? uint8_t(flags | 4) : uint8_t(flags & 0xFB));
    return ctx.r3.u32;
})

// Sets a value of an object from its definition; which of two depends on one of its flags.
//   In:  r3 object
//   Out: r3 as it came
// (name unconfirmed; we don't know yet what the value is)
H3_REPLACE_STORES(82342748, object_reset_real_448, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    uint32_t source = ((Load32(data + 4) >> 3) & 1) ? definition + 568 : definition + 556;
    stores.Store32(data + 448, objects::FloatRegisterBits(Load32(source)));
    return ctx.r3.u32;
})

// Sets a value of a weapon's barrel to 1, if the definition uses it: probably how far it has cooled down or
// recovered.
//   In:  r3 weapon; r4 which barrel; r5 has to be the same as a flag of the definition's
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82350348, weapon_barrel_reset_recovery, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = Data(ctx, ctx.r3.u32);
    // The barrel's definition (308 bytes each)
    uint32_t entry = Load32(DefinitionTag(data) + 1120) + uint32_t(slot * 308);
    double zero = objects::LoadFloat(kRealZero);
    // It doesn't have this at all
    if (!(double(objects::LoadFloat(entry + 220)) > zero))
        return ctx.r3.u32;
    // Only at the time that the definition says: with the shot, or without
    bool bit = (Load32(entry) >> 4) & 1;
    bool flag = (ctx.r5.u32 & 0xFF) != 0;
    if (bit != flag)
        return ctx.r3.u32;
    stores.Store32(data + uint32_t(slot * 52) + 456, objects::FloatRegisterBits(Load32(kRealOne)));
    return ctx.r3.u32;
})

// Sets how many rounds a weapon has: in it, and in reserve.
//   In:  r3 weapon {+570 in reserve, +574 loaded}; r5 loaded; r6 both together
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8234B418, weapon_magazine_set_rounds, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    // It has no magazine: a sword, say
    if (int32_t(Load32(definition + 1092)) <= 0)
        return ctx.r3.u32;
    uint32_t block = Load32(definition + 1096);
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
    stores.Store16(data + 574, low > int16_t(limit) ? limit : uint16_t(low));
    limit = Load16(block + 12);
    stores.Store16(data + 570, span > int16_t(limit) ? limit : uint16_t(span));
    return ctx.r3.u32;
})

// Chooses which of two animation graphs (sets of animations) the arms of an object's model use.
//   In:  r3 object {+1022 where the record is}; r4 1 for the second one
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82353218, object_set_model_state_tags, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 1022)));
    uint32_t model = objects::RawTagAddress(Load32(DefinitionTag(data) + 64));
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
    uint32_t value = Load32(objects::RawTagAddress(tag) + 32);
    stores.Store32(record, tag);
    stores.Store32(record + 4, value);
    stores.Store32(record + 8, Load32(model + 236));
    return ctx.r3.u32;
})

namespace
{
    // Clears a flag of a looping sound that belongs to an object. (The code of object_looping_sound_clear_flag)
    uint32_t LoopingSoundClearFlag(GuestStores& stores, const PPCContext& ctx, uint32_t object, uint32_t sound)
    {
        uint32_t data = 0;
        // The object has to exist
        uint32_t header = h3::native::cseries::DatumTryAndGet(objects::TlsSlot(ctx, objects::kTlsObjects), object);
        if (header != 0 && objects::ShiftBit(Load8(header + 3)) != 0)
            data = Load32(header + 12);
        if (Load8(objects::TlsSlot(ctx, kTlsLoopingSounds) + 41) == 0 || data == 0)
            return data;
        // It has no animations
        if (Load16(Data(ctx, object) + 336) == 0xFFFF)
            return data;
        uint32_t record = data + uint32_t(int32_t(LoadS16(data + 336)));
        if (record == 0)
            return data;
        uint32_t kind = Load32(record + 116);
        constexpr uint32_t kSoundArray = 0x827D1F0C;  // the looping sounds, 192 bytes each
        constexpr uint32_t kDescriptors = 0x8279D458;  // the three mixing boards, 300 bytes each; see types/mixing_boards.h
        uint32_t handle = Load32(Load32(Load32(kSoundArray) + 68) + (sound & 0xFFFF) * 192 + 12);
        // A table says where the wanted channel is in this kind of animation state
        if (kind > 2)
            return data;
        uint32_t descriptor = kind * 300 + kDescriptors;
        if (descriptor == 0 || int32_t(Load32(descriptor + 56)) <= 0)
            return data;
        uint32_t entry = Load32(descriptor + 52) + record + 176;
        // It plays something else
        if (entry == 0 || Load32(entry + 64) != handle)
            return data;
        // 0xFB is all bits except 4
        stores.Store8(entry + 91, uint8_t(Load8(entry + 91) & 0xFB));
        return data;
    }
}

// Tells an object's animation that a sound that belongs to it has ended. See LoopingSoundClearFlag above.
//   In:  r3 object; r4 sound
//   Out: r3 = address of the object's data, or 0
// (name unconfirmed)
H3_REPLACE_STORES(82200008, object_looping_sound_clear_flag, {
    return LoopingSoundClearFlag(stores, ctx, ctx.r3.u32, ctx.r4.u32);
})

// The same, and also takes the sound out of a list of 32 that belong to objects.
//   In:  r3 object, or NONE; r4 sound
//   Out: r3 = address of the object's data, or 0; or as it came
// (name unconfirmed)
H3_REPLACE_STORES(82200110, object_looping_sound_release, {
    uint32_t sp = ctx.r1.u32, frame = sp - 96, sound = ctx.r4.u32;
    // The original leaves its registers on the stack; so do we
    stores.Store32(sp - 8, uint32_t(ctx.lr));
    stores.Store64(sp - 16, ctx.r31.u64);
    stores.Store32(frame, sp);
    uint32_t result = ctx.r3.u32;
    if (ctx.r3.u32 != kNone)
    {
        stores.Store32(frame - 8, 0x82200130);
        stores.Store32(frame - 96, frame);
        result = LoopingSoundClearFlag(stores, ctx, ctx.r3.u32, sound);
    }
    uint32_t slot = objects::TlsSlot(ctx, 448);
    // Find it, and empty its place
    for (uint32_t i = 0; i < 32; i++, slot += 16)
    {
        if (Load32(slot + 8) == sound)
        {
            stores.Store32(slot + 8, kNone);
            break;
        }
    }
    return result;
})

// After a saved game was loaded, objects' data can be at another address than before. This sets the addresses
// right.
//   In:  r3 where the data is now
//   Out: r3 = 0, or as it came
// (name unconfirmed)
H3_REPLACE_STORES(82317548, objects_pool_connect, {
    uint32_t pool = ctx.r3.u32;
    uint32_t tls = Load32(ctx.r13.u32);
    stores.Store32(tls + 8, pool);
    uint32_t array = Load32(tls + objects::kTlsObjects);
    // There are no objects
    if (array == 0 || Load8(array + 41) == 0)
        return pool;
    int32_t end = int32_t(Load32(array + 56));
    uint32_t elements = Load32(array + 68), size = Load32(array + 36);
    for (int32_t index = 0; index < end; index++)
    {
        // Is there an object with this number? >> 5 picks the word (32 bits in each), & 31 the bit
        uint32_t word = Load32(Load32(array + 72) + uint32_t(index >> 5) * 4);
        if (!((word >> (uint32_t(index) & 31)) & 1))
            continue;
        uint32_t header = elements + size * uint32_t(index);
        if (pool == 0)
        {
            stores.Store32(header + 12, 0);
            continue;
        }
        // Each header also knows its data's place counted from the start
        uint32_t offset = Load32(header + 8);
        uint32_t address = offset != 0 ? offset + pool : 0;
        if (Load32(header + 12) != address)
            stores.Store32(header + 12, address);
    }
    return 0;
})

// Notes whether a weapon belongs to a player; in some kinds of games also which player had the flag or ball last.
//   In:  r3 object {+352 flags, +364 who has it}
//   Out: r3 as it came, or the address of the line that was changed
// (name unconfirmed)
H3_REPLACE_STORES(8235CC78, weapon_update_owner_flags, {
    constexpr uint32_t kTlsSlot100 = 100;
    constexpr uint32_t kModeOffset = 0x13D4C, kCountOffset = 0x13D50, kEntriesOffset = 0x13D54;
    constexpr uint32_t kModeTable = 0x827C5F00;  // the kinds of multiplayer games: for each, where its functions are
    uint32_t object = ctx.r3.u32;
    uint32_t header = Header(ctx, object), data = Load32(header + 12);
    bool linked = false;
    if (Load8(data + 353) != 0)
        linked = Load32(Data(ctx, Load32(data + 364)) + 380) != kNone;
    uint8_t flags = Load8(data + 352);
    stores.Store8(data + 352, linked ? uint8_t(flags | 2) : uint8_t(flags & 253));
    // Type 2 is a weapon, so bit 2, which is 4
    uint32_t type = Load8(header + 3) & 63u;  // slw: 32-63 give 0
    if (type >= 32 || ((1u << type) & 4) == 0)
        return object;
    // Only a weapon that matters to the game, like the flag
    if (((Load16(data + 372) >> 6) & 1) == 0)
        return object;
    uint32_t table = objects::TlsSlot(ctx, kTlsSlot100);
    int32_t mode = int32_t(Load32(table + kModeOffset));
    // Is one of the ten kinds of multiplayer games played?
    if (mode < 1 || mode > 10 || Load32(kModeTable + uint32_t(mode) * 4) == 0)
        return object;
    int32_t count = int32_t(Load32(table + kCountOffset));
    uint32_t entry = 0;
    // Find its line in the list
    for (int32_t i = 0; i < count; i++)
        if (Load32(table + kEntriesOffset + uint32_t(i) * 16) == object)
            entry = table + kEntriesOffset + uint32_t(i) * 16;
    // There is none: the original does something odd then. Let it
    if (entry == 0)
        return std::nullopt;
    uint32_t other = Load32(entry + 8);
    if (other != kNone)
    {
        if (run == Run::Check)
            stores.Watch(entry + 12, 4);
        stores.Store32(entry + 12, Load32(Data(ctx, other) + 380));
    }
    return entry;
})

// Works out what a biped wants to do in this tick, for the physics that moves it: how fast forward or back, how fast
// to the side, how quickly it gets there.
//   In:  r3 the result (358 bytes); r4 the biped's values from before; r5 1 to stay as it is; r6 1 to walk slowly; r7
//        kept for later; f1 kept for later; f2 how far it crouches, 0 to 1
//   Out: r3 = address + 92, from copying
// (name unconfirmed)
H3_REPLACE_STORES(820E6E60, object_motion_state_update, {
    constexpr uint32_t kSnapThreshold = 0x820009D0;  // 0.92
    constexpr uint32_t kIdleReal = 0x82021694;       // 0x820221FC - 2920
    constexpr uint32_t kGameGlobals = 0x827CF604;  // the game's globals: values that count for the whole game
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32;
    uint8_t a = uint8_t(ctx.r5.u32), b = uint8_t(ctx.r6.u32), c = uint8_t(ctx.r7.u32);
    double x = ctx.f1.f64, y = ctx.f2.f64;
    // The two overlap: let the original function handle it
    if (state < source + 128 && source < state + 360)
        return std::nullopt;  // the copies would change what it reads
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    auto single = [](double value) { return objects::Single(value); };
    auto storeReal = [&](uint32_t address, double value) { stores.Store32(address, objects::SingleBits(value)); };
    if (run == Run::Check)
        stores.Watch(state + 4, 1);
    // Copy where it is, how it moves, and so on
    stores.Store32(state + 84, Load32(source + 36));
    stores.Store32(state + 88, Load32(source + 40));
    for (uint32_t i = 0; i < 52; i += 4)
        stores.Store32(state + 92 + i, Load32(source + 44 + i));
    uint32_t flags = Load32(state + 12);
    double zero = real(kRealZero), one = real(kRealOne);
    // Remember three old numbers before they are changed
    uint32_t saved0 = Load32(state + 260), saved1 = Load32(state + 264), saved2 = Load32(state + 268);
    stores.Store32(state + 144, Load32(source + 108));
    stores.Store32(state + 148, Load32(source + 112));
    storeReal(state + 156, single(x));
    storeReal(state + 172, zero);
    stores.Store8(state + 176, c);
    stores.Store32(state + 160, saved0);
    stores.Store32(state + 164, saved1);
    // And flag that the state is new
    stores.Store8(state + 4, 1);
    stores.Store32(state + 152, Load32(source + 116));
    stores.Store32(state + 168, saved2);
    // It isn't allowed to crouch
    if (flags & 4)
        y = zero;
    bool active = ((Load32(Load32(state + 8)) >> 2) & 1) != 0 && a == 0;
    // Nobody controls it: as fast as you like, so only the physics counts
    if (!active)
    {
        if ((flags & 16) == 0 && (flags & 4) == 0)
            stores.Store32(state + 352, Load32(kIdleReal));
        return state + 92;
    }
    // Where the stick is pushed: forward and to the side. In a corner the two together can be longer than 1
    double v0 = real(state + 236), v1 = real(state + 240);
    uint32_t g = Load32(Load32(kGameGlobals) + 348);
    double length2 = single(v0 * v0);
    length2 = single(v1 * v1 + length2);
    if (length2 > one)  // "Not a number" (NaN) has to go the same way here as on the console
    {
        double scale = single(one / single(std::sqrt(length2)));
        v0 = single(scale * v0);
        v1 = single(scale * v1);
    }
    double threshold = real(kSnapThreshold);
    // Almost 1 counts as 1
    auto snap = [&](double v) {
        double sign = v == zero ? 0.0 : (!(v < zero) ? 1.0 : -1.0);
        double distance = single(std::fabs(v) - threshold);
        return single(distance >= 0.0 ? sign : v);
    };
    double s0 = snap(v0), s1 = snap(v1);
    double rest = single(one - y);
    // Forward or backward? The game's globals have a speed for each, one for running and one for crouching
    bool positive = s0 > zero;  // "Not a number" (NaN) has to go the same way here as on the console
    double p = real(g + (positive ? 4 : 8)), q = real(g + (positive ? 20 : 24));
    // Between the two, by how far it crouches
    double out340 = single(p * rest + single(q * y));
    storeReal(state + 340, out340);
    storeReal(state + 348, zero);
    double out344 = single(real(g + 12) * rest + single(real(g + 28) * y));
    storeReal(state + 344, out344);
    storeReal(state + 352, single(real(g + 16) * rest + single(real(g + 32) * y)));
    stores.Store32(state + 356, Load32(g + 36));
    // Walking slowly: its own speed, and never backward or to the side
    if (b != 0)
    {
        out340 = positive ? real(g) : zero;
        storeReal(state + 340, out340);
        out344 = zero;
        storeReal(state + 344, out344);
    }
    // And times how far the stick is pushed
    storeReal(state + 340, single(out340 * s0));
    storeReal(state + 344, single(out344 * s1));
    stores.Store32(state + 160, Load32(state + 284));
    stores.Store32(state + 164, Load32(state + 288));
    stores.Store32(state + 168, Load32(state + 292));
    return state + 92;
})

// Remembers what a biped stands on: a piece of the level or an object, where it touches, and how steep that is.
//   In:  r3 biped {+1098 to +1159 the result}; r4 cursor over its contacts {+8 group, +10 number}
//   Out: r3 as it came, or the address of the direction
// (name unconfirmed)
H3_REPLACE_STORES(8210D7C8, biped_remember_ground_contact, {
    constexpr uint32_t kFrameEventArray = 0x828C425C;  // the physics bodies, 144 bytes each
    constexpr uint32_t kFallbackVector = 0x8203AAE4;  // (0, 0, 1): up
    constexpr uint32_t kEpsilon = 0x8202490C;          // 1e-4
    uint32_t object = ctx.r3.u32, event = ctx.r4.u32;
    uint32_t data = Data(ctx, object);
    uint32_t index = Load32(data + 160);
    // It has no body in the physics
    if (index == kNone || ((Load32(data + 172) >> 9) & 1) || Load16(event + 8) == 0xFFFF)
        return object;
    // Find the contact (68 bytes each) in its group (72 bytes each)
    uint32_t element = Load32(Load32(kFrameEventArray) + 68) + (index & 0xFFFF) * 144;
    // Does the event name a contact that is really there?
    int32_t group = LoadS16(event + 8), entryIndex = LoadS16(event + 10);
    if (group < 0 || group >= int32_t(Load32(element + 36)) || entryIndex < 0)
        return object;
    uint32_t groupAt = Load32(element + 32) + uint32_t(group) * 72;
    if (entryIndex >= int32_t(Load32(groupAt + 4)))
        return object;
    uint32_t entry = Load32(groupAt) + uint32_t(entryIndex) * 68;
    if (entry == 0)
        return object;
    // Which node of the object is it about, and which other object?
    uint16_t node = uint16_t(int16_t(int8_t(Load8(entry + 67))));
    uint32_t handle = Load32(entry);
    bool applied = false;
    if (handle != kNone)
    {
        // The upper 3 bits say what it is: 1 and 3 are pieces of the level
        uint32_t kind = handle >> 29, low = handle & 0xFFFF;
        if (kind == 1 || kind == 3)
        {
            // Which piece it is, and of which part of the level
            stores.Store32(data + 1112, kind == 3 ? low : kNone);
            stores.Store32(data + 1104, kind == 3 ? (handle >> 16) & 0x1FFF : low);
            stores.Store32(data + 1116, kNone);
            stores.Store32(data + 1120, kNone);
            // And with which part of its body it stands there
            stores.Store16(data + 1098, node);
            stores.Store16(data + 1110, 0xFFFF);
            stores.Store16(data + 1108, 0xFFFF);
            applied = true;
        }
    }
    // Otherwise an object, but only one that others can stand on
    if (!applied)
    {
        uint32_t other = Load32(entry + 20);
        if (other != kNone && ((Load32(Data(ctx, other) + 4) >> 22) & 1))
        {
            stores.Store32(data + 1112, kNone);
            stores.Store32(data + 1116, other);
            stores.Store32(data + 1104, kNone);
            stores.Store32(data + 1120, kNone);
            stores.Store16(data + 1098, node);
            stores.Store16(data + 1108, 0xFFFF);
            stores.Store16(data + 1110, 0xFFFF);
        }
    }
    // Where, and the direction away from the surface
    uint32_t point[3], vector[3];
    for (uint32_t i = 0; i < 3; i++)
    {
        point[i] = Load32(entry + 24 + i * 4);
        vector[i] = Load32(entry + 36 + i * 4);
        stores.Store32(data + 1148 + i * 4, point[i]);
    }
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(data + 1136 + i * 4, vector[i]);
    // vector3d_normalize_with_fallback on the copied words (y first).
    float components[3];
    std::memcpy(components, vector, sizeof(components));
    double x = components[0], y = components[1], z = components[2];
    // Make the direction one long: divide by its length, by Pythagoras
    double squared = objects::Single(y * y);
    squared = objects::Single(x * x + squared);
    squared = objects::Single(z * z + squared);
    double length = objects::Single(std::sqrt(squared));
    // It has no length: straight up
    if (std::fabs(length) < double(objects::LoadFloat(kEpsilon)))
    {
        for (uint32_t i = 0; i < 3; i++)
            stores.Store32(data + 1136 + i * 4, Load32(kFallbackVector + i * 4));
    }
    else
    {
        double inverse = objects::Single(double(objects::LoadFloat(kRealOne)) / length);
        double out[3] = { objects::Single(x * inverse), objects::Single(y * inverse), objects::Single(z * inverse) };
        if (std::isnan(length) || std::isnan(out[0]) || std::isnan(out[1]) || std::isnan(out[2]))
            return std::nullopt;
        for (uint32_t i = 0; i < 3; i++)
            stores.Store32(data + 1136 + i * 4, objects::SingleBits(out[i]));
    }
    // Flag 8: it stands on something
    stores.Store16(data + 1096, uint16_t(Load16(data + 1096) | 8));
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(data + 1124 + i * 4, point[i]);
    return data + 1136;
})

// Marks a resource of the GPU as used, and gives those back that its owner had before.
//   In:  r3 owner {+132 the new one, +144 the old ones, one bit each}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82178708, global_slot_mask_claim, {
    constexpr uint32_t kGlobalMask = 0x82832A68;  // which places are taken: a bit for each
    uint32_t owner = ctx.r3.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 28; i += 4)
        memory.Store32(kGlobalMask + i, memory.Load32(kGlobalMask + i) & ~memory.Load32(owner + 144 + i));
    // >> 5 picks the word (32 bits in each), & 31 the bit
    int32_t bit = int32_t(memory.Load32(owner + 132));
    uint32_t word = kGlobalMask + uint32_t(bit >> 5) * 4;
    memory.Store32(word, memory.Load32(word) | (1u << (uint32_t(bit) & 31)));
    return owner;
})

// Adds how far an animation moves its object to a sum, by how strongly the animation counts.
//   In:  r3 animation {+52, +62, +69 whether it plays, +80 how strongly, +164 movement}; r5 sum {+16}; f1 factor
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82110730, impulse_accumulate_scaled, {
    uint32_t source = ctx.r3.u32, out = ctx.r5.u32;
    // It doesn't move anything
    if ((Load16(source + 130) & 2) == 0)
        return source;
    // Or it doesn't play
    if (Load8(source + 69) == 0 || Load32(source + 52) == kNone || Load16(source + 62) >= 0x8000)
        return source;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    // How far it moves in this step: the direction, times how much
    double factor = objects::Single(real(source + 80) * ctx.f1.f64);
    double dx = objects::Single(factor * real(source + 164));
    double dy = objects::Single(real(source + 168) * factor);
    double dz = objects::Single(real(source + 172) * factor);
    double x = real(out + 16), y = real(out + 20), z = real(out + 24);
    // Add it to the place
    stores.Store32(out + 16, objects::SingleBits(objects::Single(x + dx)));
    stores.Store32(out + 20, objects::SingleBits(objects::Single(y + dy)));
    stores.Store32(out + 24, objects::SingleBits(objects::Single(z + dz)));
    return source;
})

// Looks for something among the parts of a dead body: the first part whose number isn't 0.
//   In:  r3 object {+276 flag 4 dead, +326 and +328 its parts (8 bytes each)}; r4 where to put the number, or 0
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(82562D28, object_get_first_marked_entry, {
    uint32_t out = ctx.r4.u32;
    uint32_t data = Data(ctx, ctx.r3.u32);
    bool found = false;
    uint16_t value = 0xFFFF;
    if ((Load32(data + 276) >> 2) & 1)
    {
        value = 32767;
        int32_t count = int32_t(uint32_t(int32_t(LoadS16(data + 326))) >> 3);
        uint32_t entries = data + uint32_t(int32_t(LoadS16(data + 328)));
        if (count > 0x8000)
            return std::nullopt;  // the original's s16 index would wrap
        for (int32_t i = 0; i < count; i++)
        {
            // The lower 12 bits are the number
            uint32_t bits = Load16(entries + uint32_t(i) * 8 + 4) & 0xFFF;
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
        if (run == Run::Check && out >= 0x10000)
            stores.Watch(out, 2);
        stores.Store16(out, found ? value : uint16_t(0xFFFF));
    }
    return found ? 1u : 0u;
})

// Sets an object's health and shield to full: how much "full" is, and 1 (all of it) for both.
//   In:  r3 object {+240 full health, +244 full shield, +248 health, +252 shield}; r4 and r5 addresses of other
//        values for full, or 0
//   Out: r3 = address of what the definition says about damage, or 0
// (name unconfirmed)
H3_REPLACE_STORES(823362D8, object_set_damage_reals, {
    uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    uint32_t data = Data(ctx, object);
    // From the definition to the model, and there to its first entry about damage
    uint32_t info = 0;
    if (object != kNone)
    {
        uint32_t reference = Load32(objects::RawTagAddress(Load32(data)) + 64);
        if (reference != kNone)
        {
            uint32_t tag = objects::RawTagAddress(reference);
            if (int32_t(Load32(tag + 136)) > 0)
                info = Load32(tag + 140);
        }
    }
    // No such entry: 0 for both
    uint32_t zeroBits = Load32(kRealZero), oneBits = Load32(kRealOne);
    uint32_t first = info != 0 ? Load32(info + 40) : zeroBits;
    uint32_t second = info != 0 ? Load32(info + 124) : zeroBits;
    // The caller can give its own numbers instead
    if (a != 0)
        first = Load32(a);
    if (b != 0)
        second = Load32(b);
    // Whether a number is above 0. "Not a number" (NaN) isn't. Without any health or shield, it has 0 of it
    auto positive = [](uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return double(f) > 0.0; };
    stores.Store32(data + 240, objects::FloatRegisterBits(first));
    stores.Store32(data + 244, objects::FloatRegisterBits(second));
    stores.Store32(data + 248, positive(first) ? oneBits : zeroBits);
    stores.Store32(data + 252, positive(second) ? oneBits : zeroBits);
    return info;
})

namespace
{
    constexpr uint32_t kRealThousandth = 0x8203AA78;  // 0.001
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;  // 3.0625

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // How fast an object moves, squared: that saves a square root. In the order of the original, because of the
    // rounding
    double VelocitySquared(uint32_t data)
    {
        // By Pythagoras, in the original's order. Without the root it is as good for comparing
        double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = objects::Single(y * y);
        sum = objects::Single(x * x + sum);
        return objects::Single(z * z + sum);
    }
}

// Sets a weapon's barrel back: it isn't firing, and hasn't fired.
//   In:  r3 weapon; r4 which barrel
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8234E840, weapon_barrel_reset, {
    uint32_t object = ctx.r3.u32;
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = Data(ctx, object);
    // A weapon keeps 52 bytes for each barrel, and its definition 308
    uint32_t at = data + uint32_t(slot * 52);
    uint32_t entries = Load32(DefinitionTag(data) + 1120);
    // It does nothing now, and does it since 0 ticks
    stores.Store8(at + 436, 0);
    stores.Store16(at + 442, 0);
    stores.Store8(at + 437, 0);
    // Some barrels keep their flag
    if ((Load32(entries + uint32_t(slot * 308)) >> 11) & 1)
        return object;
    if (slot == -1)
        return object;
    // Take the lowest bit of the flags away
    stores.Store16(at + 440, uint16_t(Load16(at + 440) & 0xFFFE));
    return object;
})

// A character leaves the ground: ends its landing, if it is still busy with that.
//   In:  r3 biped {+358 where its record is}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82382F48, motor_ground_leave, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 358)));
    // It does nothing
    if (Load16(record + 32) == 0xFFFF)
        return object;
    stores.Store16(record + 32, 0xFFFF);
    stores.Store8(record + 34, 0);
    stores.Store8(record + 35, 0);
    stores.Store32(data + 1684, objects::FloatRegisterBits(Load32(kRealZero)));
    return object;
})

// Counts how long a vehicle has been lying still without all of its wheels on the ground: somebody may have to turn
// it over.
//   In:  r3 address of the counter; r4 vehicle {+120 how it moves, +1104 which wheels touch, one bit each}; f1 how
//        much it is driven; r6 1 when that doesn't matter
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82366898, object_update_still_ticks, {
    uint32_t counter = ctx.r3.u32;
    uint32_t data = Data(ctx, ctx.r4.u32);
    double speed = ctx.f1.f64;
    // How much, no matter in which direction
    double magnitude = speed < Real(kRealZero) ? -speed : speed;
    bool moving = magnitude > Real(kRealThousandth);
    uint8_t value = 0;
    if (!moving || (ctx.r6.u32 & 0xFF) != 0)
    {
        // (1 << count) - 1 has a bit for each of its wheels
        uint32_t mask = objects::ShiftBit(Load32(DefinitionTag(data) + 976)) - 1;
        // All wheels touch, or it moves: begin again with 0. 254 is as far as a byte should count
        if (uint32_t(Load16(data + 1104)) != mask && !(VelocitySquared(data) > Real(kRealStillSpeedSquared)))
        {
            int32_t next = int32_t(Load8(counter)) + 1;
            value = uint8_t(next < 254 ? next : 254);
        }
    }
    Watch(stores, run, counter, 1);
    stores.Store8(counter, value);
    return counter;
})

// Slows a vehicle that falls on its side: only the part of its movement that doesn't go up or down as seen from
// itself.
//   In:  r3 vehicle {+108 which way is up for it, +1104 which wheels touch, one bit each}; r4 direction; r5 the
//        movement, which is changed; f1 how much is left, 0 to 1
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(823665F0, object_damp_velocity_against_normal, {
    uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    uint32_t data = Data(ctx, object);
    int32_t count = int32_t(Load32(DefinitionTag(data) + 976));
    // It has no wheels
    if (count <= 0)
        return object;
    double zero = Real(kRealZero), scale = ctx.f1.f64;
    if (!(scale > zero))
        return object;
    if (count > int32_t(kMaxChain))
        return std::nullopt;
    // One bit for each wheel: does it touch something?
    uint32_t flags = Load16(data + 1104);
    uint32_t r3 = 0;
    int32_t clear = 0;
    // How many wheels are in the air? At least half of them have to be
    for (int32_t i = 0; i < count; i++)
    {
        r3 = objects::ShiftBit(uint32_t(i)) & flags;
        if (r3 == 0)
            clear++;
    }
    if (clear <= (count >> 1))
        return r3;
    double b8 = Real(b + 8), b4 = Real(b + 4), b0 = Real(b + 0);
    // How much does the movement go in that direction? Below 0 it goes the other way
    double dot = objects::Single(Real(a + 8) * b8);
    dot = objects::Single(Real(a + 4) * b4 + dot);
    dot = objects::Single(Real(a + 0) * b0 + dot);
    if (!(dot < zero))
        return r3;
    // Take the movement apart: this part stays...
    double n0 = objects::Single(Real(data + 108) * dot);
    double n4 = objects::Single(Real(data + 112) * dot);
    double n8 = objects::Single(Real(data + 116) * dot);
    // ... and the rest gets smaller
    double t0 = objects::Single(objects::Single(b0 - n0) * scale);
    double t4 = objects::Single(objects::Single(b4 - n4) * scale);
    double t8 = objects::Single(objects::Single(b8 - n8) * scale);
    Watch(stores, run, b, 12);
    stores.Store32(b + 0, objects::SingleBits(t0 + n0));
    stores.Store32(b + 4, objects::SingleBits(t4 + n4));
    stores.Store32(b + 8, objects::SingleBits(t8 + n8));
    return r3;
})

// Notes whether a vehicle boosts now (bit 16 of +1096). While it must, it goes straight ahead, whatever the stick says.
//   In:  r3 vehicle {+392 what the driver presses, +496 where the driver steers, +992 and +996 the boost, see unit_get_boost}; r4 1
//        to go straight ahead in any case
//   Out: r3 = 1 when it set the direction back, else 0
// (name unconfirmed)
H3_REPLACE_STORES(820F0D58, unit_update_boosting_flag, {
    constexpr uint32_t kResetVector = 0x8203AACC;  // (1, 0, 0): forward
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t tag = DefinitionTag(data);
    bool forced = (ctx.r4.u32 & 0xFF) != 0 || (Load32(data + 392) & 0x800) != 0;
    // 0xFFEF is all bits except this one
    uint16_t flags = uint16_t(Load16(data + 1096) & 0xFFEF);
    stores.Store16(data + 1096, flags);
    // Its definition doesn't allow it
    if (((Load32(tag + 248) >> 28) & 1) == 0)
        return 0;
    if (!forced && !(Real(data + 992) > Real(kRealZero)))
        return 0;
    bool above = Real(data + 992) > Real(data + 996);
    stores.Store16(data + 1096, above ? uint16_t(flags | 16) : flags);
    if (!forced)
        return 0;
    // (1, 0, 0) is straight ahead
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(data + 496 + i, Load32(kResetVector + i));
    return 1;
})
