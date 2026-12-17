// Object iterators and object queries that answer through caller outputs
// (docs/ROADMAP.md 6.4 simulation, objects): iterators whose state lives
// in a caller struct (the objects data array, child lists, unit
// ancestors), and getters of object data fields into pointers, decompiled
// as H3_REPLACE_STORES (replace.h) or H3_REPLACE_INT. The game state is
// read in guest memory the way the originals read it (objects data array
// TLS 168 by index, no salt check) and the outputs are recorded stores;
// nothing here calls recompiled code. Names are guesses ("name
// unconfirmed") unless noted.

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

    uint32_t Header(const PPCContext& ctx, uint32_t object) { return objects::ObjectHeader(ctx, object); }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return objects::ObjectData(ctx, object); }

    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // An object's address at s16 +318 + s16 +320 + adjust when bit 11 of
    // its +4 flags is set (sub_82164458 / sub_8231BFF0).
    std::optional<uint32_t> FlaggedBlock(const PPCContext& ctx, uint32_t object, int32_t adjust)
    {
        uint32_t data = Data(ctx, object);
        if (!((Load32(data + 4) >> 11) & 1))
            return std::nullopt;
        return data + uint32_t(int32_t(LoadS16(data + 318)) + int32_t(LoadS16(data + 320)) + adjust);
    }

    // Shared by the two child-list iterators (sub_820D35E0 / sub_82528238):
    // it +4 = it +0 (stored before the end test when currentFirst, else
    // after it); when that object isn't NONE its data is the result and it
    // +0 = the next one: the word at link of data + s16 +374 when the
    // object's +368 is kind (and that address isn't 0), else NONE.
    uint32_t ChildListNext(const PPCContext& ctx, GuestStores& stores, Run run, uint32_t iterator, uint32_t kind, uint32_t link,
        bool currentFirst)
    {
        uint32_t object = Load32(iterator);
        Watch(stores, run, iterator, 8);
        if (currentFirst)
            stores.Store32(iterator + 4, object);
        if (object == kNone)
            return 0;
        if (!currentFirst)
            stores.Store32(iterator + 4, object);
        uint32_t data = Data(ctx, object);
        uint32_t next = kNone;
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

// object_iterator_next(r3 iterator) -> 1 while an object is found, else
// 0. The iterator: +0 the object's data (0 at the end), +4 type mask, +8
// header flags that must all be set, +16 next index, +20 the found
// object's handle. Scans the objects data array (TLS 168) from +16 for an
// allocated header (salt != 0) with the flags and a type in the mask
// (ElDorito's object iterator; name unconfirmed).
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
        int32_t salt = int16_t(Load16(header));
        uint32_t handle = (uint32_t(salt) << 16) | uint32_t(index);
        index++;
        if (salt != 0)
        {
            uint32_t flags = Load32(iterator + 8);
            if ((Load8(header + 2) & flags) == flags && (objects::ShiftBit(Load8(header + 3)) & Load32(iterator + 4)) != 0)
            {
                found = Load32(header + 12);
                stores.Store32(iterator + 20, handle);
                break;
            }
        }
        header += 16;
    }
    stores.Store32(iterator + 16, uint32_t(index));
    stores.Store32(iterator, found);
    return found != 0 ? 1u : 0u;
})

// unit_child_iterator_next(r3 iterator) -> the data of the next unit
// (biped / vehicle / giant) among the siblings starting at it +12, or 0;
// it +12 = the sibling after the one looked at last, +4 the unit, +8
// (u16) its parent seat (+582) (name unconfirmed).
H3_REPLACE_STORES(821031D8, unit_child_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t object = Load32(iterator + 12);
    if (object == kNone)
        return 0;
    Watch(stores, run, iterator + 4, 12);
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t data = Data(ctx, object);
        int32_t type = LoadS8(data + 154);
        uint32_t next = Load32(data + 8);
        stores.Store32(iterator + 12, next);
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

// object_child_list_next_368_1(r3 iterator) -> the current object's data
// (0 at the end); see ChildListNext: kind 1, link +4 (name unconfirmed).
H3_REPLACE_STORES(820D35E0, object_child_list_next_368_1, {
    return ChildListNext(ctx, stores, run, ctx.r3.u32, 1, 4, true);
})

// object_child_list_next_368_0(r3 iterator): the same with kind 0, link
// +12; it +4 is stored only when the current object isn't NONE (name
// unconfirmed).
H3_REPLACE_STORES(82528238, object_child_list_next_368_0, {
    return ChildListNext(ctx, stores, run, ctx.r3.u32, 0, 12, false);
})

// object_get_flagged_block_minus_8(r3 object, r4 out) -> 1 and *out =
// data + s16 +318 + s16 +320 - 8 when bit 11 of +4 is set, else 0 (name
// unconfirmed).
H3_REPLACE_STORES(82164458, object_get_flagged_block_minus_8, {
    auto address = FlaggedBlock(ctx, ctx.r3.u32, -8);
    if (!address)
        return 0;
    stores.Store32(ctx.r4.u32, *address);
    return 1;
})

// object_get_flagged_block_minus_16(r3 object, r4 out): the same, - 16
// (name unconfirmed).
H3_REPLACE_STORES(8231BFF0, object_get_flagged_block_minus_16, {
    auto address = FlaggedBlock(ctx, ctx.r3.u32, -16);
    if (!address)
        return 0;
    stores.Store32(ctx.r4.u32, *address);
    return 1;
})

// object_get_root_location(r3 object, r4 out) -> r4; out = the two u16s
// at +28 of the object's root (last parent up the +16 chain) (name
// unconfirmed: +28 looks like the location's cluster reference).
H3_REPLACE_STORES(820A94D0, object_get_root_location, {
    uint32_t object = ctx.r3.u32, out = ctx.r4.u32;
    uint32_t root = kNone;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    uint32_t at = Data(ctx, root) + 28;
    StoreOverlay memory(stores);
    memory.Store16(out, memory.Load16(at));
    memory.Store16(out + 2, memory.Load16(at + 2));
    return out;
})

// object_get_node_counts(r3 object, r4 out count, r5 out, r6 out, r7 out):
// *r4 = (s16 +318, - 16 when bit 11 of +4 is set) / 10; the block at data
// + s16 +320: *r7 = it, *r5 = it + 8 * count, *r6 = it + 9 * count (the
// pointers only when not 0) (name unconfirmed).
H3_REPLACE_STORES(8209F748, object_get_node_counts, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t count = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32, block = ctx.r7.u32;
    StoreOverlay memory(stores);
    int32_t value = LoadS16(data + 318);
    memory.Store32(count, uint32_t(value));
    uint32_t base = data + uint32_t(int32_t(LoadS16(data + 320)));
    if ((Load32(data + 4) >> 11) & 1)
        memory.Store32(count, uint32_t(value - 16));
    int32_t n = int32_t(memory.Load32(count));
    int32_t high = int32_t((int64_t(n) * 0x66666667) >> 32);
    int32_t tenth = (high >> 2) + int32_t(uint32_t(high >> 2) >> 31);
    memory.Store32(count, uint32_t(tenth));
    if (block != 0)
        memory.Store32(block, base);
    if (a != 0)
        memory.Store32(a, memory.Load32(count) * 8 + base);
    if (b != 0)
        memory.Store32(b, memory.Load32(count) * 9 + base);
    return ctx.r3.u32;
})

// unit_get_weapon_flags(r3 object, r4 out u8, r5 out u8): for a unit
// with a +380 owner: *r4 = 1 when the current weapon (s8 +602) and the
// other one (s8 +603) both have a s16 +386 <= 0 (an empty slot doesn't
// count), *r5 = 1; else both 0 (name unconfirmed).
H3_REPLACE_STORES(823556B0, unit_get_weapon_flags, {
    uint32_t object = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32;
    stores.Store8(first, 0);
    stores.Store8(second, 0);
    uint32_t header = Header(ctx, object);
    if ((objects::ShiftBit(Load8(header + 3)) & kUnitTypes) == 0)
        return object;
    uint32_t data = Load32(header + 12);
    if (Load32(data + 380) == kNone)
        return object;
    // A weapon slot: whether it holds a weapon, and whether its s16 +386 <= 0.
    auto slotEmpty = [&](uint32_t offset, bool& held) {
        held = false;
        int32_t slot = LoadS8(data + offset);
        if (slot == -1)
            return false;
        uint32_t weapon = Load32(data + uint32_t(slot + 152) * 4);
        if (weapon == kNone)
            return false;
        held = true;
        return LoadS16(Data(ctx, weapon) + 386) <= 0;
    };
    bool held;
    bool empty = slotEmpty(602, held);
    if (held)
        stores.Store8(first, empty ? 1 : 0);
    empty = slotEmpty(603, held);
    if (held && !empty)
        stores.Store8(first, 0);
    stores.Store8(second, 1);
    return object;
})

// object_get_attachment_pair(r3 object, r4 out, r5 out) -> 1 with *r4 /
// *r5 = the +132 / +144 words of the record at data + s16 +336 when bit 6
// of its u16 +128 is set, else 0 with both NONE (name unconfirmed).
H3_REPLACE_STORES(820B38F0, object_get_attachment_pair, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 336)));
    if ((Load16(record + 128) >> 6) & 1)
    {
        uint32_t a = Load32(record + 132), b = Load32(record + 144);
        stores.Store32(ctx.r4.u32, a);
        stores.Store32(ctx.r5.u32, b);
        return 1;
    }
    stores.Store32(ctx.r4.u32, kNone);
    stores.Store32(ctx.r5.u32, kNone);
    return 0;
})

// object_get_marker_point(r3 object, r4 s32 index, r5 out) -> 1 and out =
// the 12-byte entry index - 1 of the second half of the object's block at
// data + s16 +332 (s16 +330 bytes: two halves of 12-byte entries); index 0
// copies the default 0x8203AC94 and returns 0; an index out of range
// stores nothing (name unconfirmed).
H3_REPLACE_STORES(821171B0, object_get_marker_point, {
    uint32_t data = Data(ctx, ctx.r3.u32), out = ctx.r5.u32;
    int32_t index = ctx.r4.s32;
    uint32_t source;
    uint32_t result = 0;
    if (index == 0)
        source = 0x8203AC94;  // lis -32252 = 0x82040000 - 21360, + 4
    else
    {
        uint32_t bytes = uint32_t(int32_t(LoadS16(data + 330)));
        uint32_t block = uint32_t(int32_t(LoadS16(data + 332))) + data;
        uint32_t high = uint32_t((uint64_t(bytes) * 0xAAAAAAABull) >> 32);
        int32_t count = int32_t(high >> 3) >> 1;  // nonnegative: srawi / addze adds nothing
        int32_t entry = index - 1;
        if (entry < 0 || entry >= count)
            return 0;
        source = uint32_t(count + entry) * 12 + block;
        result = 1;
    }
    StoreOverlay memory(stores);
    uint32_t a = memory.Load32(source), b = memory.Load32(source + 4), c = memory.Load32(source + 8);
    memory.Store32(out, a);
    memory.Store32(out + 4, b);
    memory.Store32(out + 8, c);
    return result;
})

// object_find_child_owner(r3 object, r4 out or 0, r5 u8 tracked_only) ->
// the +380 owner of the first biped child (the +12 / +8 child list) that
// has one, NONE when none; *r4 = that child (NONE first). With r5, only
// the child the object's +664 names counts (name unconfirmed).
H3_REPLACE_STORES(820B48C8, object_find_child_owner, {
    uint32_t data = Data(ctx, ctx.r3.u32), out = ctx.r4.u32;
    bool trackedOnly = (ctx.r5.u32 & 0xFF) != 0;
    if (out != 0)
        stores.Store32(out, kNone);
    uint32_t child = Load32(data + 12);
    uint32_t tracked = Load32(data + 664);
    for (uint32_t steps = 0; child != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t childData = Data(ctx, child);
        if (Load8(childData + 154) == 0)
        {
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

// object_get_scaled_timer_seconds(r3 object, r4 out real) -> 1 with out =
// s32 +1332 ticks * seconds per tick * 0.15 when the byte +1218 is 6 and
// +1332 isn't 0, else 0 (name unconfirmed).
H3_REPLACE_STORES(821084B8, object_get_scaled_timer_seconds, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if (Load8(data + 1218) != 6)
        return 0;
    int32_t ticks = int32_t(Load32(data + 1332));
    if (ticks == 0)
        return 0;
    constexpr uint32_t kScale = 0x8202B10C;  // lis -32253 = 0x82030000 - 20212 (0.15)
    double seconds = double(objects::LoadFloat(objects::TlsSlot(ctx, kTlsGameTime) + 8));
    double value = objects::Single(seconds * double(float(double(ticks))));
    value = objects::Single(value * double(objects::LoadFloat(kScale)));
    stores.Store32(ctx.r4.u32, objects::SingleBits(value));
    return 1;
})

// object_permutation_due(r3 object) -> 1 when the object has no parent,
// bit 9 of +172 is clear, and the s8 at data + s16 +358 + 12 is at least
// ticks per second * 0.18 + 0.5 (truncated) (name unconfirmed).
H3_REPLACE_INT(82389EA0, object_permutation_due, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if ((Load32(data + 172) >> 9) & 1)
        return 0;
    constexpr uint32_t kFactor = 0x82035D3C;  // lis -32253 = 0x82030000 + 23868 (0.18)
    constexpr uint32_t kHalf = 0x82022DC0;    // lis -32254 = 0x82020000 + 11712 (0.5)
    int32_t value = LoadS8(data + uint32_t(int32_t(LoadS16(data + 358))) + 12);
    int32_t ticks = LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4);
    double ticksReal = double(float(double(ticks)));
    double threshold = objects::Single(ticksReal * double(objects::LoadFloat(kFactor)) + double(objects::LoadFloat(kHalf)));
    if (value < objects::TruncateToInt32(threshold))
        return 0;
    return Load32(data + 16) == kNone ? 1u : 0u;
})

namespace
{
    // The objects memory pool's free bytes (sub_82112C68; TLS 8: +40
    // size, +48 / +56 offsets of two marks, the second's word = its used
    // bytes).
    uint32_t ObjectPoolFreeBytes(const PPCContext& ctx)
    {
        uint32_t pool = objects::TlsSlot(ctx, 8);
        uint32_t offset = Load32(pool + 56);
        if (offset == 0)
            return Load32(pool + 40);
        uint32_t top = offset + pool;
        uint32_t first = Load32(pool + 48);
        uint32_t bottom = first != 0 ? first + pool : 0;
        return Load32(pool + 40) - (Load32(top) - bottom + top);
    }

    // property_list_find_2001 (sub_820FE330, native INT): the +12 of the
    // owner's first 0x2001 property (16-byte entries at +76, count +80),
    // NONE for none or 0; nullopt for an implausible count.
    std::optional<uint32_t> PropertyFind2001(uint32_t owner)
    {
        int32_t count = int32_t(Load32(owner + 80));
        if (count >= 0x10000)
            return std::nullopt;
        uint32_t list = Load32(owner + 76);
        for (int32_t i = 0; i < count; i++)
            if (Load32(list + uint32_t(i) * 16) == 0x2001)
            {
                uint32_t value = Load32(list + uint32_t(i) * 16 + 12);
                return value != 0 ? value : kNone;
            }
        return kNone;
    }
}

// objects_memory_get_pressure_flags(r3 out) -> r3; *out (word) = bit 0
// pool free bytes below 0x8279DC2C, bit 1 fewer than 102 object headers
// left, bit 2 object globals +4 above 120, bit 3 free bytes below
// 0x8279DC28 or fewer than 51 headers left (each stored as the original
// does, one word store per step) (name unconfirmed).
H3_REPLACE_STORES(82363A60, objects_memory_get_pressure_flags, {
    uint32_t out = ctx.r3.u32;
    stores.Store32(out, 0);
    int32_t free = int32_t(ObjectPoolFreeBytes(ctx));
    uint32_t array = objects::TlsSlot(ctx, objects::kTlsObjects);
    int32_t globalsCount = int32_t(Load32(objects::TlsSlot(ctx, 176) + 4));
    constexpr uint32_t kLowFree = 0x8279DC2C;       // lis -32134 = 0x827A0000 - 9172
    constexpr uint32_t kCriticalFree = 0x8279DC28;  // - 9176
    int32_t left = int32_t(Load32(array + 32) - Load32(array + 56));
    uint32_t flags = free < int32_t(Load32(kLowFree)) ? 1u : 0u;
    stores.Store32(out, flags);
    flags = left < 102 ? flags | 2 : flags & ~2u;
    stores.Store32(out, flags);
    flags = globalsCount > 120 ? flags | 4 : flags & ~4u;
    stores.Store32(out, flags);
    bool critical = free < int32_t(Load32(kCriticalFree)) || left < 51;
    flags = critical ? flags | 8 : flags & ~8u;
    stores.Store32(out, flags);
    return out;
})

// object_havok_component_get_flag_9(r3 a, r4 b, r5 out u8) -> 1 when b's
// byte +24 is 2, b's and a's 0x2001 properties (property list at + s8 +16)
// name havok components (0x828C425C data array, 144-byte elements), b's
// component's object (+8) isn't of a type in 7391 (biped, vehicle, weapon,
// equipment, terminal, machine, control, sound scenery, crate, creature,
// giant: everything but projectiles, scenery and effect scenery); then
// *out = bit 9 of a's component's +4. Else 0 (name unconfirmed).
H3_REPLACE_STORES(822626A0, object_havok_component_get_flag_9, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    if (Load8(b + 24) != 2)
        return 0;
    auto first = PropertyFind2001(uint32_t(int32_t(LoadS8(b + 16))) + b);
    if (!first)
        return std::nullopt;
    if (*first == kNone)
        return 0;
    constexpr uint32_t kHavokComponents = 0x828C425C;  // lis -32116 = 0x828C0000 + 16988
    uint32_t elements = Load32(Load32(kHavokComponents) + 68);
    uint32_t object = Load32(elements + (*first & 0xFFFF) * 144 + 8);
    if (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & 7391)
        return 0;
    auto second = PropertyFind2001(uint32_t(int32_t(LoadS8(a + 16))) + a);
    if (!second)
        return std::nullopt;
    if (*second == kNone)
        return 0;
    uint32_t flags = Load32(elements + (*second & 0xFFFF) * 144 + 4);
    stores.Store8(ctx.r5.u32, uint8_t((flags >> 9) & 1));
    return 1;
})

// object_frame_event_iterator_next(r3 iterator): steps the iterator to the
// next entry; r3 stays the iterator. The iterator: +0 u8 "any entry"
// (when 0, entries with bit 1 of their u16 +62 set are skipped), +4 the
// object's handle, +8 s16 group, +10 s16 entry. The object's +160 indexes
// the 0x828C425C data array (144-byte elements): +32 the groups (72 bytes
// each: +0 the entries, 68 bytes each, +4 their count), +36 the group
// count. Each step stores the entry + 1; past a group's last entry it
// stores entry -1 and group + 1 and goes on. It stops on an entry it takes
// or when the object has no element (+160 NONE) or the group is out of
// range (name unconfirmed; the port log's animation frame-event iterator).
H3_REPLACE_STORES(820E7880, object_frame_event_iterator_next, {
    constexpr uint32_t kFrameEventArray = 0x828C425C;  // lis -32116 = 0x828C0000 + 16988
    uint32_t iterator = ctx.r3.u32;
    uint32_t data = Data(ctx, Load32(iterator + 4));
    uint32_t elements = Load32(Load32(kFrameEventArray) + 68);
    Watch(stores, run, iterator + 8, 4);
    int32_t group = LoadS16(iterator + 8);
    int32_t entry = LoadS16(iterator + 10);
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain * 16)
            return std::nullopt;
        entry = int16_t(entry + 1);
        stores.Store16(iterator + 10, uint16_t(entry));
        uint32_t index = Load32(data + 160);
        if (index == kNone)
            return iterator;
        uint32_t element = elements + (index & 0xFFFF) * 144;
        if (group < 0 || group >= int32_t(Load32(element + 36)))
            return iterator;
        uint32_t groupAt = Load32(element + 32) + uint32_t(group) * 72;
        if (entry >= 0 && entry < int32_t(Load32(groupAt + 4)))
        {
            if (Load8(iterator) != 0)
                return iterator;
            uint32_t at = Load32(groupAt) + uint32_t(entry) * 68;
            if (((Load16(at + 62) >> 1) & 1) == 0)
                return iterator;
            continue;
        }
        stores.Store16(iterator + 10, 0xFFFF);
        stores.Store16(iterator + 8, uint16_t(group + 1));
        entry = -1;
        group = int16_t(group + 1);
    }
})

// object_passenger_iterator_next(r3 iterator) -> 1 when it found the next
// unit, else 0. The iterator: +0 the root object, +4 the current holder,
// +8 the next child to look at; on a find +16 the unit, +20 (u16) its
// +582, +12 its parent (+16). The holders are the root itself, then the
// root's children (first child +12, siblings +8) that are units with bit
// 26 of +4 set; each holder's children (from its +12) are scanned for
// units, +8 stored as the scan goes (names unconfirmed).
H3_REPLACE_STORES(820A1D78, object_passenger_iterator_next, {
    uint32_t iterator = ctx.r3.u32;
    uint32_t root = Load32(iterator), current = Load32(iterator + 4);
    uint32_t cursor = Load32(iterator + 8);
    Watch(stores, run, iterator + 4, 20);
    auto isUnit = [&](uint32_t data) { return (objects::ShiftBit(uint32_t(int32_t(LoadS8(data + 154)))) & kUnitTypes) != 0; };
    // The holder's remaining children: stores +8 per child looked at.
    auto scan = [&]() -> std::optional<bool> {
        for (uint32_t steps = 0; cursor != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t object = cursor, data = Data(ctx, object);
            cursor = Load32(data + 8);
            stores.Store32(iterator + 8, cursor);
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
    // The next holder from child on (a unit with +4 bit 26), stored to +4
    // with its first child as the new +8.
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
        current = child;
        stores.Store32(iterator + 4, current);
        if (current != kNone)
        {
            cursor = Load32(Data(ctx, current) + 12);
            stores.Store32(iterator + 8, cursor);
        }
        return true;
    };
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
    for (uint32_t steps = 0; current != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        auto found = scan();
        if (!found)
            return std::nullopt;
        if (*found)
            return 1u;
        if (!nextHolder(Load32(Data(ctx, current) + 8)))
            return std::nullopt;
    }
    return 0u;
})

namespace
{
    // Constants in the image (lis + offset, recomputed with python):
    // 0x82020000 + 11712 = 0x82022DC0 (0.5), + 5400 = 0x820242D8 (2.0);
    // 0x82020000 + 8700 = 0x820221FC (1.0), + 800 = 0x8202251C (0.0);
    // 0x82030000 - 19952 = 0x8202B210 (1.25), - 16472 = 0x820271B8 (0.45);
    // 0x82060000 - 30980 = 0x820586FC (3.0625).
    constexpr uint32_t kRealHalf = 0x82022DC0;
    constexpr uint32_t kRealTwo = 0x820242D8;
    constexpr uint32_t kRealOne = 0x820221FC;
    constexpr uint32_t kRealZero = 0x8202251C;
    constexpr uint32_t kRealOneAndQuarter = 0x8202B210;
    constexpr uint32_t kRealSettleSeconds = 0x820271B8;
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // ticks per second (s16 game time +4) x seconds + 0.5, truncated (fcfid
    // of the s16, frsp, fmadds, fctiwz).
    int32_t SecondsToTicks(const PPCContext& ctx, double seconds)
    {
        int32_t ticks = LoadS16(objects::TlsSlot(ctx, kTlsGameTime) + 4);
        double ticksReal = double(float(double(ticks)));
        return objects::TruncateToInt32(objects::Single(ticksReal * seconds + Real(kRealHalf)));
    }
}

// object_timer_running_under_two_seconds(r3 object) -> 1 when +276 bit 2
// is set, the record at data + s16 +358 has a start time (+20, not NONE)
// and the game time (+12 of TLS 188) minus it is less than 2 seconds of
// ticks, else 0 (name unconfirmed; 82389EA0's neighbour). The original
// converts through -16(r1) below its caller's stack pointer (std /
// stfiwx): stack bytes it leaves that the native doesn't.
H3_REPLACE_INT(82389F80, object_timer_running_under_two_seconds, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    if (((Load32(data + 276) >> 2) & 1) == 0)
        return 0;
    uint32_t start = Load32(data + uint32_t(int32_t(LoadS16(data + 358))) + 20);
    if (start == kNone)
        return 0;
    int32_t elapsed = int32_t(Load32(objects::TlsSlot(ctx, kTlsGameTime) + 12) - start);
    return elapsed < SecondsToTicks(ctx, Real(kRealTwo)) ? 1u : 0u;
})

// object_get_still_fraction(r3 u8 *counter, r4 object) -> real: 0 while
// the counter (ticks the object has been still, object_update_still_ticks
// 82366898) is at most 0.45 seconds of ticks, or when real +684 isn't 0
// and the squared +120 velocity >= 3.0625 (or NaN); else (counter x
// seconds per tick (TLS 188 +8) - 0.45) x 1.25 clamped to [0, 1] (NaN
// gives 0). Same -16(r1) conversion as 82389F80 (name unconfirmed).
H3_REPLACE_FLOAT(82366998, object_get_still_fraction, {
    uint32_t time = objects::TlsSlot(ctx, kTlsGameTime);
    int32_t count = Load8(ctx.r3.u32);
    uint32_t data = Data(ctx, ctx.r4.u32);
    double settle = Real(kRealSettleSeconds);
    double zero = Real(kRealZero);
    if (count <= SecondsToTicks(ctx, settle))
        return float(zero);
    if (!(Real(data + 684) == zero))
    {
        double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = objects::Single(y * y);
        sum = objects::Single(x * x + sum);
        sum = objects::Single(z * z + sum);
        if (!(sum < Real(kRealStillSpeedSquared)))
            return float(zero);
    }
    double elapsed = objects::Single(Real(time + 8) * double(float(double(count))) - settle);
    double fraction = objects::Single(elapsed * Real(kRealOneAndQuarter));
    if (fraction > zero && fraction >= Real(kRealOne))
        return float(Real(kRealOne));
    if (!(fraction > zero))
        return float(zero);
    return float(fraction);
})

// object_cluster_reference_iterator_new(r3 iterator, r4 object) -> s16:
// for the object's root (last parent up +16; index 0xFFFF for NONE) the
// iterator gets +0 the address of TLS slot 12 (root +4 bit 9 set) or 24
// (the collideable / noncollideable cluster references, probably: the
// slot after it holds their data array) and +4 the root's first reference
// (+80); when that isn't NONE, +4 = the reference's next (+8) and r3 =
// its s16 +6 (the low half of +4, sign-extended); else NONE. The dcbt on
// the next element is a cache hint only (name unconfirmed).
H3_REPLACE_STORES(82116480, object_cluster_reference_iterator_new, {
    uint32_t iterator = ctx.r3.u32, object = ctx.r4.u32;
    uint32_t root = kNone;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    uint32_t rootData = Data(ctx, root);
    uint32_t slot = Load32(ctx.r13.u32) + (((Load32(rootData + 4) >> 9) & 1) ? 12u : 24u);
    Watch(stores, run, iterator, 8);
    stores.Store32(iterator, slot);
    uint32_t first = Load32(rootData + 80);
    stores.Store32(iterator + 4, first);
    if (first == kNone)
        return kNone;
    uint32_t array = Load32(slot + 4);
    uint32_t element = Load32(array + 68) + (first & 0xFFFF) * Load32(array + 36);
    stores.Store32(iterator + 4, Load32(element + 8));
    return uint32_t(int32_t(int16_t(uint16_t(Load32(element + 4)))));
})

// object_compute_node_mask(r3 object) -> 0 when +4 bit 11 is clear (no
// flagged block), else r3 as the original leaves it (see below). With the
// block: the 64-bit mask at block - 8 (object_get_flagged_block_minus_8)
// = the OR of entry [i].[s8 node byte i].+8 / +12 over the render model's
// (definition +64 -> +12) +12 count of 16-byte entries (+16; per entry a
// +8 table of 16-byte records) whose byte (at data + s16 +320 + 8 x
// node count, object_get_node_counts' r5) isn't -1, ANDed with the mask
// at block - 16 (object_get_flagged_block_minus_16). The three callees
// (8209F748, 8231BFF0, 82164458, all native) are inlined; r3 is 1, or
// the high word before the last OR when an entry was ORed in (the
// original reloads it into r3). The original's 112-byte frame holds the
// callees' four outputs (80..95(r1)); the native leaves no stack bytes
// (name unconfirmed).
H3_REPLACE_STORES(8231C050, object_compute_node_mask, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    auto masks = FlaggedBlock(ctx, object, -16);
    if (!masks)
        return 0;
    uint32_t out = *masks + 8;  // FlaggedBlock(-8)
    // object_get_node_counts' *r5: data + s16 +320 + 8 x ((s16 +318, - 16
    // with +4 bit 11) / 10).
    int32_t value = LoadS16(data + 318);
    if ((Load32(data + 4) >> 11) & 1)
        value -= 16;
    int32_t high = int32_t((int64_t(value) * 0x66666667) >> 32);
    int32_t tenth = (high >> 2) + int32_t(uint32_t(high >> 2) >> 31);
    uint32_t nodes = data + uint32_t(int32_t(LoadS16(data + 320))) + uint32_t(tenth) * 8;
    uint32_t definition = objects::RawTagAddress(Load32(data));
    uint32_t model = objects::RawTagAddress(Load32(definition + 64));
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
        int32_t node = int8_t(memory.Load8(nodes + uint32_t(i)));
        if (node == -1)
            continue;
        uint32_t entry = memory.Load32(memory.Load32(renderModel + 16) + uint32_t(i) * 16 + 8) + (uint32_t(node) << 4);
        uint32_t low = memory.Load32(out), highWord = memory.Load32(out + 4);
        r3 = highWord;
        memory.Store32(out, memory.Load32(entry + 8) | low);
        memory.Store32(out + 4, memory.Load32(entry + 12) | highWord);
    }
    uint32_t low = memory.Load32(out), highWord = memory.Load32(out + 4);
    memory.Store32(out, memory.Load32(*masks) & low);
    memory.Store32(out + 4, memory.Load32(*masks + 4) & highWord);
    return r3;
})

namespace
{
    // object_cluster_reference_iterator_new (82116480, frameless) through
    // memory, as its native: the iterator's +0 / +4 and the s16 r3.
    std::optional<uint32_t> ClusterIteratorNew(StoreOverlay& memory, const PPCContext& ctx, uint32_t iterator, uint32_t object)
    {
        uint32_t root = kNone;
        for (uint32_t steps = 0; object != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            root = object;
            object = memory.Load32(Data(ctx, object) + 16);
        }
        uint32_t rootData = Data(ctx, root);
        uint32_t slot = memory.Load32(ctx.r13.u32) + (((memory.Load32(rootData + 4) >> 9) & 1) ? 12u : 24u);
        memory.Store32(iterator, slot);
        uint32_t first = memory.Load32(rootData + 80);
        memory.Store32(iterator + 4, first);
        if (first == kNone)
            return kNone;
        uint32_t array = memory.Load32(slot + 4);
        uint32_t element = memory.Load32(array + 68) + (first & 0xFFFF) * memory.Load32(array + 36);
        memory.Store32(iterator + 4, memory.Load32(element + 8));
        return uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
    }

    // Whether the bit for a cluster reference (s16: high byte the s8 word
    // row x 8, low byte's top three bits more words, its low five the bit)
    // is set in the mask array.
    bool ClusterBitSet(const StoreOverlay& memory, uint32_t mask, uint32_t frame)
    {
        int32_t row = int8_t(memory.Load8(frame + 80));
        uint32_t low = memory.Load8(frame + 81);
        uint32_t word = uint32_t((row << 3) + int32_t(low >> 5));
        return (memory.Load32(word * 4 + mask) & (1u << (low & 31))) != 0;
    }
}

// object_cluster_in_mask(r3 object, r4 mask words, r5 out byte) -> 1 with
// *out = 1 when one of the object's root cluster references (iterator at
// frame +88: ClusterIteratorNew (82116480) then datum_list_iterator_next
// (8231AD80), both frameless, as their natives) has its bit in the mask;
// else 0. Only for data +352 bit 2. Each s16 goes through sth at frame
// +80 twice and lbz (0xFF high byte: the end). __savegprlr_29 and the
// 128-byte frame recorded; more than 4096 references decline (name
// unconfirmed).
H3_REPLACE_STORES(823614C8, object_cluster_in_mask, {
    uint32_t object = ctx.r3.u32, mask = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 128;
    StoreOverlay memory(stores);
    h3::native::cseries::StoreRegister(memory, sp - 32, ctx.r29.u64);
    h3::native::cseries::StoreRegister(memory, sp - 24, ctx.r30.u64);
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    memory.Store32(frame, sp);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t data = memory.Load32(memory.Load32(memory.Load32(tls + objects::kTlsObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    if ((memory.Load32(data + 352) & 4) == 0)
        return 0u;
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, object);
    if (!reference)
        return std::nullopt;
    for (uint32_t steps = 0;; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        memory.Store16(frame + 80, uint16_t(*reference));
        uint8_t high = memory.Load8(frame + 80);
        memory.Store16(frame + 80, uint16_t(*reference));
        if (high == 255)
            return 0u;
        if (ClusterBitSet(memory, mask, frame))
        {
            memory.Store8(ctx.r5.u32, 1);
            return 1u;
        }
        // datum_list_iterator_next(frame + 88).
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

// object_cluster_in_mask_any(r3 object, r4 mask words, r5 out byte) -> 1
// with *out = 1, or 0: 823614C8 without the +352 test, the iteration
// inlined (the iterator's next handle kept in a register, not stored
// back; dcbt a cache hint only); sth at frame +80 twice for the first s16,
// once per later one. LR, r31 and the 112-byte frame recorded (name
// unconfirmed).
H3_REPLACE_STORES(825779A8, object_cluster_in_mask_any, {
    uint32_t mask = ctx.r4.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, ctx.r3.u32);
    if (!reference)
        return std::nullopt;
    memory.Store16(frame + 80, uint16_t(*reference));
    uint8_t high = memory.Load8(frame + 80);
    memory.Store16(frame + 80, uint16_t(*reference));
    if (high == 255)
        return 0u;
    uint32_t slot = memory.Load32(frame + 88), handle = memory.Load32(frame + 92);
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
    // 820C1510 (frameless, leaf): whether the cluster reference at ref (s8
    // row, byte low; row -1: none) has its bit in the game globals' (TLS
    // 128) mask words at +64568 (word 16142).
    bool ClusterReferenceActive(const StoreOverlay& memory, const PPCContext& ctx, uint32_t ref)
    {
        int32_t row = int8_t(memory.Load8(ref + 0));
        if (row == -1)
            return false;
        uint32_t low = memory.Load8(ref + 1);
        uint32_t globals = memory.Load32(memory.Load32(ctx.r13.u32) + 128);
        uint32_t word = ((uint32_t(row) << 3) + (low >> 5) + 16142) << 2;
        return (memory.Load32(word + globals) & (1u << (low & 31))) != 0;
    }
}

// object_location_pick_active_cluster(r3 location) -> r3: LR, r31 and
// the 112-byte frame recorded. The top of the +48 object's parent chain
// (NONE when +48 is); its data +4 bit 8 clear -> +32 = NONE, r3 as it
// came. Else +36 .. +44 = data +120 .. +128 words, u16 +32 / +34 = data
// +28 / +30; that reference active (820C1510, inlined) -> 1. Else the
// root's cluster references (iterator at frame +88: ClusterIteratorNew
// (82116480) then datum_list_iterator_next (8231AD80), frameless, as their
// natives; each s16 through sth at frame +80, lbz, sth again (later ones:
// sth, lbz, sth); 0xFF high byte: the end, r3 = that s16) until one is
// active -> u16 +32 = it, 1 (name unconfirmed).
H3_REPLACE_STORES(82238ED8, object_location_pick_active_cluster, {
    uint32_t location = ctx.r3.u32, sp = ctx.r1.u32, frame = sp - 112;
    StoreOverlay memory(stores);
    memory.Store32(sp - 8, uint32_t(ctx.lr));
    h3::native::cseries::StoreRegister(memory, sp - 16, ctx.r31.u64);
    memory.Store32(frame, sp);
    uint32_t objectsData = memory.Load32(memory.Load32(memory.Load32(ctx.r13.u32) + objects::kTlsObjects) + 68);
    auto data = [&](uint32_t handle) { return memory.Load32(objectsData + ((handle << 4) & 0x000FFFF0) + 12); };
    uint32_t root = kNone;
    for (uint32_t handle = memory.Load32(location + 48), steps = 0; handle != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        root = handle;
        handle = memory.Load32(data(handle) + 16);
    }
    uint32_t rootData = data(root);
    if (((memory.Load32(rootData + 4) >> 8) & 1) == 0)
    {
        memory.Store32(location + 32, kNone);
        return location;
    }
    for (uint32_t i = 0; i < 3; i++)
        memory.Store32(location + 36 + 4 * i, memory.Load32(rootData + 120 + 4 * i));
    memory.Store16(location + 32, memory.Load16(rootData + 28));
    memory.Store16(location + 34, memory.Load16(rootData + 30));
    if (ClusterReferenceActive(memory, ctx, location + 32))
        return 1u;
    std::optional<uint32_t> reference = ClusterIteratorNew(memory, ctx, frame + 88, root);
    if (!reference)
        return std::nullopt;
    memory.Store16(frame + 80, uint16_t(*reference));
    uint8_t high = memory.Load8(frame + 80);
    memory.Store16(frame + 80, uint16_t(*reference));
    if (high == 255)
        return *reference;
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
            uint32_t array = memory.Load32(memory.Load32(frame + 88) + 4);
            uint32_t element = memory.Load32(array + 68) + (handle & 0xFFFF) * memory.Load32(array + 36);
            memory.Store32(frame + 92, memory.Load32(element + 8));
            reference = uint32_t(int32_t(int16_t(uint16_t(memory.Load32(element + 4)))));
        }
        memory.Store16(frame + 80, uint16_t(*reference));
        high = memory.Load8(frame + 80);
        memory.Store16(frame + 80, uint16_t(*reference));
        if (high == 255)
            return *reference;
    }
})
