// What characters say: may they speak now, and tidying up after they have spoken.
//
// The first function reads the definitions ("tags") from the copy that this project has unpacked into C++ structures, not
// from the game's own memory. When our copy can't answer, it lets the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "tags/tag_cache.h"

#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82352358, object_get_state_block_datum);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::LoadS8;
    using h3::native::objects::TlsSlot;
    namespace host = h3::native::tags::host;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Call;
    using h3::native::GuestFrame;
}

// Gives which sound belongs to something one can't help saying (a cry of pain, for example).
//   In:  r3 which one
//   Out: r3 = number of the sound, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8251E658, ai_dialogue_get_involuntary_vocalization, {
    const host::globals_tag* globals = tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    // From the game's globals to the AI's, and from there to the file about speaking
    const auto& aiGlobals = globals->globals.ai_globals;
    if (aiGlobals.storedCount <= 0)
        return 0xFFFFFFFFu;
    if (aiGlobals.count <= 0)
        return std::nullopt;
    // The file may be missing: then there is nothing to say
    const uint32_t dialogue = aiGlobals[0].global_dialogue_tag.datum;
    if (dialogue == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    if (!tags::TagSlotAddress(dialogue & 0xFFFF))
        return 0xFFFFFFFFu;
    // The list of what is said without wanting to: cries of pain and the like
    const host::ai_dialogue_globals_tag* tag =
        tags::TagBySlotOf<host::ai_dialogue_globals_tag>(dialogue & 0xFFFF);
    if (!tag)
        return std::nullopt;
    const auto& involuntary = tag->ai_dialogue_globals.involuntary_data;
    // Is there one with this number?
    const int32_t index = int16_t(ctx.r3.u32);
    if (index < 0 || index >= involuntary.storedCount)
        return 0xFFFFFFFFu;
    if (index >= involuntary.count)
        return std::nullopt;
    return uint32_t(uint16_t(involuntary[index].involuntary_vocalization_index));
})

// Takes everything that was said to the end off a list.
//   In:  r3 owner {+2000 first in the list, +2004 how many}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(820D2FF0, ai_dialogue_purge_finished_vocalizations, {
    const uint32_t owner = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kLineBytes = 92;
    // "link" is where the handle of the next one stands: first in the owner, then in the line before
    for (uint32_t link = owner + 2000; Load32(link) != kNone;)
    {
        // A line that is said {+4 speaker, +80 (byte) over, +88 next}
        const uint32_t handle = Load32(link), array = TlsSlot(ctx, tls::kSpokenLines);
        const uint32_t line = Load32(array + 68) + (handle & 0xFFFF) * kLineBytes;
        if (Load8(line + 80) == 0)
        {
            link = line + 88;
            continue;
        }
        // Does its speaker still point to it? The part of a unit that is only for speaking is where +1022 says
        const uint32_t next = Load32(line + 88), speaker = Load32(line + 4);
        if (speaker != kNone)
        {
            const uint32_t speech = Data(ctx, speaker) + SignedShort(Data(ctx, speaker) + 1022);
            if (Load32(speech + 20) == handle)
                Store32(speech + 20, kNone);
        }
        // Delete it, and let the one before point to the next
        Call(ctx, base, datum_delete, array, handle);
        Store32(link, next);
        Store16(owner + 2004, Load16(owner + 2004) - 1);
    }
    return ctx.r3.u32;
})

// Whether a unit can say something now, or is just saying something more important.
//   In:  r3 unit; r4 how important, 0 to 15; r5 what (number in its voice), or NONE; r7 where the sound is, or where to put it, or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(823523F8, unit_speech_can_start, {
    const uint32_t unit = ctx.r3.u32, importance = ctx.r4.u32, what = ctx.r5.u32, soundAt = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    constexpr uint32_t kIsDead = 4;
    const uint32_t data = Data(ctx, unit), speech = data + SignedShort(data + 1022);
    uint32_t sound = soundAt != 0 ? Load32(soundAt) : kNone;
    Store32(frame.Address(0), sound);
    const auto CanStart = [&] {
        // We don't know the sound yet: what the voice has for this number
        if (sound == kNone && Signed16(what) != kNone)
        {
            Call(ctx, base, object_get_state_block_datum, unit, what, frame.Address(0));
            sound = Load32(frame.Address(0));
            if (sound == kNone)
                return false;
        }
        // The dead don't speak, except for 15: their last cry
        const int32_t wanted = int16_t(importance);
        if ((Load32(data + 276) & kIsDead) != 0 && wanted != 15)
            return false;
        // How important is what it says now? 0: nothing
        const int32_t now = int32_t(Signed8(Load8(speech + 14)));
        if (now == 0)
            return true;
        // 13 and 14 also cut off what is just as important
        if (wanted == 13 || wanted == 14)
            return wanted >= now;
        // 12 may cut off the important lines (10 and more) only if they allow it. Ordinary talk doesn't cut off ordinary talk
        if (wanted == 12 ? now >= 10 && Load8(speech + 77) == 0 : wanted < 11 && now < 11)
            return false;
        return wanted > now;
    };
    const bool canStart = CanStart();
    // Tell the caller which sound it is
    if (soundAt != 0)
        Store32(soundAt, sound);
    return canStart ? 1u : 0u;
})

#endif
