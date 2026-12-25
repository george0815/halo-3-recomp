// Ways to go through objects one by one (all of a type, all children of one, everybody in a vehicle, all areas an object is
// in), and some functions that give something about an object.
//
// A cursor ("iterator") is a small record of the caller's that remembers where one is. These versions keep what they want to
// change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>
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
    using objects::LoadS8;

    constexpr uint32_t kTlsGameTime = 188;  // +4 u16 ticks per second, +8 real seconds per tick
    // Unit types (biped, vehicle, giant) as an object type mask.
    constexpr uint32_t kUnitTypes = 4099;

    // Longest child / parent chain followed; past it the original runs.
    constexpr uint32_t kMaxChain = 4096;

    // An object's entry in the table of all objects: 16 bytes, with its type at +3 and the address of its data at +12
    uint32_t Header(const PPCContext& ctx, uint32_t object) { return objects::ObjectHeader(ctx, object); }
    // An object's data: where it is, how fast it moves, what it belongs to, and so on
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return objects::ObjectData(ctx, object); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // Where a part of the object's data begins, if a flag says that it is there
    std::optional<uint32_t> FlaggedBlock(const PPCContext& ctx, uint32_t object, int32_t adjust)
    {
        uint32_t data = Data(ctx, object);
        // It doesn't have any
        if (!((Load32(data + 4) >> 11) & 1))
            return std::nullopt;
        return data + uint32_t(int32_t(LoadS16(data + 318)) + int32_t(LoadS16(data + 320)) + adjust);
    }

    // On to the next one that is on the same object. "link" is where the handle of the next one is; "kind" says
    // which objects have such a list. Both cursors work like this, only the order of their stores is different
    uint32_t ChildListNext(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t iterator, uint32_t kind, uint32_t link,
        bool currentFirst)
    {
        uint32_t object = Load32(iterator);
        Watch(stores, run, iterator, 8);
        // Remember which one it is. The two originals do that at different moments
        if (currentFirst)
            stores.Store32(iterator + 4, object);
        if (object == kNone)
            return 0;
        if (!currentFirst)
            stores.Store32(iterator + 4, object);
        uint32_t data = Data(ctx, object);
        uint32_t next = kNone;
        // A creature of a swarm knows the next one
        if (Load32(data + 368) == kind)
        {
            uint32_t at = data + uint32_t(int32_t(LoadS16(data + 374)));
            if (at != 0)
                next = Load32(at + link);
        }
        stores.Store32(iterator, next);
        return data;
    }
}

// Gives the next object of certain types, with certain flags.
//   In:  r3 cursor {+0 the object's data, +4 types, one bit each, +8 flags, +16 which number is next, +20 the
//        object}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(82103118, object_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
    int32_t index = int32_t(Load32(iterator + 16));
    int32_t end = int32_t(Load32(array + 56));
    uint32_t header = Load32(array + 68) + (uint32_t(index) << 4);
    uint32_t found = 0;
    Watch(stores, run, iterator, 24);
    while (index < end)
    {
        // The first two bytes are the upper half of the object's handle. 0 means that nothing is in this place
        int32_t salt = int16_t(Load16(header));
        uint32_t handle = (uint32_t(salt) << 16) | uint32_t(index);
        index++;
        if (salt != 0)
        {
            uint32_t flags = Load32(iterator + 8);
            // All wanted flags, and one of the wanted types
            if ((Load8(header + 2) & flags) == flags && (objects::ShiftBit(Load8(header + 3)) & Load32(iterator + 4)) != 0)
            {
                found = Load32(header + 12);
                stores.Store32(iterator + 20, handle);
                break;
            }
        }
        header += 16;
    }
    // Remember where to go on, and what was found
    stores.Store32(iterator + 16, uint32_t(index));
    stores.Store32(iterator, found);
    return found != 0 ? 1u : 0u;
})

// Gives the next unit that is attached to something: who sits in a vehicle.
//   In:  r3 cursor {+4 the unit, +8 its seat, +12 where to go on}
//   Out: r3 = address of its data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(821031D8, unit_child_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t object = Load32(iterator + 12);
    if (object == kNone)
        return 0;
    Watch(stores, run, iterator + 4, 12);
    for (uint32_t steps = 0;; steps++)
    {
        // Too many: they must be going round in a circle
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t data = Data(ctx, object);
        int32_t type = LoadS8(data + 154);
        // Each one knows the next that is attached to the same
        uint32_t next = Load32(data + 8);
        stores.Store32(iterator + 12, next);
        // Leave out things such as weapons
        if (objects::ShiftBit(uint32_t(type)) & kUnitTypes)
        {
            stores.Store32(iterator + 4, object);
            stores.Store16(iterator + 8, Load16(data + 582));
            return data;
        }
        object = next;
        if (object == kNone)
            return 0;
    }
})

// Gives the next creature of an actor's swarm. See ChildListNext above.
//   In:  r3 cursor {+0 the next one, +4 the present one}
//   Out: r3 = address of its data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820D35E0, swarm_creature_iterator_next, {
    return ChildListNext(ctx, stores, run, ctx.r3.u32, 1, 4, true);
})

// The same by another list that the creatures have.
//   In:  r3 cursor {+0 the next one, +4 the present one}
//   Out: r3 = address of its data, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(82528238, creature_second_list_iterator_next, {
    return ChildListNext(ctx, stores, run, ctx.r3.u32, 0, 12, false);
})

// Gives where an object keeps its first set of 64 bits, one for each bone: which bones are needed at all.
//   In:  r3 object; r4 where to put the address
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_STORES(82164458, object_get_node_mask_first, {
    auto address = FlaggedBlock(ctx, ctx.r3.u32, -8);
    if (!address)
        return 0;
    stores.Store32(ctx.r4.u32, *address);
    return 1;
})

// Gives where an object keeps its second set of 64 bits, one for each bone.
//   In:  r3 object; r4 where to put the address
//   Out: r3 = 1, or 0 when it has none
// (name unconfirmed)
H3_REPLACE_STORES(8231BFF0, object_get_node_mask_second, {
    auto address = FlaggedBlock(ctx, ctx.r3.u32, -16);
    if (!address)
        return 0;
    stores.Store32(ctx.r4.u32, *address);
    return 1;
})

// Gives in which area of the level (BSP and cluster) an object is. For something attached to another object, that
// one's.
//   In:  r3 object; r4 where to put it (4 bytes)
//   Out: r3 = r4
// (name unconfirmed)
H3_REPLACE_STORES(820A94D0, object_get_root_location, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t root = kNone;
    // Go up to the object that is attached to nothing
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    // Each object knows its own area: two numbers of 16 bits
    uint32_t at = Data(ctx, root) + 28;
    StoreOverlay memory(stores);
    memory.Store16(out, memory.Load16(at));
    memory.Store16(out + 2, memory.Load16(at + 2));
    return out;
})

// Gives where an object keeps, for each part of its model (region), what it looks like: 10 bytes for each, in three
// lists.
//   In:  r3 object; r4 where to put how many; r5, r6 and r7 where to put the addresses of the three lists, or 0
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(8209F748, object_get_node_counts, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t count = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, block = ctx.r7.u32;
    StoreOverlay memory(stores);
    int32_t value = LoadS16(data + 318);
    memory.Store32(count, uint32_t(value));
    uint32_t base = data + uint32_t(int32_t(LoadS16(data + 320)));
    // The last 16 bytes can be the sets of bits for its bones
    if ((Load32(data + 4) >> 11) & 1)
        memory.Store32(count, uint32_t(value - 16));
    int32_t n = int32_t(memory.Load32(count));
    // Divides by 10, as the original does: by multiplying with a large number
    int32_t high = int32_t((int64_t(n) * 0x66666667) >> 32);
    int32_t tenth = (high >> 2) + int32_t(uint32_t(high >> 2) >> 31);
    memory.Store32(count, uint32_t(tenth));
    if (block != 0)
        memory.Store32(block, base);
    // 8 bytes for each in the first list, 1 in the second, 1 in the third
    if (a != 0)
        memory.Store32(a, memory.Load32(count) * 8 + base);
    if (b != 0)
        memory.Store32(b, memory.Load32(count) * 9 + base);
    return ctx.r3.u32;
})

// Gives whether a player's weapons in both hands are ready to be used, and whether it is a player at all.
//   In:  r3 unit; r4 where to put the first answer; r5 where to put the second
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(823556B0, unit_get_weapon_flags, {
    uint32_t object = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    stores.Store8(first, 0);
    stores.Store8(second, 0);
    uint32_t header = Header(ctx, object);
    // Not a unit, or no player
    if ((objects::ShiftBit(Load8(header + 3)) & kUnitTypes) == 0)
        return object;
    uint32_t data = Load32(header + 12);
    if (Load32(data + 380) == kNone)
        return object;
    // One of the four places for weapons: is there a weapon, and has it no ammunition left? (+608 is where they
    // are, that is 152 words)
    auto slotEmpty = [&](uint32_t offset, bool& held) {
        held = false;
        // Which weapon does it hold in this hand? -1: none
        int32_t slot = LoadS8(data + offset);
        if (slot == -1)
            return false;
        uint32_t weapon = Load32(data + uint32_t(slot + 152) * 4);
        if (weapon == kNone)
            return false;
        held = true;
        // Is there nothing left in the magazine?
        return LoadS16(Data(ctx, weapon) + 386) <= 0;
    };
    bool held;
    bool empty = slotEmpty(602, held);
    if (held)
        stores.Store8(first, empty ? 1 : 0);
    empty = slotEmpty(603, held);
    // The second hand can say no, too
    if (held && !empty)
        stores.Store8(first, 0);
    stores.Store8(second, 1);
    return object;
})

// Gives which animation an object uses instead of its own, if somebody has told it to.
//   In:  r3 object {+336 where its animation state is}; r4 and r5 where to put the two numbers
//   Out: r3 = 1, or 0 and twice NONE
// (name unconfirmed)
H3_REPLACE_STORES(820B38F0, object_get_attachment_pair, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    // The object's data says how far into it the animation state begins
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 336)));
    // Flag 0x40: there is such an animation
    if ((Load16(record + 128) >> 6) & 1)
    {
        uint32_t a = Load32(record + 132), b = Load32(record + 144);
        stores.Store32(ctx.r4.u32, a);
        stores.Store32(ctx.r5.u32, b);
        return 1;
    }
    // There is none
    stores.Store32(ctx.r4.u32, kNone);
    stores.Store32(ctx.r5.u32, kNone);
    return 0;
})

// Gives one of an object's points (a vehicle's wheel, say).
//   In:  r3 object {+330 and +332 where they are}; r4 which one, from 1 on; 0 is the usual point; r5 where to put
//        it
//   Out: r3 = 1, or 0 for the usual one or when there is no such point
// (name unconfirmed)
H3_REPLACE_STORES(821171B0, object_get_marker_point, {
    uint32_t data = Data(ctx, ctx.r3.u32), out = ctx.r5.u32;
    int32_t index = ctx.r4.s32;
    uint32_t source;
    uint32_t result = 0;
    if (index == 0)
        source = 0x8203AC94;  // white: the color when there is none
    else
    {
        uint32_t bytes = uint32_t(int32_t(LoadS16(data + 330)));
        uint32_t block = uint32_t(int32_t(LoadS16(data + 332))) + data;
        // Divides by 12, the size of a point, as the original does. The list is there twice (now, and a tick ago):
        // take the second one
        uint32_t high = uint32_t((uint64_t(bytes) * 0xAAAAAAABull) >> 32);
        int32_t count = int32_t(high >> 3) >> 1;  // nonnegative: srawi / addze adds nothing
        int32_t entry = index - 1;
        if (entry < 0 || entry >= count)
            return 0;
        source = uint32_t(count + entry) * 12 + block;
        result = 1;
    }
    StoreOverlay memory(stores);
    // Read all three numbers before writing: the two places could be the same
    uint32_t a = memory.Load32(source), b = memory.Load32(source + 4), c = memory.Load32(source + 8);
    memory.Store32(out, a);
    memory.Store32(out + 4, b);
    memory.Store32(out + 8, c);
    return result;
})

// Gives which player sits in or on an object.
//   In:  r3 object {+12 the first one attached to it, +664 its driver}; r4 where to put the player's body, or 0; r5
//        1 when only the driver counts
//   Out: r3 = the player, or NONE
// (name unconfirmed)
H3_REPLACE_STORES(820B48C8, object_find_player_inside, {
    uint32_t data = Data(ctx, ctx.r3.u32), out = ctx.r4.u32;
    bool trackedOnly = (ctx.r5.u32 & 0xFF) != 0;
    // Nobody yet
    if (out != 0)
        stores.Store32(out, kNone);
    // +12 is the first thing that is attached; +664 is the driver
    uint32_t child = Load32(data + 12);
    uint32_t tracked = Load32(data + 664);
    for (uint32_t steps = 0; child != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t childData = Data(ctx, child);
        // Only bipeds (type 0)
        if (Load8(childData + 154) == 0)
        {
            // It isn't the driver
            bool skip = trackedOnly && !(tracked == child && tracked != kNone);
            if (Load32(childData + 380) != kNone && !skip)
            {
                if (out != 0)
                    stores.Store32(out, child);
                return Load32(childData + 380);
            }
        }
        child = Load32(childData + 8);
    }
    return kNone;
})

// Gives a time of a biped that is in state 6 (it holds on to something, probably).
//   In:  r3 biped {+1218 state, +1332 ticks}; r4 where to put it
//   Out: r3 = 1, or 0 when there is none
// (name unconfirmed)
H3_REPLACE_STORES(821084B8, object_get_scaled_timer_seconds, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if (Load8(data + 1218) != 6)
        return 0;
    int32_t ticks = int32_t(Load32(data + 1332));
    if (ticks == 0)
        return 0;
    constexpr uint32_t kScale = 0x8202B10C;  // 0.15
    // Ticks times seconds per tick, and times 0.15
    double seconds = double(objects::LoadFloat(objects::TlsSlot(ctx, kTlsGameTime) + 8));
    double value = objects::Single(seconds * double(float(double(ticks))));
    value = objects::Single(value * double(objects::LoadFloat(kScale)));
    stores.Store32(ctx.r4.u32, objects::SingleBits(value));
    return 1;
})

// Whether a dead character is in the air: for at least 0.18 seconds, and attached to nothing.
//   In:  r3 object {+358 where its record is}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82389EA0, motor_dead_is_airborne, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if ((Load32(data + 172) >> 9) & 1)
        return 0;
    constexpr uint32_t kFactor = 0x82035D3C;  // 0.18
    constexpr uint32_t kHalf = 0x82022DC0;  // 0.5
    int32_t value = LoadS8(data + uint32_t(int32_t(LoadS16(data + 358))) + 12);
    int32_t ticks = LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4);
    double ticksReal = double(float(double(ticks)));
    // Seconds times ticks per second, plus a half to round to the nearest
    double threshold = objects::Single(ticksReal * double(objects::LoadFloat(kFactor)) + double(objects::LoadFloat(kHalf)));
    if (value < objects::TruncateToInt32(threshold))
        return 0;
    return Load32(data + 16) == kNone ? 1u : 0u;
})

namespace
{
    // How much memory for objects is left
    uint32_t ObjectPoolFreeBytes(const PPCContext& ctx)
    {
        uint32_t pool = objects::TlsSlot(ctx, 8);
        uint32_t offset = Load32(pool + 56);
        // Nothing is in it: all of it is free
        if (offset == 0)
            // Its size without what lies between its start and the end of the last piece
            return Load32(pool + 40);
        uint32_t top = offset + pool;
        uint32_t first = Load32(pool + 48);
        uint32_t bottom = first != 0 ? first + pool : 0;
        return Load32(pool + 40) - (Load32(top) - bottom + top);
    }

    // A value from the object's list of values: the first of a certain kind (0x2001), or NONE. No value when the list
    // can't be right
    std::optional<uint32_t> PropertyFind2001(uint32_t owner)
    {
        int32_t count = int32_t(Load32(owner + 80));
        if (count >= 0x10000)
            return std::nullopt;
        uint32_t list = Load32(owner + 76);
        for (int32_t i = 0; i < count; i++)
            // Each entry has a number that says what it is; 0x2001 is "belongs to this object of the game"
            if (Load32(list + uint32_t(i) * 16) == 0x2001)
            {
                uint32_t value = Load32(list + uint32_t(i) * 16 + 12);
                return value != 0 ? value : kNone;
            }
        return kNone;
    }
}

// Tells whether the room for objects gets scarce, so that the game has to throw some away.
//   In:  r3 where to put the answer: 1 little memory, 2 few numbers left, 4 many things that may go, 8 very little
//        left
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(82363A60, objects_memory_get_pressure_flags, {
    uint32_t out = ctx.r3.u32;
    stores.Store32(out, 0);
    int32_t free = int32_t(ObjectPoolFreeBytes(ctx));
    uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
    int32_t globalsCount = int32_t(Load32(objects::TlsSlot(ctx, 176) + 4));
    constexpr uint32_t kLowFree = 0x8279DC2C;  // less free memory than this is little
    constexpr uint32_t kCriticalFree = 0x8279DC28;  // less free memory than this is urgent
    // There can only be so many objects at once
    int32_t left = int32_t(Load32(array + 32) - Load32(array + 56));
    uint32_t flags = free < int32_t(Load32(kLowFree)) ? 1u : 0u;
    stores.Store32(out, flags);
    flags = left < 102 ? flags | 2 : flags & ~2u;
    stores.Store32(out, flags);
    flags = globalsCount > 120 ? flags | 4 : flags & ~4u;
    stores.Store32(out, flags);
    // Now it is urgent
    bool critical = free < int32_t(Load32(kCriticalFree)) || left < 51;
    flags = critical ? flags | 8 : flags & ~8u;
    stores.Store32(out, flags);
    return out;
})

// For two things that touch in the physics, of which one is a light thing (a projectile or scenery): gives a flag of
// the other one's body.
//   In:  r3 and r4 the two; r5 where to put the flag
//   Out: r3 = 1, or 0 when it isn't such a pair
// (name unconfirmed)
H3_REPLACE_STORES(822626A0, object_havok_component_get_flag_9, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Not a body
    if (Load8(b + 24) != 2)
        return 0;
    // To which physics body of the game does it belong?
    auto first = PropertyFind2001(uint32_t(int32_t(LoadS8(b + 16))) + b);
    if (!first)
        return std::nullopt;
    if (*first == kNone)
        return 0;
    constexpr uint32_t kHavokComponents = 0x828C425C;  // the physics bodies, 144 bytes each
    uint32_t elements = Load32(Load32(kHavokComponents) + 68);
    uint32_t object = Load32(elements + (*first & 0xFFFF) * 144 + 8);
    // 7391 is the bits of all other types of objects
    if (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 7391)
        return 0;
    // The property says which physics body belongs to it
    auto second = PropertyFind2001(uint32_t(int32_t(LoadS8(a + 16))) + a);
    if (!second)
        return std::nullopt;
    if (*second == kNone)
        return 0;
    // A body has 144 bytes, with its flags at +4
    uint32_t flags = Load32(elements + (*second & 0xFFFF) * 144 + 4);
    stores.Store8(ctx.r5.u32, uint8_t((flags >> 9) & 1));
    return 1;
})

// Gives the next contact of an object: a place where something touches it.
//   In:  r3 cursor {+0 1 for all, 0 to leave some out, +4 object, +8 group, +10 number}
//   Out: r3 as it came; the group is out of range at the end
// (name unconfirmed)
H3_REPLACE_STORES(820E7880, object_contact_iterator_next, {
    constexpr uint32_t kFrameEventArray = 0x828C425C;  // the physics bodies, 144 bytes each
    uint32_t iterator = ctx.r3.u32;
    uint32_t data = Data(ctx, Load32(iterator + 4));
    uint32_t elements = Load32(Load32(kFrameEventArray) + 68);
    Watch(stores, run, iterator + 8, 4);
    int32_t group = LoadS16(iterator + 8);
    int32_t entry = LoadS16(iterator + 10);
    for (uint32_t steps = 0;; steps++)
    {
        // Can't be right: let the original function handle it
        if (steps > kMaxChain * 16)
            return std::nullopt;
        entry = int16_t(entry + 1);
        stores.Store16(iterator + 10, uint16_t(entry));
        uint32_t index = Load32(data + 160);
        // It has no body in the physics
        if (index == kNone)
            return iterator;
        uint32_t element = elements + (index & 0xFFFF) * 144;
        if (group < 0 || group >= int32_t(Load32(element + 36)))
            return iterator;
        uint32_t groupAt = Load32(element + 32) + uint32_t(group) * 72;
        if (entry >= 0 && entry < int32_t(Load32(groupAt + 4)))
        {
            // All are wanted
            if (Load8(iterator) != 0)
                return iterator;
            uint32_t at = Load32(groupAt) + uint32_t(entry) * 68;
            // Flag 2: one that doesn't really touch
            if (((Load16(at + 62) >> 1) & 1) == 0)
                return iterator;
            continue;
        }
        // The end of this group: on to the next
        stores.Store16(iterator + 10, 0xFFFF);
        stores.Store16(iterator + 8, uint16_t(group + 1));
        entry = -1;
        group = int16_t(group + 1);
    }
})

// Gives the next unit in a vehicle, and also those in the turrets that are attached to it.
//   In:  r3 cursor {+0 the vehicle, +4 which part it is at, +8 where to go on, +12, +16 and +20 the result: in what
//        the unit sits, the unit, its seat}
//   Out: r3 = 1, or 0 at the end
// (name unconfirmed)
H3_REPLACE_STORES(820A1D78, object_passenger_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t root = Load32(iterator), current = Load32(iterator + 4);
    uint32_t cursor = Load32(iterator + 8);
    Watch(stores, run, iterator + 4, 20);
    // kUnitTypes is the bits of all unit types
    auto isUnit = [&](uint32_t data) { return (objects::ShiftBit(uint32_t(int32_t(LoadS8(data + 154)))) & kUnitTypes) != 0; };
    // The holder's remaining children: stores +8 per child looked at.
    // Looks for the next unit in the present part
    auto scan = [&]() -> std::optional<bool> {
        for (uint32_t steps = 0; cursor != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t object = cursor, data = Data(ctx, object);
            // Note the one after it first, so that the next search goes on there
            cursor = Load32(data + 8);
            stores.Store32(iterator + 8, cursor);
            // Is this one a unit? Then tell the caller about it, about its seat, and about what it sits in
            if (isUnit(data))
            {
                stores.Store32(iterator + 16, object);
                stores.Store16(iterator + 20, Load16(data + 582));
                stores.Store32(iterator + 12, Load32(data + 16));
                return true;
            }
        }
        return false;
    };
    // The next holder from child on (a unit with +4 bit 26), stored to +4 with its first child as the new +8. Finds
    // the next part: a unit with flag 26, such as a turret
    auto nextHolder = [&](uint32_t child) -> bool {
        for (uint32_t steps = 0; child != kNone; steps++)
        {
            if (steps > kMaxChain)
                return false;
            uint32_t data = Data(ctx, child);
            if (isUnit(data) && ((Load32(data + 4) >> 26) & 1))
                break;
            child = Load32(data + 8);
        }
        // This is the present part now...
        current = child;
        stores.Store32(iterator + 4, current);
        if (current != kNone)
        {
            // ... and the search goes on with the first object that is attached to it
            cursor = Load32(Data(ctx, current) + 12);
            stores.Store32(iterator + 8, cursor);
        }
        return true;
    };
    // First the vehicle itself, then its parts
    if (root == current)
    {
        auto found = scan();
        if (!found)
            return std::nullopt;
        if (*found)
            return 1u;
        if (!nextHolder(Load32(Data(ctx, root) + 12)))
            return std::nullopt;
        if (root == current)
            return 0u;
    }
    // One part after the other
    for (uint32_t steps = 0; current != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        // Is there another unit in this one?
        auto found = scan();
        if (!found)
            return std::nullopt;
        if (*found)
            return 1u;
        // No: go on to the next part
        if (!nextHolder(Load32(Data(ctx, current) + 8)))
            return std::nullopt;
    }
    return 0u;
})

namespace
{
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    constexpr uint32_t kRealTwo = 0x820242D8;  // 2.0
    constexpr uint32_t kRealOne = 0x820221FC;  // 1.0
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealOneAndQuarter = 0x8202B210;  // 1.25
    constexpr uint32_t kRealSettleSeconds = 0x820271B8;  // 0.45
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;  // 3.0625

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // Seconds times ticks per second, plus a half to round to the nearest
    int32_t SecondsToTicks(const PPCContext& ctx, double seconds)
    {
        int32_t ticks = LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4);
        double ticksReal = double(float(double(ticks)));
        // Seconds times ticks per second, plus a half to round to the nearest
        return objects::TruncateToInt32(objects::Single(ticksReal * seconds + Real(kRealHalf)));
    }
}

// Whether an object died less than 2 seconds ago.
//   In:  r3 object {+276 flag 4 dead, +358 where its record is}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82389F80, object_timer_running_under_two_seconds, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if (((Load32(data + 276) >> 2) & 1) == 0)
        return 0;
    uint32_t start = Load32(data + uint32_t(int32_t(LoadS16(data + 358))) + 20);
    // The time isn't known
    if (start == kNone)
        return 0;
    int32_t elapsed = int32_t(Load32(objects::TlsSlot(ctx, kTlsGameTime) + 12) - start);
    return elapsed < SecondsToTicks(ctx, Real(kRealTwo)) ? 1u : 0u;
})

// Gives how sure it is that a vehicle has turned over and lies still: it grows from 0 to 1 while it lies.
//   In:  r3 address of a counter of ticks (see object_update_still_ticks); r4 vehicle
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(82366998, object_get_still_fraction, {
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTime);
    int32_t count = Load8(ctx.r3.u32);
    uint32_t data = Data(ctx, ctx.r4.u32);
    double settle = Real(kRealSettleSeconds);
    double zero = Real(kRealZero);
    // Not for the first 0.45 seconds
    if (count <= SecondsToTicks(ctx, settle))
        return float(zero);
    if (!(Real(data + 684) == zero))
    {
        // It has to be slow; by Pythagoras, compared as squares
        double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = objects::Single(y * y);
        sum = objects::Single(x * x + sum);
        sum = objects::Single(z * z + sum);
        if (!(sum < Real(kRealStillSpeedSquared)))
            return float(zero);
    }
    // From then on it takes 0.8 seconds (1.25 is 1 / 0.8)
    double elapsed = objects::Single(Real(time + 8) * double(float(double(count))) - settle);
    double fraction = objects::Single(elapsed * Real(kRealOneAndQuarter));
    if (fraction > zero && fraction >= Real(kRealOne))
        return float(Real(kRealOne));
    if (!(fraction > zero))
        return float(zero);
    return float(fraction);
})

// Begins to go through the areas of the level (clusters) that an object is in: a large one can be in several.
//   In:  r3 cursor {+0 which list, +4 where to go on}; r4 object
//   Out: r3 = the first area, or -1
// (name unconfirmed)
H3_REPLACE_STORES(82116480, object_cluster_reference_iterator_new, {
    uint32_t iterator = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t root = kNone;
    // Go up to the object that is attached to nothing
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    uint32_t rootData = Data(ctx, root);
    // Things one can bump into have a list of their own
    uint32_t slot = Load32(ctx.r13.u32) + (((Load32(rootData + 4) >> 9) & 1) ? 12u : 24u);
    Watch(stores, run, iterator, 8);
    stores.Store32(iterator, slot);
    uint32_t first = Load32(rootData + 80);
    stores.Store32(iterator + 4, first);
    if (first == kNone)
        return kNone;
    uint32_t array = Load32(slot + 4);
    // The entry has the area, and knows the next one
    uint32_t element = Load32(array + 68) + (first & 0xFFFF) * Load32(array + 36);
    stores.Store32(iterator + 4, Load32(element + 8));
    return uint32_t(int32_t(int16_t(uint16_t(Load32(element + 4)))));
})

// Works out which bones an object needs: those that any part of its model uses, the way it looks now. The others
// needn't be moved.
//   In:  r3 object
//   Out: r3 is what the original leaves there; 0 when the object has no room for it
// (name unconfirmed)
H3_REPLACE_STORES(8231C050, object_compute_node_mask, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    auto masks = FlaggedBlock(ctx, object, -16);
    if (!masks)
        return 0;
    uint32_t out = *masks + 8;  // FlaggedBlock(-8)
    // Where are the parts? See object_get_node_counts
    int32_t value = LoadS16(data + 318);
    if ((Load32(data + 4) >> 11) & 1)
        value -= 16;
    int32_t high = int32_t((int64_t(value) * 0x66666667) >> 32);
    int32_t tenth = (high >> 2) + int32_t(uint32_t(high >> 2) >> 31);
    uint32_t nodes = data + uint32_t(int32_t(LoadS16(data + 320))) + uint32_t(tenth) * 8;
    uint32_t definition = objects::RawTagAddress(Load32(data));
    uint32_t model = objects::RawTagAddress(Load32(definition + 64));
    // From the definition to the model, and from that to the one that is drawn
    uint32_t renderModel = objects::RawTagAddress(Load32(model + 12));
    Watch(stores, run, out, 8);
    StoreOverlay memory(stores);
    memory.Store32(out, 0);
    memory.Store32(out + 4, 0);
    uint32_t r3 = 1;
    for (int32_t i = 0; i < int32_t(memory.Load32(renderModel + 12)); i++)
    {
        if (i > 0x10000)
            return std::nullopt;
        // Which version of this part does it show? -1 is "nothing"
        int32_t node = int8_t(memory.Load8(nodes + uint32_t(i)));
        if (node == -1)
            continue;
        // Each version knows its bones, one bit for each: put them together
        uint32_t entry = memory.Load32(memory.Load32(renderModel + 16) + uint32_t(i) * 16 + 8) + (uint32_t(node) << 4);
        uint32_t low = memory.Load32(out), highWord = memory.Load32(out + 4);
        r3 = highWord;
        memory.Store32(out, memory.Load32(entry + 8) | low);
        memory.Store32(out + 4, memory.Load32(entry + 12) | highWord);
    }
    uint32_t low = memory.Load32(out), highWord = memory.Load32(out + 4);
    // Leave out those that it can't have at all
    memory.Store32(out, memory.Load32(*masks) & low);
    memory.Store32(out + 4, memory.Load32(*masks + 4) & highWord);
    return r3;
})

namespace
{
    // Begins to go through the rooms that an object is in. (The code of object_cluster_reference_iterator_new)
    std::optional<uint32_t> ClusterIteratorNew(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator, uint32_t object)
    {
        uint32_t root = kNone;
        // Go up to the object that is attached to nothing
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = object;
            object = memory.Load32(Data(ctx, object) + 16);
        }
        // Objects of one kind have their own list
        uint32_t rootData = Data(ctx, root);
        uint32_t slot = memory.Load32(ctx.r13.u32) + (((memory.Load32(rootData + 4) >> 9) & 1) ? 12u : 24u);
        memory.Store32(iterator, slot);
        // The first one in the list belongs to the caller; the cursor already points to the one after it
        uint32_t first = memory.Load32(rootData + 80);
        memory.Store32(iterator + 4, first);
        if (first == kNone)
            return kNone;
        uint32_t array = memory.Load32(slot + 4);
        // Find the element, and what is written in it
        uint32_t element = memory.Load32(array + 68) + (first & 0xFFFF) * memory.Load32(array + 36);
        memory.Store32(iterator + 4, memory.Load32(element + 8));
        return uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
    }

    // Whether the bit for a cluster reference (s16: high byte the s8 word row x 8, low byte's top three bits more
    // words, its low five the bit) is set in the mask array.
    bool ClusterBitSet(const StoreOverlay& memory, uint32_t mask, uint32_t frame)
    {
        // 8 words of bits for each BSP. The upper 3 bits of the cluster's number pick the word, the lower 5 the bit
        int32_t row = int8_t(memory.Load8(frame + 80));
        uint32_t low = memory.Load8(frame + 81);
        uint32_t word = uint32_t((row << 3) + int32_t(low >> 5));
        return (memory.Load32(word * 4 + mask) & (1u << (low & 31))) != 0;
    }
}

// Whether a piece of scenery is in one of the areas in a set. Only for objects with a certain flag.
//   In:  r3 object {+352 flag 4}; r4 the set, one bit for each area; r5 where to put 1
//   Out: r3 = 1 or 0
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(823614C8, scenery_is_in_clusters, {
    uint32_t object = ctx.r3.u32, mask = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    h3::native::cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    // Find the object. Without this flag there is nothing to do
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t data = memory.Load32(memory.Load32(memory.Load32(tls + objects::kTlsObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    if ((memory.Load32(data + 352) & 4) == 0)
        return 0u;
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, object);
    if (!reference)
        return std::nullopt;
    // Go through its areas
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        memory.Store16(frame + 80, uint16_t(*reference));
        uint8_t high = memory.Load8(frame + 80);
        memory.Store16(frame + 80, uint16_t(*reference));
        // The end of the list
        if (high == 255)
            return 0u;
        if (ClusterBitSet(memory, mask, frame))
        {
            memory.Store8(ctx.r5.u32, 1);
            return 1u;
        }
        // datum_list_iterator_next(frame + 88).
        // On to the next
        uint32_t handle = memory.Load32(frame + 92);
        if (handle == kNone)
            reference = kNone;
        else
        {
            uint32_t array = memory.Load32(memory.Load32(frame + 88) + 4);
            uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * memory.Load32(array + 36);
            memory.Store32(frame + 92, memory.Load32(element + 8));
            reference = uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
        }
    }
})

// The same for a sound that the level's maker has placed: every one.
//   In:  r3 object; r4 the set, one bit for each area; r5 where to put 1
//   Out: r3 = 1 or 0
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_STORES(825779A8, sound_scenery_is_in_clusters, {
    uint32_t mask = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, ctx.r3.u32);
    if (!reference)
        return std::nullopt;
    memory.Store16(frame + 80, uint16_t(*reference));
    uint8_t high = memory.Load8(frame + 80);
    memory.Store16(frame + 80, uint16_t(*reference));
    // It is in no area
    if (high == 255)
        return 0u;
    uint32_t slot = memory.Load32(frame + 88), handle = memory.Load32(frame + 92);
    // Go through all areas it is in, until one is on
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        if (ClusterBitSet(memory, mask, frame))
        {
            memory.Store8(ctx.r5.u32, 1);
            return 1u;
        }
        uint32_t array = memory.Load32(slot + 4);
        // On to the next
        uint32_t value = kNone;
        if (handle != kNone)
        {
            uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * memory.Load32(array + 36);
            handle = memory.Load32(element + 8);
            value = memory.Load32(element + 4);
        }
        memory.Store16(frame + 80, uint16_t(value));
        if (memory.Load8(frame + 80) == 255)
            return 0u;
    }
})

namespace
{
    // Whether a room is active, that is near enough to a player. There is a bit for each room
    bool ClusterReferenceActive(const StoreOverlay& memory, const PPCContext& ctx, uint32_t ref)
    {
        int32_t row = int8_t(memory.Load8(ref + 0));
        // Outside of the level
        if (row == -1)
            return false;
        uint32_t low = memory.Load8(ref + 1);
        uint32_t globals = memory.Load32(memory.Load32(ctx.r13.u32) + 128);
        // The set is in the game's globals: 8 words of bits for each BSP. +64568 is 16142 words
        uint32_t word = ((uint32_t(row) << 3) + (low >> 5) + 16142) << 2;
        return (memory.Load32(word + globals) & (1u << (low & 31))) != 0;
    }
}

// Works out where an effect is that belongs to an object: in which area, preferring one that somebody can see now.
//   In:  r3 effect {+32 the area, +36 how it moves, +48 the object}
//   Out: r3 = 1 when somebody can see it; else as it came, or -1
// (name unconfirmed)
H3_REPLACE_STORES(82238ED8, object_location_pick_active_cluster, {
    uint32_t location = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    // The original leaves its registers on the stack; so do we
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t objectsData = memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + objects::kTlsObjects) + 68);
    auto data = [&](uint32_t handle) { return memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12); };
    uint32_t root = kNone;
    // Go up to the object that is attached to nothing
    for (uint32_t handle = memory.Load32(location + 48), steps = 0; handle != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(data(handle) + 16);
    }
    uint32_t rootData = data(root);
    // It isn't in the level
    if (((memory.Load32(rootData + 4) >> 8) & 1) == 0)
    {
        memory.Store32(location + 32, kNone);
        return location;
    }
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(location + 36 + 4 * i, memory.Load32(rootData + 120 + 4 * i));
    memory.Store16(location + 32, memory.Load16(rootData + 28));
    memory.Store16(location + 34, memory.Load16(rootData + 30));
    // Its main area is good enough
    if (ClusterReferenceActive(memory, ctx, location + 32))
        return 1u;
    // Otherwise look at the other areas that it touches
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, root);
    if (!reference)
        return std::nullopt;
    memory.Store16(frame + 80, uint16_t(*reference));
    uint8_t high = memory.Load8(frame + 80);
    memory.Store16(frame + 80, uint16_t(*reference));
    if (high == 255)
        return *reference;
    // Otherwise look through all others it is in
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        if (ClusterReferenceActive(memory, ctx, frame + 80))
        {
            memory.Store16(location + 32, uint16_t(*reference));
            return 1u;
        }
        // datum_list_iterator_next(frame + 88).
        uint32_t handle = memory.Load32(frame + 92);
        if (handle == kNone)
            reference = kNone;
        else
        {
            // Read the element, and go on to the next
            uint32_t array = memory.Load32(memory.Load32(frame + 88) + 4);
            uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * memory.Load32(array + 36);
            memory.Store32(frame + 92, memory.Load32(element + 8));
            reference = uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
        }
        memory.Store16(frame + 80, uint16_t(*reference));
        high = memory.Load8(frame + 80);
        memory.Store16(frame + 80, uint16_t(*reference));
        // That was the last one
        if (high == 255)
            return *reference;
    }
})
