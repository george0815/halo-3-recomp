// What characters say: may they speak now, and tidying up after they have spoken.
//
// The first function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not
// from the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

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

// Gives which sound belongs to something one can't help saying (a cry of pain, for example).
//   In:  r3 which one
//   Out: r3 = number of the sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8251E658, ai_dialogue_get_involuntary_vocalization, {
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // From the game's globals to the AI's, and from there to the file about speaking
    const auto& aiGlobals = globals->globals.ai_globals;
    if (aiGlobals.storedCount <= 0)
        return 0xFFFFFFFFu;
    if (aiGlobals.count <= 0)
        return std::nullopt;
    // The file may be missing: then there is nothing to say
    uint32_t dialogue = aiGlobals[0].global_dialogue_tag.datum;
    if (dialogue == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    if (!h3::native::tags::TagSlotAddress(dialogue & 0xFFFF))
        return 0xFFFFFFFFu;
    // The list of what is said without wanting to: cries of pain and the like
    const host::ai_dialogue_globals_tag* tag =
        h3::native::tags::TagBySlotOf<host::ai_dialogue_globals_tag>(dialogue & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& involuntary = tag->ai_dialogue_globals.involuntary_data;
    // Is there one with this number?
    int32_t index = int16_t(ctx.r3.u32);
    if (index < 0 || index >= involuntary.storedCount)
        return 0xFFFFFFFFu;
    if (index >= involuntary.count)
        return std::nullopt;
    return uint32_t(uint16_t(involuntary[index].involuntary_vocalization_index));
})

// Takes everything that was said to the end off a list.
//   In:  r3 owner {+2000 first in the list, +2004 how many}
//   Out: r3 is what the original leaves there
// (name unconfirmed)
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
    // "link" is where the handle of the next one stands
    uint32_t link = owner + 2000;
    for (uint32_t steps = 0; memory.Load32(link) != objects::kNone; steps++)
    {
        if (steps > kMaxRecords)
            return std::nullopt;
        uint32_t handle = memory.Load32(link);
        uint32_t record = memory.Load32(array + 68) + (handle & 0xFFFF) * 92;
        // Not over yet: on to the next
        if (memory.Load8(record + 80) == 0)
        {
            link = record + 88;
            continue;
        }
        uint32_t next = memory.Load32(record + 88);
        // Over. Does its speaker still point to it?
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
        // Let the one before point to the next
        memory.Store32(link, next);
        memory.Store16(owner + 2004, uint16_t(memory.Load16(owner + 2004) - 1));
    }
    return result;
})

// Whether a unit can say something now, or is just saying something more important.
//   In:  r3 unit; r4 how important, 0 to 15; r5 what (number in its voice), or NONE; r7 where the sound is, or where
//        to put it, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(823523F8, unit_speech_can_start, {
    namespace objects = h3::native::objects;
    uint32_t object = ctx.r3.u32, inOut = ctx.r7.u32;
    int32_t priority = int16_t(uint16_t(ctx.r4.u32));
    int32_t index = int16_t(uint16_t(ctx.r5.u32));
    uint32_t data = objects::ObjectData(ctx, object);
    // A part of the unit's data is only for speaking
    uint32_t speech = data + uint32_t(int32_t(objects::LoadS16(data + 1022)));
    uint32_t datum = objects::kNone;
    // Do we know the sound already?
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
        // No: what the voice has for this number
        uint32_t record = objects::Load32(speech);
        if (record != objects::kNone)
        {
            uint32_t tag = objects::RawTagAddress(record);
            // Look it up in the unit's voice
            if (index >= 0 && index < int32_t(objects::Load32(tag + 20)))
                datum = objects::Load32(objects::Load32(tag + 24) + uint32_t(index) * 24 + 20);
        }
        decide = datum != objects::kNone;
    }
    // The dead don't speak, except for 15: their last cry
    if (decide && (((objects::Load32(data + 276) >> 2) & 1) == 0 || priority == 15))
    {
        // How important is what it says now?
        int32_t current = objects::LoadS8(speech + 14);
        if (current == 0)
            result = 1;
        // 12 may cut off some of the others, 13 and 14 also what is just as important
        else if (priority == 12)
            result = (current < 10 || objects::Load8(speech + 77) != 0) ? (priority > current ? 1u : 0u) : 0u;
        else if (priority == 13 || priority == 14)
            result = priority >= current ? 1u : 0u;
        // Ordinary talk doesn't cut off ordinary talk
        else if (priority < 11 && current < 11)
            result = 0;
        else
            result = priority > current ? 1u : 0u;
    }
    // Tell the caller which sound it is
    if (inOut != 0)
    {
        if (run == h3::native::Run::Check && inOut >= 0x10000)
            stores.Watch(inOut, 4);
        stores.Store32(inOut, datum);
    }
    return result;
})

#endif
