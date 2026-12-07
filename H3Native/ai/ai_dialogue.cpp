// AI dialogue globals lookups, decompiled to read the host tag cache
// (docs/ROADMAP.md 6.3 milestone A; replace.h for the mechanism).
//
// The game globals' AI Globals (element 0) reference the global dialogue
// tag ('adlg').

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/data_array.h"
#include "cseries/store_overlay.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"

namespace
{
    namespace host = h3::native::tags::host;
}

// ai_dialogue_get_involuntary_vocalization(r3 s16 index) -> the global
// dialogue's Involuntary Data[index] vocalization index (u16), or NONE (-1)
// when there is no dialogue tag or the index is outside the block.
H3_REPLACE_INT(8251E658, ai_dialogue_get_involuntary_vocalization, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& aiGlobals = globals->globals.ai_globals;
    if (aiGlobals.storedCount <= 0)
        return 0xFFFFFFFFu;
    if (aiGlobals.count <= 0)
        return std::nullopt;
    uint32_t dialogue = aiGlobals[0].global_dialogue_tag.datum;
    if (dialogue == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    if (!h3::native::tags::TagSlotAddress(dialogue & 0xFFFF))
        return 0xFFFFFFFFu;
    const host::ai_dialogue_globals_tag* tag =
        h3::native::tags::TagBySlotOf<host::ai_dialogue_globals_tag>(dialogue & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& involuntary = tag->ai_dialogue_globals.involuntary_data;
    int32_t index = int16_t(ctx.r3.u32);
    if (index < 0 || index >= involuntary.storedCount)
        return 0xFFFFFFFFu;
    if (index >= involuntary.count)
        return std::nullopt;
    return uint32_t(uint16_t(involuntary[index].involuntary_vocalization_index));
})

// ai_dialogue_purge_finished_vocalizations(r3 owner) -> the vocalization
// array when it deleted any record, else r3. Walks the owner's list of
// vocalization records (head word at +2000; records in the TLS 252 data
// array, 92 bytes each, next at +88): each record whose byte +80 is set is
// unlinked and deleted (datum_delete), the owner's u16 +2004 count goes
// down, and when its unit (+4) still points at it from the unit's speech
// record (unit data + s16 +1022, +20), that becomes NONE (names
// unconfirmed; the speech record is where hooks/event_payload_init.cpp's
// dialogue events end up).
H3_REPLACE_STORES(820D2FF0, ai_dialogue_purge_finished_vocalizations, {
    constexpr uint32_t kTlsVocalizations = 252;
    constexpr uint32_t kMaxRecords = 0x10000;
    using h3::native::cseries::StoreOverlay;
    namespace objects = h3::native::objects;
    uint32_t owner = ctx.r3.u32, result = ctx.r3.u32;
    uint32_t array = objects::TlsSlot(ctx, kTlsVocalizations);
    uint32_t objectElements = objects::Load32(objects::TlsSlot(ctx, objects::kTlsObjects) + 68);
    StoreOverlay memory(stores);
    if (run == h3::native::Run::Check && owner >= 0x10000)
        stores.Watch(owner + 2000, 6);
    uint32_t link = owner + 2000;
    for (uint32_t steps = 0; memory.Load32(link) != objects::kNone; steps++)
    {
        if (steps > kMaxRecords)
            return std::nullopt;
        uint32_t handle = memory.Load32(link);
        uint32_t record = memory.Load32(array + 68) + (handle & 0xFFFF) * 92;
        if (memory.Load8(record + 80) == 0)
        {
            link = record + 88;
            continue;
        }
        uint32_t next = memory.Load32(record + 88);
        uint32_t unit = memory.Load32(record + 4);
        if (unit != objects::kNone)
        {
            uint32_t data = memory.Load32(objectElements + (unit & 0xFFFF) * 16 + 12);
            uint32_t speech = data + uint32_t(int32_t(int16_t(memory.Load16(data + 1022))));
            if (memory.Load32(speech + 20) == handle)
                memory.Store32(speech + 20, objects::kNone);
        }
        if (!h3::native::cseries::DatumDelete(memory, array, handle))
            return std::nullopt;
        result = array;
        memory.Store32(link, next);
        memory.Store16(owner + 2004, uint16_t(memory.Load16(owner + 2004) - 1));
    }
    return result;
})

// unit_speech_can_start(r3 unit, r4 s16 priority, r5 s16 index, r7 in /
// out datum or null) -> 1 when the unit's speech record (data + s16 +1022)
// lets a vocalization of this priority start, else 0. The datum: *r7
// unless r7 is null or *r7 is NONE, then (index not NONE) the +20 of the
// record's tag's 24-byte entry index (object_get_state_block_datum
// 82352358, inlined: the tag of the record's +0 datum, entries +24, count
// +20; NONE when out of range); a lookup that finds NONE answers 0. Then:
// 0 when +276 bit 2 is set and the priority isn't 15; 1 when the current
// priority (s8 record +14) is 0; priority 12 against a current >= 10
// with record byte +77 clear: 0; 13 / 14: priority >= current; both
// below 11: 0; else priority > current. *r7 = the datum (when r7 isn't
// null). The original's 128-byte frame (saved r28-r31, the datum at
// 80(r1)) is stack the native doesn't write (name unconfirmed).
H3_REPLACE_STORES(823523F8, unit_speech_can_start, {
    namespace objects = h3::native::objects;
    uint32_t object = ctx.r3.u32, inOut = ctx.r7.u32;
    int32_t priority = int16_t(uint16_t(ctx.r4.u32));
    int32_t index = int16_t(uint16_t(ctx.r5.u32));
    uint32_t data = objects::ObjectData(ctx, object);
    uint32_t speech = data + uint32_t(int32_t(objects::LoadS16(data + 1022)));
    uint32_t datum = objects::kNone;
    bool lookup = true;
    if (inOut != 0)
    {
        datum = objects::Load32(inOut);
        lookup = datum == objects::kNone;
    }
    uint32_t result = 0;
    bool decide = true;
    if (lookup && index != -1)
    {
        datum = objects::kNone;
        uint32_t record = objects::Load32(speech);
        if (record != objects::kNone)
        {
            uint32_t tag = objects::RawTagAddress(record);
            if (index >= 0 && index < int32_t(objects::Load32(tag + 20)))
                datum = objects::Load32(objects::Load32(tag + 24) + uint32_t(index) * 24 + 20);
        }
        decide = datum != objects::kNone;
    }
    if (decide && (((objects::Load32(data + 276) >> 2) & 1) == 0 || priority == 15))
    {
        int32_t current = objects::LoadS8(speech + 14);
        if (current == 0)
            result = 1;
        else if (priority == 12)
            result = (current < 10 || objects::Load8(speech + 77) != 0) ? (priority > current ? 1u : 0u) : 0u;
        else if (priority == 13 || priority == 14)
            result = priority >= current ? 1u : 0u;
        else if (priority < 11 && current < 11)
            result = 0;
        else
            result = priority > current ? 1u : 0u;
    }
    if (inOut != 0)
    {
        if (run == h3::native::Run::Check && inOut >= 0x10000)
            stores.Watch(inOut, 4);
        stores.Store32(inOut, datum);
    }
    return result;
})

#endif
