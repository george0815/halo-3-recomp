// Object state writers (docs/ROADMAP.md 6.4 simulation, objects): small
// functions that update an object's header or data in the game state
// (flags, recycling group links, name / scripting references, definition-
// derived fields), decompiled as H3_REPLACE_STORES (replace.h). The game
// state stays in guest memory: everything is read the way the originals
// read it (objects data array TLS 168 by index, no salt check; definition
// tags through the tag instance table, RawTagAddress) and every store is
// recorded, through a StoreOverlay where a later read could see an earlier
// store. None of these call recompiled code: in check mode (H3_CHECK_NATIVE)
// the original runs and stands, so a native body must have no effect but
// its recorded stores. Names are guesses ("name unconfirmed").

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
    constexpr uint32_t kScenario = 0x827CFF08;     // lis -32131 = 0x827D0000 - 248
    constexpr uint32_t kRealZero = 0x8202251C;     // 0x82020000 + 8700 + 800
    constexpr uint32_t kRealOne = 0x820221FC;      // 0x82020000 + 8700

    // Longest parent / list chain followed; past it the original runs (a
    // stale snapshot can hold a cycle).
    constexpr uint32_t kMaxChain = 4096;

    // The object's header (objects data array element) and data.
    uint32_t Header(const PPCContext& ctx, uint32_t object) { return objects::ObjectHeader(ctx, object); }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return objects::ObjectData(ctx, object); }

    // The object's definition tag (guest address, no checks).
    uint32_t DefinitionTag(uint32_t data) { return objects::RawTagAddress(Load32(data)); }

    // Watches size bytes in check mode (stores the native might miss).
    void Watch(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= 0x10000)
            stores.Watch(address, size);
    }

    // Recycling group element (TLS 240, 20 bytes: +2 u16 member count, +4
    // first member object).
    uint32_t RecyclingGroup(const PPCContext& ctx, uint32_t group)
    {
        return Load32(objects::TlsSlot(ctx, kTlsRecyclingGroups) + 68) + (group & 0xFFFF) * 20;
    }

    // Object data: +292 recycling group, +296 next member of that group.
    constexpr uint32_t kRecyclingGroup = 292;
    constexpr uint32_t kRecyclingNext = 296;
}

// object_wake(r3 object): unless the object's header flags (byte +2)
// already have bit 1, sets bit 1 on the object and every parent up the
// +16 chain. r3: the object when it returns early, else NONE (name
// unconfirmed: the header bit looks like ElDorito's "awake").
H3_REPLACE_STORES(820E2C20, object_wake, {
    uint32_t object = ctx.r3.u32;
    if (Load8(Header(ctx, object) + 2) & 2)
        return object;
    if (object == kNone)
        return object;
    StoreOverlay memory(stores);
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t header = Header(ctx, object);
        Watch(stores, run, header, 4);
        memory.Store8(header + 2, uint8_t(memory.Load8(header + 2) | 2));
        object = memory.Load32(memory.Load32(header + 12) + 16);
    }
    return kNone;
})

// object_recycling_group_move(r3 object, r4 previous member or NONE, r5
// old group, r6 new group): unlinks the object from group r5 (r4's +296 or
// the group's first member = the object's next; count - 1; the object's
// group and next NONE), then puts it first in group r6 (count + 1, its
// next = the old first member). Either group may be NONE (name
// unconfirmed).
H3_REPLACE_STORES(82362D08, object_recycling_group_move, {
    uint32_t object = ctx.r3.u32, previous = ctx.r4.u32, from = ctx.r5.u32, to = ctx.r6.u32;
    StoreOverlay memory(stores);
    uint32_t data = Data(ctx, object);
    Watch(stores, run, data + kRecyclingGroup, 8);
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
    if (to != kNone)
    {
        uint32_t group = RecyclingGroup(ctx, to);
        Watch(stores, run, group, 8);
        uint16_t count = uint16_t(memory.Load16(group + 2) + 1);
        uint32_t first = memory.Load32(group + 4);
        memory.Store32(group + 4, object);
        memory.Store16(group + 2, count);
        memory.Store32(data + kRecyclingGroup, to);
        memory.Store32(data + kRecyclingNext, first);
    }
    return object;
})

// object_recycling_group_remove(r3 object): finds the object in its
// recycling group's member list (+296 links) and unlinks it as
// object_recycling_group_move does (name unconfirmed).
namespace
{
    // object_recycling_group_remove's body (82112298, frameless) through
    // memory: what it stores, and r3 (the object).
    std::optional<uint32_t> RecyclingGroupRemove(StoreOverlay& memory, const PPCContext& ctx, GuestStores& stores, Run run, uint32_t object)
    {
        uint32_t groupIndex = memory.Load32(Data(ctx, object) + kRecyclingGroup);
        if (groupIndex == kNone)
            return object;
        uint32_t group = RecyclingGroup(ctx, groupIndex);
        uint32_t member = memory.Load32(group + 4);
        uint32_t previous = kNone;
        for (uint32_t steps = 0; member != kNone; steps++)
        {
            if (steps > kMaxChain)
                return std::nullopt;
            uint32_t data = Data(ctx, member);
            uint32_t next = memory.Load32(data + kRecyclingNext);
            if (member == object)
            {
                Watch(stores, run, group, 8);
                Watch(stores, run, data + kRecyclingGroup, 8);
                if (previous == kNone)
                    memory.Store32(group + 4, next);
                else
                    memory.Store32(Data(ctx, previous) + kRecyclingNext, memory.Load32(data + kRecyclingNext));
                memory.Store16(group + 2, uint16_t(memory.Load16(group + 2) - 1));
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

H3_REPLACE_STORES(82112298, object_recycling_group_remove, {
    StoreOverlay memory(stores);
    return RecyclingGroupRemove(memory, ctx, stores, run, ctx.r3.u32);
})

// object_recycling_candidate_set(r3 object, r4 byte set, r5 ticks) -> r3:
// data byte +282 flags (2 listed, 4 counted, 1 blocked). Set: neither 2
// nor 1 -> data +284 = object globals (TLS 176) +8, +8 = the object, | 2;
// header byte +2 bit 0 set, bit 7 clear and +282 bit 4 clear -> globals
// +4 + 1, | 4; +292 / +296 = NONE; then +288 = max(+288, TLS 188 +12 +
// r5) (signed `bgt`). Clear: flag 2 -> the globals' +8 list (data +284
// links; step cap) unlinks the object, +284 = NONE, flag 4 -> +4 - 1 and
// & ~4, & ~2, then tail-calls object_recycling_group_remove
// (RecyclingGroupRemove). Frameless (name unconfirmed).
H3_REPLACE_STORES(820FCAA0, object_recycling_candidate_set, {
    constexpr uint32_t kTlsGameTime = 188;
    uint32_t object = ctx.r3.u32;
    StoreOverlay memory(stores);
    uint32_t tls = memory.Load32(ctx.r13.u32);
    uint32_t elements = memory.Load32(memory.Load32(tls + objects::kTlsObjects) + 68);
    uint32_t header = elements + ((object << 4) & 0x000FFFF0);
    uint32_t data = memory.Load32(header + 12);
    uint32_t globals = memory.Load32(tls + kTlsObjectGlobals);
    if ((ctx.r4.u32 & 0xFF) != 0)
    {
        uint8_t flags = memory.Load8(data + 282);
        if ((flags & 2) == 0 && (flags & 1) == 0)
        {
            memory.Store32(data + 284, memory.Load32(globals + 8));
            memory.Store32(globals + 8, object);
            memory.Store8(data + 282, memory.Load8(data + 282) | 2);
            uint8_t headerFlags = memory.Load8(header + 2);
            if ((headerFlags & 1) != 0 && (headerFlags & 0x80) == 0 && (memory.Load8(data + 282) & 4) == 0)
            {
                memory.Store32(globals + 4, memory.Load32(globals + 4) + 1);
                memory.Store8(data + 282, memory.Load8(data + 282) | 4);
            }
            memory.Store32(data + 292, kNone);
            memory.Store32(data + 296, kNone);
        }
        int32_t current = int32_t(memory.Load32(data + 288));
        int32_t until = int32_t(memory.Load32(memory.Load32(tls + kTlsGameTime) + 12) + ctx.r5.u32);
        memory.Store32(data + 288, uint32_t(current > until ? current : until));
        return object;
    }
    if ((memory.Load8(data + 282) & 2) == 0)
        return object;
    uint32_t link = globals + 8;
    for (uint32_t steps = 0; memory.Load32(link) != object; steps++)
    {
        if (steps > kMaxChain)
            return std::nullopt;
        uint32_t other = memory.Load32(elements + ((memory.Load32(link) << 4) & 0x000FFFF0) + 12);
        link = other + 284;
    }
    memory.Store32(link, memory.Load32(data + 284));
    memory.Store32(data + 284, kNone);
    if ((memory.Load8(data + 282) & 4) != 0)
    {
        memory.Store32(globals + 4, memory.Load32(globals + 4) - 1);
        memory.Store8(data + 282, memory.Load8(data + 282) & 251);
    }
    memory.Store8(data + 282, memory.Load8(data + 282) & 253);
    return RecyclingGroupRemove(memory, ctx, stores, run, object);
})

// object_clear_references_to(r3 object, r4 other): forgets other in the
// object's state: +1232 (when the byte +1218 is 6) and, when +1116 is
// other, the whole +1098..+1123 record (all NONE) (name unconfirmed).
H3_REPLACE_STORES(82110EE8, object_clear_references_to, {
    uint32_t other = ctx.r4.u32;
    uint32_t data = Data(ctx, ctx.r3.u32);
    Watch(stores, run, data + 1096, 28);
    Watch(stores, run, data + 1232, 4);
    if (Load8(data + 1218) == 6 && Load32(data + 1232) == other)
        stores.Store32(data + 1232, kNone);
    if (Load32(data + 1116) != other)
        return ctx.r3.u32;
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

// object_set_flag_364(r3 object, r4 u8 set): bit 0 of the u16 +364 = set,
// forced clear while bit 2 of +276 is set (name unconfirmed).
H3_REPLACE_STORES(820D3CE0, object_set_flag_364, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    bool set = (ctx.r4.u32 & 0xFF) != 0;
    if ((Load32(data + 276) >> 2) & 1)
        set = false;
    uint16_t flags = Load16(data + 364);
    stores.Store16(data + 364, set ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// object_slot_set_flag_440(r3 object, r4 s16 slot, r5 u8 set): bit 0 of
// the u16 +440 of the object's 52-byte slot (+388 + 52 * slot) = set;
// slot NONE does nothing (name unconfirmed).
H3_REPLACE_STORES(8234D358, object_slot_set_flag_440, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    if (slot == -1)
        return ctx.r3.u32;
    uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52) + 440;
    uint16_t flags = Load16(at);
    stores.Store16(at, (ctx.r5.u32 & 0xFF) ? uint16_t(flags | 1) : uint16_t(flags & 0xFFFE));
    return ctx.r3.u32;
})

// object_slot_clear_flag_440_bit_6(r3 object, r4 s16 slot 0..1): clears
// bit 6 of the slot's u16 +440 unless its byte +437 is 1 (name
// unconfirmed).
H3_REPLACE_STORES(8234D3B8, object_slot_clear_flag_440_bit_6, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    if (slot < 0 || slot >= 2)
        return ctx.r3.u32;
    uint32_t at = Data(ctx, ctx.r3.u32) + uint32_t(slot * 52);
    if (Load8(at + 437) == 1)
        return ctx.r3.u32;
    stores.Store16(at + 440, uint16_t(Load16(at + 440) & 0xFFBF));
    return ctx.r3.u32;
})

// vehicle_clear_physics_reference(r3 object, r4 other): when the
// object's physics type (sub_820A9548: the first of the definition's ten
// +784 entries with a nonzero word, 11 for none) is 5 and bit 7 of its
// u16 +1096 is set, forgets other in +1112. r3 = the physics type (name
// unconfirmed).
H3_REPLACE_STORES(820EDCE8, vehicle_clear_physics_reference, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t entry = DefinitionTag(data) + 784;
    uint32_t type = 11;
    for (uint32_t i = 0; i < 10; i++, entry += 12)
        if (Load32(entry) != 0)
        {
            type = i;
            break;
        }
    if (type == 5 && ((Load16(data + 1096) >> 7) & 1) && Load32(data + 1112) == ctx.r4.u32)
    {
        Watch(stores, run, data + 1112, 4);
        stores.Store32(data + 1112, kNone);
    }
    return type;
})

// object_update_shared_reference_flag(r3 object, r4 list): with bit 1 or
// 2 of the object's +172 set, bit 3 clear and a +164 reference, counts the
// entries of r4's two lists (172-byte entries from +272, count at r4 +4's
// +60; 236-byte entries from +3024, count at +72) whose first word is that
// reference, and sets bit 3 when twice the count exceeds both counts'
// sum (name unconfirmed).
H3_REPLACE_STORES(820F30F8, object_update_shared_reference_flag, {
    uint32_t data = Data(ctx, ctx.r3.u32), list = ctx.r4.u32;
    uint32_t flags = Load32(data + 172);
    if (!((flags >> 1) & 1) && !((flags >> 2) & 1))
        return ctx.r3.u32;
    uint32_t reference = Load32(data + 164);
    if (reference == kNone)
        return ctx.r3.u32;
    if ((Load32(data + 172) >> 3) & 1)
        return ctx.r3.u32;
    uint32_t counts = Load32(list + 4);
    uint32_t matches = 0;
    int32_t n = int32_t(Load32(counts + 60));
    if (n > 0)
        for (uint32_t i = 0, at = list + 272; i < uint32_t(n); i++, at += 172)
            matches += Load32(at) == reference;
    n = int32_t(Load32(counts + 72));
    if (n > 0)
        for (uint32_t i = 0, at = list + 3024; i < uint32_t(n); i++, at += 236)
            matches += Load32(at) == reference;
    counts = Load32(list + 4);
    int32_t total = int32_t(Load32(counts + 72) + Load32(counts + 60));
    if (int32_t(matches * 2) <= total)
        return ctx.r3.u32;
    stores.Store32(data + 172, Load32(data + 172) | 8);
    return ctx.r3.u32;
})

// object_scripting_forget(r3 object): when bit 11 of the object's +172 is
// set, clears the object from the 32 object references at object
// scripting (TLS 300) +640 and clears the bit (name unconfirmed).
H3_REPLACE_STORES(820FCCF8, object_scripting_forget, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return object;
    uint32_t data = Data(ctx, object);
    if (!((Load32(data + 172) >> 11) & 1))
        return object;
    uint32_t at = objects::TlsSlot(ctx, kTlsObjectScripting) + 640;
    Watch(stores, run, at, 128);
    for (uint32_t i = 0; i < 32; i++, at += 4)
        if (Load32(at) == object)
            stores.Store32(at, kNone);
    stores.Store32(data + 172, Load32(data + 172) & ~0x800u);
    return object;
})

// object_name_forget(r3 object): when the object's s16 +156 (its scenario
// object name) isn't NONE, sets it to NONE and clears the object from the
// object name list (TLS 560, one word per scenario object name, count at
// scenario +176) (name unconfirmed).
H3_REPLACE_STORES(820FCA20, object_name_forget, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    if (Load16(data + 156) == 0xFFFF)
        return object;
    uint32_t scenario = Load32(kScenario);
    stores.Store16(data + 156, 0xFFFF);
    if (int32_t(Load32(scenario + 176)) <= 0)
        return object;
    uint32_t names = objects::TlsSlot(ctx, kTlsObjectNameList);
    for (int32_t i = 0; i < int32_t(Load32(scenario + 176)); i = int16_t(i + 1))
        if (Load32(names + uint32_t(i) * 4) == object)
            stores.Store32(names + uint32_t(i) * 4, kNone);
    return object;
})

// object_type_slot_forget(r3 object): outside multiplayer, when the
// object's s16 +22 isn't NONE and object globals (TLS 176) has a base for
// its type (+588 + 4 * type), clears object globals word +644 + 4 * (base
// + that s16) (name unconfirmed).
H3_REPLACE_STORES(823208C8, object_type_slot_forget, {
    if (Load32(objects::TlsSlot(ctx, kTlsGameGlobals) + 16) == 2)
        return ctx.r3.u32;
    uint32_t data = Data(ctx, ctx.r3.u32);
    int32_t slot = LoadS16(data + 22);
    if (slot == -1)
        return ctx.r3.u32;
    int32_t type = objects::LoadS8(data + 154);
    uint32_t globals = objects::TlsSlot(ctx, kTlsObjectGlobals);
    uint32_t first = Load32(globals + uint32_t(type + 147) * 4);
    if (first == kNone)
        return ctx.r3.u32;
    stores.Store32(globals + (uint32_t(slot) + first + 161) * 4, kNone);
    return ctx.r3.u32;
})

// object_set_model_variant_index(r3 object, r4 variant name or 0): the
// byte +186 = the index of the variant named r4 (0: the definition's
// default, +48) among the model's (definition +64) variants (+100 count,
// +104 56-byte entries); 0 for no name when the model has variants; NONE
// when there's no model or no match (name unconfirmed).
H3_REPLACE_STORES(8231BDA0, object_set_model_variant_index, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    uint32_t name = ctx.r4.u32;
    if (name == 0)
        name = Load32(definition + 48);
    uint32_t model = Load32(definition + 64);
    uint8_t index = 0xFF;
    if (model != kNone)
    {
        uint32_t tag = objects::RawTagAddress(model);
        int32_t count = int32_t(Load32(tag + 100));
        if (name == 0)
        {
            if (count > 0)
                index = 0;
        }
        else if (count > 0)
        {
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

// object_update_definition_flag_187(r3 object): bit 2 of the byte +187 =
// bit 3 of the first word of the definition's +164 block, when it has
// entries (name unconfirmed).
H3_REPLACE_STORES(8231FF40, object_update_definition_flag_187, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    if (int32_t(Load32(definition + 160)) <= 0)
        return ctx.r3.u32;
    uint8_t flags = Load8(data + 187);
    bool set = (Load32(Load32(definition + 164)) >> 3) & 1;
    stores.Store8(data + 187, set ? uint8_t(flags | 4) : uint8_t(flags & 0xFB));
    return ctx.r3.u32;
})

// object_reset_real_448(r3 object): the real +448 = the definition's +568
// when bit 3 of the object's +4 flags is set, else its +556 (name
// unconfirmed).
H3_REPLACE_STORES(82342748, object_reset_real_448, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    uint32_t source = ((Load32(data + 4) >> 3) & 1) ? definition + 568 : definition + 556;
    stores.Store32(data + 448, objects::FloatRegisterBits(Load32(source)));
    return ctx.r3.u32;
})

// object_slot_reset_real_456(r3 object, r4 s16 slot, r5 u8 flag): when
// the definition's slot entry (+1120 block, 308 bytes) has a +220 real
// above 0 and its bit 4 equals flag, sets the object's slot real +456 +
// 52 * slot to 1.0 (name unconfirmed).
H3_REPLACE_STORES(82350348, object_slot_reset_real_456, {
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t entry = Load32(DefinitionTag(data) + 1120) + uint32_t(slot * 308);
    double zero = objects::LoadFloat(kRealZero);
    if (!(double(objects::LoadFloat(entry + 220)) > zero))
        return ctx.r3.u32;
    bool bit = (Load32(entry) >> 4) & 1;
    bool flag = (ctx.r5.u32 & 0xFF) != 0;
    if (bit != flag)
        return ctx.r3.u32;
    stores.Store32(data + uint32_t(slot * 52) + 456, objects::FloatRegisterBits(Load32(kRealOne)));
    return ctx.r3.u32;
})

// object_set_clamped_range(r3 object, r5 s16 low, r6 s16 high): when the
// definition has a +1092 block, stores min(max(low, 0), block +10) at
// +574 and min(max(high - that, 0), block +12) at +570 (u16s; the minimum
// keeps the block's halfword) (name unconfirmed).
H3_REPLACE_STORES(8234B418, object_set_clamped_range, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t definition = DefinitionTag(data);
    if (int32_t(Load32(definition + 1092)) <= 0)
        return ctx.r3.u32;
    uint32_t block = Load32(definition + 1096);
    int32_t low = int16_t(uint16_t(ctx.r5.u32));
    if (low < 0)
        low = 0;
    low = int16_t(uint16_t(low));
    int32_t span = int32_t(int16_t(uint16_t(ctx.r6.u32))) - low;
    if (span < 0)
        span = 0;
    span = int16_t(uint16_t(span));
    uint16_t limit = Load16(block + 10);
    stores.Store16(data + 574, low > int16_t(limit) ? limit : uint16_t(low));
    limit = Load16(block + 12);
    stores.Store16(data + 570, span > int16_t(limit) ? limit : uint16_t(span));
    return ctx.r3.u32;
})

// object_set_model_state_tags(r3 object, r4 u8 alternate): writes the
// record at data + s16 +1022: +0 = the model's (definition +64) tag at
// +228 (alternate, when not NONE) or +212, +4 = that tag's +32, +8 = the
// model's +236; nothing when the chosen tag is NONE (name unconfirmed).
H3_REPLACE_STORES(82353218, object_set_model_state_tags, {
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 1022)));
    uint32_t model = objects::RawTagAddress(Load32(DefinitionTag(data) + 64));
    uint32_t tag = kNone;
    if (ctx.r4.u32 & 0xFF)
        tag = Load32(model + 228);
    if (tag == kNone)
    {
        tag = Load32(model + 212);
        if (tag == kNone)
            return ctx.r3.u32;
    }
    uint32_t value = Load32(objects::RawTagAddress(tag) + 32);
    stores.Store32(record, tag);
    stores.Store32(record + 4, value);
    stores.Store32(record + 8, Load32(model + 236));
    return ctx.r3.u32;
})

// object_looping_sound_clear_flag(r3 object, r4 sound): when the looping
// sounds array (TLS 4) is valid, the object has a +336 record whose +116
// kind (0..2) selects a 300-byte descriptor at 0x8279D458 with entries,
// and the record's descriptor entry (+52 offset, +176) holds sound r4's
// +12 handle (0x827D1F0C array, 192-byte elements) at +64, clears bit 2 of
// that entry's byte +91. r3 = object_try_and_get_and_verify_type(object,
// all types) (name unconfirmed).
namespace
{
    // object_looping_sound_clear_flag's body (82200008; its LR / frame not
    // recorded here: the caller records them).
    uint32_t LoopingSoundClearFlag(GuestStores& stores, const PPCContext& ctx, uint32_t object, uint32_t sound)
    {
        uint32_t data = 0;
        uint32_t header = h3::native::cseries::DatumTryAndGet(objects::TlsSlot(ctx, objects::kTlsObjects), object);
        if (header != 0 && objects::ShiftBit(Load8(header + 3)) != 0)
            data = Load32(header + 12);
        if (Load8(objects::TlsSlot(ctx, kTlsLoopingSounds) + 41) == 0 || data == 0)
            return data;
        if (Load16(Data(ctx, object) + 336) == 0xFFFF)
            return data;
        uint32_t record = data + uint32_t(int32_t(LoadS16(data + 336)));
        if (record == 0)
            return data;
        uint32_t kind = Load32(record + 116);
        constexpr uint32_t kSoundArray = 0x827D1F0C;   // lis -32131 = 0x827D0000 + 7948
        constexpr uint32_t kDescriptors = 0x8279D458;  // lis -32134 = 0x827A0000 - 11176
        uint32_t handle = Load32(Load32(Load32(kSoundArray) + 68) + (sound & 0xFFFF) * 192 + 12);
        if (kind > 2)
            return data;
        uint32_t descriptor = kind * 300 + kDescriptors;
        if (descriptor == 0 || int32_t(Load32(descriptor + 56)) <= 0)
            return data;
        uint32_t entry = Load32(descriptor + 52) + record + 176;
        if (entry == 0 || Load32(entry + 64) != handle)
            return data;
        stores.Store8(entry + 91, uint8_t(Load8(entry + 91) & 0xFB));
        return data;
    }
}

H3_REPLACE_STORES(82200008, object_looping_sound_clear_flag, {
    return LoopingSoundClearFlag(stores, ctx, ctx.r3.u32, ctx.r4.u32);
})

// object_looping_sound_release(r3 object, r4 sound) -> r3: LR, r31 and the
// 96-byte frame recorded. r3 not NONE -> object_looping_sound_clear_flag
// (LoopingSoundClearFlag; its LR 0x82200130 and back chain recorded),
// r3 = its result. Then the first of TLS 448's 32 16-byte slots whose +8
// is r4 gets +8 = NONE (name unconfirmed).
H3_REPLACE_STORES(82200110, object_looping_sound_release, {
    uint32_t sp = ctx.r1.u32, frame = sp - 96, sound = ctx.r4.u32;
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

// objects_pool_connect(r3 pool): stores the objects memory pool in TLS 8,
// then (when the objects array (TLS 168) exists and its +41 valid byte is
// set) points every active object header's +12 data at pool + its +8
// offset (0 for offset 0, or for every header when the pool is 0), storing
// only changed ones. r3 = the pool on an early return, else 0 (the
// iterator's last result) (name unconfirmed).
H3_REPLACE_STORES(82317548, objects_pool_connect, {
    uint32_t pool = ctx.r3.u32;
    uint32_t tls = Load32(ctx.r13.u32);
    stores.Store32(tls + 8, pool);
    uint32_t array = Load32(tls + objects::kTlsObjects);
    if (array == 0 || Load8(array + 41) == 0)
        return pool;
    int32_t end = int32_t(Load32(array + 56));
    uint32_t elements = Load32(array + 68), size = Load32(array + 36);
    for (int32_t index = 0; index < end; index++)
    {
        uint32_t word = Load32(Load32(array + 72) + uint32_t(index >> 5) * 4);
        if (!((word >> (uint32_t(index) & 31)) & 1))
            continue;
        uint32_t header = elements + size * uint32_t(index);
        if (pool == 0)
        {
            stores.Store32(header + 12, 0);
            continue;
        }
        uint32_t offset = Load32(header + 8);
        uint32_t address = offset != 0 ? offset + pool : 0;
        if (Load32(header + 12) != address)
            stores.Store32(header + 12, address);
    }
    return 0;
})

// object_update_linked_flag_352(r3 object) -> r3, or the table entry it
// updated. Byte +352 bit 1 = whether byte +353 is set and the object at
// +364 has a +380 other than NONE. Then for a weapon (header type 2) with
// u16 +372 bit 6, while TLS 100 +0x13D4C is 1..10 with a non-null entry in
// the 0x827C5F00 table: the last of TLS 100's 16-byte entries (count
// +0x13D50, entries from +0x13D54) whose +0 is this object (8220A238,
// inlined) gets +12 = its +8 object's +380 (unless +8 is NONE). No entry:
// the original reads address 8, so it runs (name unconfirmed).
H3_REPLACE_STORES(8235CC78, object_update_linked_flag_352, {
    constexpr uint32_t kTlsSlot100 = 100;
    constexpr uint32_t kModeOffset = 0x13D4C, kCountOffset = 0x13D50, kEntriesOffset = 0x13D54;
    constexpr uint32_t kModeTable = 0x827C5F00;  // lis -32132 = 0x827C0000 + 24320
    uint32_t object = ctx.r3.u32;
    uint32_t header = Header(ctx, object), data = Load32(header + 12);
    bool linked = false;
    if (Load8(data + 353) != 0)
        linked = Load32(Data(ctx, Load32(data + 364)) + 380) != kNone;
    uint8_t flags = Load8(data + 352);
    stores.Store8(data + 352, linked ? uint8_t(flags | 2) : uint8_t(flags & 253));
    uint32_t type = Load8(header + 3) & 63u;  // slw: 32-63 give 0
    if (type >= 32 || ((1u << type) & 4) == 0)
        return object;
    if (((Load16(data + 372) >> 6) & 1) == 0)
        return object;
    uint32_t table = objects::TlsSlot(ctx, kTlsSlot100);
    int32_t mode = int32_t(Load32(table + kModeOffset));
    if (mode < 1 || mode > 10 || Load32(kModeTable + uint32_t(mode) * 4) == 0)
        return object;
    int32_t count = int32_t(Load32(table + kCountOffset));
    uint32_t entry = 0;
    for (int32_t i = 0; i < count; i++)
        if (Load32(table + kEntriesOffset + uint32_t(i) * 16) == object)
            entry = table + kEntriesOffset + uint32_t(i) * 16;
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

// object_motion_state_update(r3 state, r4 source, r5 u8 a, r6 u8 b, r7 u8
// c, f1 x, f2 y) -> state + 92 (memcpy's result). Copies source +36 / +40
// to +84 / +88, source +44..+95 to +92 (memcpy), source +108..+119 to
// +144; +156 = x, +172 = 0, byte +176 = c, +160..+168 = +260..+268, byte
// +4 = 1. y = 0 when state +12 bit 2. When bit 2 of the word at state +8
// is set and a is 0: the 2D vector at +236 (shortened to length 1 when
// longer), each component snapped to its sign when within 0x820009D0 of
// it; then from the game globals' +348 block g (by whether x' > 0, g +4 /
// +20 or g +8 / +24): +340 = g.p (1 - y) + g.q y, +344 / +352 likewise
// from g +12 / +28 and +16 / +32, +348 = 0, +356 = g +36; with b,
// +340 = g +0 (x' > 0) or 0 and +344 = 0; then +340 x= x', +344 x= y';
// +160..+168 = +284..+292. Otherwise +352 = the real at 0x82021684 unless
// state +12 has bit 4 or bit 2 (name unconfirmed).
H3_REPLACE_STORES(820E6E60, object_motion_state_update, {
    constexpr uint32_t kSnapThreshold = 0x820009D0;  // lis -32256 = 0x82000000 + 2512
    constexpr uint32_t kIdleReal = 0x82021694;       // 0x820221FC - 2920
    constexpr uint32_t kGameGlobals = 0x827CF604;    // lis -32131 - 2556
    uint32_t state = ctx.r3.u32, source = ctx.r4.u32;
    uint8_t a = uint8_t(ctx.r5.u32), b = uint8_t(ctx.r6.u32), c = uint8_t(ctx.r7.u32);
    double x = ctx.f1.f64, y = ctx.f2.f64;
    if (state < source + 128 && source < state + 360)
        return std::nullopt;  // the copies would change what it reads
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    auto single = [](double value) { return objects::Single(value); };
    auto storeReal = [&](uint32_t address, double value) { stores.Store32(address, objects::SingleBits(value)); };
    if (run == Run::Check)
        stores.Watch(state + 4, 1);
    stores.Store32(state + 84, Load32(source + 36));
    stores.Store32(state + 88, Load32(source + 40));
    for (uint32_t i = 0; i < 52; i += 4)
        stores.Store32(state + 92 + i, Load32(source + 44 + i));
    uint32_t flags = Load32(state + 12);
    double zero = real(kRealZero), one = real(kRealOne);
    uint32_t saved0 = Load32(state + 260), saved1 = Load32(state + 264), saved2 = Load32(state + 268);
    stores.Store32(state + 144, Load32(source + 108));
    stores.Store32(state + 148, Load32(source + 112));
    storeReal(state + 156, single(x));
    storeReal(state + 172, zero);
    stores.Store8(state + 176, c);
    stores.Store32(state + 160, saved0);
    stores.Store32(state + 164, saved1);
    stores.Store8(state + 4, 1);
    stores.Store32(state + 152, Load32(source + 116));
    stores.Store32(state + 168, saved2);
    if (flags & 4)
        y = zero;
    bool active = ((Load32(Load32(state + 8)) >> 2) & 1) != 0 && a == 0;
    if (!active)
    {
        if ((flags & 16) == 0 && (flags & 4) == 0)
            stores.Store32(state + 352, Load32(kIdleReal));
        return state + 92;
    }
    double v0 = real(state + 236), v1 = real(state + 240);
    uint32_t g = Load32(Load32(kGameGlobals) + 348);
    double length2 = single(v0 * v0);
    length2 = single(v1 * v1 + length2);
    if (length2 > one)  // fcmpu + ble: NaN isn't normalized
    {
        double scale = single(one / single(std::sqrt(length2)));
        v0 = single(scale * v0);
        v1 = single(scale * v1);
    }
    double threshold = real(kSnapThreshold);
    auto snap = [&](double v) {
        double sign = v == zero ? 0.0 : (!(v < zero) ? 1.0 : -1.0);
        double distance = single(std::fabs(v) - threshold);
        return single(distance >= 0.0 ? sign : v);
    };
    double s0 = snap(v0), s1 = snap(v1);
    double rest = single(one - y);
    bool positive = s0 > zero;  // fcmpu + ble: NaN isn't positive
    double p = real(g + (positive ? 4 : 8)), q = real(g + (positive ? 20 : 24));
    double out340 = single(p * rest + single(q * y));
    storeReal(state + 340, out340);
    storeReal(state + 348, zero);
    double out344 = single(real(g + 12) * rest + single(real(g + 28) * y));
    storeReal(state + 344, out344);
    storeReal(state + 352, single(real(g + 16) * rest + single(real(g + 32) * y)));
    stores.Store32(state + 356, Load32(g + 36));
    if (b != 0)
    {
        out340 = positive ? real(g) : zero;
        storeReal(state + 340, out340);
        out344 = zero;
        storeReal(state + 344, out344);
    }
    storeReal(state + 340, single(out340 * s0));
    storeReal(state + 344, single(out344 * s1));
    stores.Store32(state + 160, Load32(state + 284));
    stores.Store32(state + 164, Load32(state + 288));
    stores.Store32(state + 168, Load32(state + 292));
    return state + 92;
})

// object_apply_frame_event(r3 object, r4 event iterator) -> r3, or object
// data + 1136 when it applied the event. Needs the object's +160 element
// of the 0x828C425C array (as object_frame_event_iterator_next walks it),
// +172 bit 9 clear, and the iterator's group (s16 +8, not 0xFFFF) and
// entry (s16 +10) in range; the entry (68 bytes) is then applied:
// its +0 handle by its top 3 bits, 1: +1104 = its low half, +1112 = NONE;
// 3: +1104 = bits 16-28, +1112 = its low half; either way +1116 / +1120 =
// NONE, s16 +1098 = s8 entry +67, u16 +1110 / +1108 = 0xFFFF. Else, when
// the object at entry +20 has +4 bit 22: +1112 / +1104 / +1120 = NONE,
// +1116 = that object, +1098, +1108, +1110 as before. Then +1148 = entry
// +24..+32, +1136 = entry +36..+44 normalized (820D93F8: below 1e-4 the
// words at 0x8203AAE4), u16 +1096 |= 8, +1124 = +1148 (names
// unconfirmed).
H3_REPLACE_STORES(8210D7C8, object_apply_frame_event, {
    constexpr uint32_t kFrameEventArray = 0x828C425C;  // lis -32116 + 16988
    constexpr uint32_t kFallbackVector = 0x8203AAE4;   // lis -32252 - 21816 + 28
    constexpr uint32_t kEpsilon = 0x8202490C;          // 1e-4
    uint32_t object = ctx.r3.u32, event = ctx.r4.u32;
    uint32_t data = Data(ctx, object);
    uint32_t index = Load32(data + 160);
    if (index == kNone || ((Load32(data + 172) >> 9) & 1) || Load16(event + 8) == 0xFFFF)
        return object;
    uint32_t element = Load32(Load32(kFrameEventArray) + 68) + (index & 0xFFFF) * 144;
    int32_t group = LoadS16(event + 8), entryIndex = LoadS16(event + 10);
    if (group < 0 || group >= int32_t(Load32(element + 36)) || entryIndex < 0)
        return object;
    uint32_t groupAt = Load32(element + 32) + uint32_t(group) * 72;
    if (entryIndex >= int32_t(Load32(groupAt + 4)))
        return object;
    uint32_t entry = Load32(groupAt) + uint32_t(entryIndex) * 68;
    if (entry == 0)
        return object;
    uint16_t node = uint16_t(int16_t(int8_t(Load8(entry + 67))));
    uint32_t handle = Load32(entry);
    bool applied = false;
    if (handle != kNone)
    {
        uint32_t kind = handle >> 29, low = handle & 0xFFFF;
        if (kind == 1 || kind == 3)
        {
            stores.Store32(data + 1112, kind == 3 ? low : kNone);
            stores.Store32(data + 1104, kind == 3 ? (handle >> 16) & 0x1FFF : low);
            stores.Store32(data + 1116, kNone);
            stores.Store32(data + 1120, kNone);
            stores.Store16(data + 1098, node);
            stores.Store16(data + 1110, 0xFFFF);
            stores.Store16(data + 1108, 0xFFFF);
            applied = true;
        }
    }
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
    double squared = objects::Single(y * y);
    squared = objects::Single(x * x + squared);
    squared = objects::Single(z * z + squared);
    double length = objects::Single(std::sqrt(squared));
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
    stores.Store16(data + 1096, uint16_t(Load16(data + 1096) | 8));
    for (uint32_t i = 0; i < 3; i++)
        stores.Store32(data + 1124 + i * 4, point[i]);
    return data + 1136;
})

// global_slot_mask_claim(r3 owner) -> r3: clears the owner's 7-word mask
// (+144..+168) out of the global mask at 0x82832A68 (lis -32125 + 10856),
// then sets the bit of the owner's s32 +132 in it (name unconfirmed).
H3_REPLACE_STORES(82178708, global_slot_mask_claim, {
    constexpr uint32_t kGlobalMask = 0x82832A68;
    uint32_t owner = ctx.r3.u32;
    StoreOverlay memory(stores);
    for (uint32_t i = 0; i < 28; i += 4)
        memory.Store32(kGlobalMask + i, memory.Load32(kGlobalMask + i) & ~memory.Load32(owner + 144 + i));
    int32_t bit = int32_t(memory.Load32(owner + 132));
    uint32_t word = kGlobalMask + uint32_t(bit >> 5) * 4;
    memory.Store32(word, memory.Load32(word) | (1u << (uint32_t(bit) & 31)));
    return owner;
})

// impulse_accumulate_scaled(r3 source, f1 scale, r5 out) -> r3: when the
// source's u16 +130 has bit 1, its byte +69 is set, +52 isn't NONE and
// u16 +62 is below 0x8000: out +16..+24 += source +164..+172 x (+80 x
// scale) (name unconfirmed).
H3_REPLACE_STORES(82110730, impulse_accumulate_scaled, {
    uint32_t source = ctx.r3.u32, out = ctx.r5.u32;
    if ((Load16(source + 130) & 2) == 0)
        return source;
    if (Load8(source + 69) == 0 || Load32(source + 52) == kNone || Load16(source + 62) >= 0x8000)
        return source;
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    double factor = objects::Single(real(source + 80) * ctx.f1.f64);
    double dx = objects::Single(factor * real(source + 164));
    double dy = objects::Single(real(source + 168) * factor);
    double dz = objects::Single(real(source + 172) * factor);
    double x = real(out + 16), y = real(out + 20), z = real(out + 24);
    stores.Store32(out + 16, objects::SingleBits(objects::Single(x + dx)));
    stores.Store32(out + 20, objects::SingleBits(objects::Single(y + dy)));
    stores.Store32(out + 24, objects::SingleBits(objects::Single(z + dz)));
    return source;
})

// object_get_first_marked_entry(r3 object, r4 out u16) -> 1 when found.
// With data +276 bit 2: the first 8-byte entry (count s16 +326 / 8, at
// data + s16 +328) whose u16 +4 has low 12 bits set; *out = those bits,
// else 0xFFFF (out may be 0) (name unconfirmed).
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
            uint32_t bits = Load16(entries + uint32_t(i) * 8 + 4) & 0xFFF;
            if (bits != 0)
            {
                found = true;
                value = uint16_t(bits);
                break;
            }
        }
    }
    if (out != 0)
    {
        if (run == Run::Check && out >= 0x10000)
            stores.Watch(out, 2);
        stores.Store16(out, found ? value : uint16_t(0xFFFF));
    }
    return found ? 1u : 0u;
})

// object_set_damage_reals(r3 object, r4 real or 0, r5 real or 0) -> the
// object's damage info (object_get_damage_info 820DE6A0, inlined: the
// definition's +64 tag's +140 when its +136 is positive, else 0). Data
// +240 / +244 = *r4 / *r5, or the damage info's +40 / +124 (0 without
// one); +248 / +252 = 1 when those are above 0 (NaN gives 0), else 0
// (name unconfirmed).
H3_REPLACE_STORES(823362D8, object_set_damage_reals, {
    uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    uint32_t data = Data(ctx, object);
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
    uint32_t zeroBits = Load32(kRealZero), oneBits = Load32(kRealOne);
    uint32_t first = info != 0 ? Load32(info + 40) : zeroBits;
    uint32_t second = info != 0 ? Load32(info + 124) : zeroBits;
    if (a != 0)
        first = Load32(a);
    if (b != 0)
        second = Load32(b);
    // fcmpu + ble: NaN doesn't count as above 0.
    auto positive = [](uint32_t bits) { float f; std::memcpy(&f, &bits, 4); return double(f) > 0.0; };
    stores.Store32(data + 240, objects::FloatRegisterBits(first));
    stores.Store32(data + 244, objects::FloatRegisterBits(second));
    stores.Store32(data + 248, positive(first) ? oneBits : zeroBits);
    stores.Store32(data + 252, positive(second) ? oneBits : zeroBits);
    return info;
})

namespace
{
    // lis -32252 = 0x82040000 - 21896 (0.001); lis -32250 = 0x82060000 -
    // 30980 (3.0625: 1.75 squared).
    constexpr uint32_t kRealThousandth = 0x8203AA78;
    constexpr uint32_t kRealStillSpeedSquared = 0x820586FC;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }

    // The squared length of the object's +120 vector (its velocity,
    // probably), in the originals' order: y * y, then x * x + that, then z
    // * z + that, each rounded to single.
    double VelocitySquared(uint32_t data)
    {
        double y = Real(data + 124), x = Real(data + 120), z = Real(data + 128);
        double sum = objects::Single(y * y);
        sum = objects::Single(x * x + sum);
        return objects::Single(z * z + sum);
    }
}

// object_slot_reset(r3 object, r4 s16 slot): clears the slot's (+388 +
// 52 * slot) bytes +436 / +437 and u16 +442; unless bit 11 of the
// definition's slot entry (+1120, 308 bytes) is set, then
// object_slot_set_flag_440(object, slot, 0) (sub_8234D358, the tail call,
// inlined: clears bit 0 of u16 +440; slot NONE does nothing) (name
// unconfirmed).
H3_REPLACE_STORES(8234E840, object_slot_reset, {
    uint32_t object = ctx.r3.u32;
    int32_t slot = int16_t(uint16_t(ctx.r4.u32));
    uint32_t data = Data(ctx, object);
    uint32_t at = data + uint32_t(slot * 52);
    uint32_t entries = Load32(DefinitionTag(data) + 1120);
    stores.Store8(at + 436, 0);
    stores.Store16(at + 442, 0);
    stores.Store8(at + 437, 0);
    if ((Load32(entries + uint32_t(slot * 308)) >> 11) & 1)
        return object;
    if (slot == -1)
        return object;
    stores.Store16(at + 440, uint16_t(Load16(at + 440) & 0xFFFE));
    return object;
})

// object_reset_record_32(r3 object): when the u16 +32 of the record at
// data + s16 +358 isn't NONE, it becomes NONE, its bytes +34 / +35 0 and
// the object's real +1684 0.0 (0x8202251C) (name unconfirmed).
H3_REPLACE_STORES(82382F48, object_reset_record_32, {
    uint32_t object = ctx.r3.u32;
    uint32_t data = Data(ctx, object);
    uint32_t record = data + uint32_t(int32_t(LoadS16(data + 358)));
    if (Load16(record + 32) == 0xFFFF)
        return object;
    stores.Store16(record + 32, 0xFFFF);
    stores.Store8(record + 34, 0);
    stores.Store8(record + 35, 0);
    stores.Store32(data + 1684, objects::FloatRegisterBits(Load32(kRealZero)));
    return object;
})

// object_update_still_ticks(r3 u8 *counter, r4 object, f1 speed, r6 u8
// ignore speed): *counter = 0 when |speed| > 0.001 (unless r6), when the
// u16 +1104 has all of the definition's (+976) count of low bits set, or
// when the squared +120 velocity > 3.0625; else it counts up to 254. The
// original's |speed| is fsel over a table (-1.0 / 1.0 at 0x820585D0 by
// the fcmpu's lt bit): -f1 when f1 < 0, else f1 (NaN too, so it isn't
// moving) (name unconfirmed).
H3_REPLACE_STORES(82366898, object_update_still_ticks, {
    uint32_t counter = ctx.r3.u32;
    uint32_t data = Data(ctx, ctx.r4.u32);
    double speed = ctx.f1.f64;
    double magnitude = speed < Real(kRealZero) ? -speed : speed;
    bool moving = magnitude > Real(kRealThousandth);
    uint8_t value = 0;
    if (!moving || (ctx.r6.u32 & 0xFF) != 0)
    {
        uint32_t mask = objects::ShiftBit(Load32(DefinitionTag(data) + 976)) - 1;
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

// object_damp_velocity_against_normal(r3 object, f1 scale, r4 direction,
// r5 velocity in / out): when the definition's +976 count is positive,
// scale > 0 (not NaN), more than half of those low bits of u16 +1104 are
// clear, and dot(direction, velocity) < 0 (not NaN): velocity = n * dot +
// (velocity - n * dot) * scale, n the object's +108 vector. r3 = the
// last bit tested ((1 << (count - 1)) & +1104) once the bits are counted,
// else the object (name unconfirmed).
H3_REPLACE_STORES(823665F0, object_damp_velocity_against_normal, {
    uint32_t object = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    uint32_t data = Data(ctx, object);
    int32_t count = int32_t(Load32(DefinitionTag(data) + 976));
    if (count <= 0)
        return object;
    double zero = Real(kRealZero), scale = ctx.f1.f64;
    if (!(scale > zero))
        return object;
    if (count > int32_t(kMaxChain))
        return std::nullopt;
    uint32_t flags = Load16(data + 1104);
    uint32_t r3 = 0;
    int32_t clear = 0;
    for (int32_t i = 0; i < count; i++)
    {
        r3 = objects::ShiftBit(uint32_t(i)) & flags;
        if (r3 == 0)
            clear++;
    }
    if (clear <= (count >> 1))
        return r3;
    double b8 = Real(b + 8), b4 = Real(b + 4), b0 = Real(b + 0);
    double dot = objects::Single(Real(a + 8) * b8);
    dot = objects::Single(Real(a + 4) * b4 + dot);
    dot = objects::Single(Real(a + 0) * b0 + dot);
    if (!(dot < zero))
        return r3;
    double n0 = objects::Single(Real(data + 108) * dot);
    double n4 = objects::Single(Real(data + 112) * dot);
    double n8 = objects::Single(Real(data + 116) * dot);
    double t0 = objects::Single(objects::Single(b0 - n0) * scale);
    double t4 = objects::Single(objects::Single(b4 - n4) * scale);
    double t8 = objects::Single(objects::Single(b8 - n8) * scale);
    Watch(stores, run, b, 12);
    stores.Store32(b + 0, objects::SingleBits(t0 + n0));
    stores.Store32(b + 4, objects::SingleBits(t4 + n4));
    stores.Store32(b + 8, objects::SingleBits(t8 + n8));
    return r3;
})

// object_update_flag_1096_bit_4(r3 object, r4 u8 force) -> 1 when it
// reset the +496 vector, else 0. Clears bit 4 of u16 +1096; when the
// definition's +248 has bit 28 and (force, +392 bit 11, or real +992 > 0:
// NaN doesn't count), sets it again when +992 > +996; with force or +392
// bit 11 also copies (1, 0, 0) (0x8203AACC: lis -32252 = 0x82040000 - 21816 + 4)
// to +496 (name unconfirmed).
H3_REPLACE_STORES(820F0D58, object_update_flag_1096_bit_4, {
    constexpr uint32_t kResetVector = 0x8203AACC;
    uint32_t data = Data(ctx, ctx.r3.u32);
    uint32_t tag = DefinitionTag(data);
    bool forced = (ctx.r4.u32 & 0xFF) != 0 || (Load32(data + 392) & 0x800) != 0;
    uint16_t flags = uint16_t(Load16(data + 1096) & 0xFFEF);
    stores.Store16(data + 1096, flags);
    if (((Load32(tag + 248) >> 28) & 1) == 0)
        return 0;
    if (!forced && !(Real(data + 992) > Real(kRealZero)))
        return 0;
    bool above = Real(data + 992) > Real(data + 996);
    stores.Store16(data + 1096, above ? uint16_t(flags | 16) : flags);
    if (!forced)
        return 0;
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(data + 496 + i, Load32(kResetVector + i));
    return 1;
})
