// Sounds in each tick: which are heard, and how the long ones (engines, wind, music) go on. A hook of ours is around each of these
// functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B07D8, scenario_cluster_potentially_visible);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F9A98, sound_tags_playback_reset);
H3_GAME_FUNCTION(820FC768, object_root_has_flag_40);
H3_GAME_FUNCTION(821281D0, player_sound_effects_update);
H3_GAME_FUNCTION(8212A0B8, object_sounds_update);
H3_GAME_FUNCTION(8213AFB8, playing_sound_may_go_on);
H3_GAME_FUNCTION(82142B10, effect_get_part);
H3_GAME_FUNCTION(821A2FE0, sound_play_for_listener);
H3_GAME_FUNCTION(821A3CD0, sound_can_be_heard);
H3_GAME_FUNCTION(821A3FD0, tag_sequence_update);
H3_GAME_FUNCTION(821A41C0, listeners_update);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F7F60, sound_iterator_next_marked);
H3_GAME_FUNCTION(821FE398, sound_looping_make_music);
H3_GAME_FUNCTION(821FE5C0, looping_sound_entry_update);
H3_GAME_FUNCTION(821FEF30, sounds_update_surroundings);
H3_GAME_FUNCTION(821FF568, sound_speakers_update);
H3_GAME_FUNCTION(82200358, clusters_set_audible);
H3_GAME_FUNCTION(82200498, object_root_is_flagged_machine);
H3_GAME_FUNCTION(82200528, looping_sound_find_newest);
H3_GAME_FUNCTION(822005D0, sound_looping_note_as_newest);
H3_GAME_FUNCTION(82200850, looping_sound_has_music);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::With;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPlayedSounds = 0x827D1F0C;  // the table of the sounds that play, 192 bytes each
    // {.., +152, +153 and +154 (bytes) three things that must be ready, .., +176 four ears, 80 bytes each, .., +640 a state of the whole
    // sound, ..}
    constexpr uint32_t kSoundSystem = 0x827D1F10;
    constexpr uint32_t kPendingSounds = 0x827E3654;  // the table of the sounds of objects, 20 bytes each
    constexpr uint32_t kThreadsRun = 0x82949AF0;  // 1 when the threads of the game were started
    constexpr uint32_t kMachinesHeard = 0x829E4C28;  // one bit for each machine of the level that the players can hear

    // An entry of a long sound {.., +2 (byte) state, +3 (byte) what it belongs to, +4 (2 bytes) bits, +6 (2 bytes) a marker of the object,
    // +8 how strong, +12 the sound's tag, +16 .., +20 whom it belongs to, +24 (4 bytes) a name or a number, 28 bytes}
    enum : uint32_t { kState = 2, kKind = 3, kBits = 4, kMarker = 6, kSound = 12, kOwner = 20, kName = 24, kEntryBytes = 28 };
    enum : uint32_t { kOfAll = 0, kOfObject = 1, kOfEffect = 3, kUntilTick = 4 };  // +3
    enum : uint32_t
    {
        kAlwaysOn = 0x1, kTurnedOff = 0x2, kOtherState = 0x10, kIsNewest = 0x20, kIsMusic = 0x80, kHasBegun = 0x200, kIsHidden = 0x800
    };

    uint32_t LongSound(PPCContext& ctx, uint32_t handle) { return TlsElement(ctx, tls::kLoopingSounds, handle, kEntryBytes); }

    // Can the players hear what this object does? Only if they are somewhere from where it could be seen.
    bool CanBeHeard(PPCContext& ctx, uint8_t* base, GuestFrame& frame, uint32_t object)
    {
        const bool isMachine = True(Call(ctx, base, object_root_is_flagged_machine, object));
        // What counts is the object to which it is attached in the end
        uint32_t root = kNone;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            root = next;
        if (isMachine)
        {
            const uint32_t machine = Load32(Data(ctx, root) + 148);
            return machine != kNone && (ShiftBit(machine & 31) & Load32(kMachinesHeard + ((uint32_t(int32_t(machine) >> 5)) << 2))) != 0;
        }
        if ((Load8(ObjectEntry(ctx, root) + 2) & 1) != 0)
            return true;
        const uint32_t location = frame.Address(0);
        Call(ctx, base, object_get_root_location, root, location);
        if (Load8(location) == 255)
            return false;  // outside of the level
        constexpr uint32_t kEars = 176, kEarBytes = 80, kIsUsed = 6;
        const uint32_t room = Load16(location);
        for (uint32_t user = 0; user < 4; user++)
        {
            const uint32_t ear = Load32(kSoundSystem) + kEars + user * kEarBytes;
            if (Load8(ear + kIsUsed) != 0 && Load8(ear) != 255
                && True(Call(ctx, base, scenario_cluster_potentially_visible, Load16(ear), room))) return true;
        }
        return false;
    }

    // The handle of the next element that is in use in a table, or kNone after the last one
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        constexpr uint32_t kElementSize = 36, kElements = 68;
        const uint32_t index = Call(ctx, base, data_next_index, table, uint32_t(uint16_t(handle + 1)));
        return index == kNone ? kNone : Load16(Load32(table + kElements) + Load32(table + kElementSize) * index) << 16 | index;
    }
}

// Plays a sound if somebody can hear it. Our hook (sound_slot_log.cpp) can write down each sound and why it wasn't played.
//   In:  r3 sound: the sound's tag
//        r4 wanted: how to play it (see sound_can_be_heard)
//        r5 whyNot: gets why it doesn't play, or 0 if that isn't wanted: 0 it plays, 1 by chance, 2 the last step of it isn't over, 3
//          there was no room, 4 too quiet or too far away, 5 no sound at all now
//   Out: r3 = the playing sound, or kNone
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820F87D8, sound_play_if_heard, {
    const uint32_t sound = ctx.r3.u32, wanted = ctx.r4.u32, whyNot = ctx.r5.u32;
    enum : uint32_t { kPlays = 0, kStepNotOver = 2, kNoRoom = 3, kNoSoundNow = 5 };
    constexpr uint32_t kMainThread = 1;
    GuestFrame frame(ctx, base, 64);
    const uint32_t reasonAt = frame.Address(0), step = frame.Address(4), listener = frame.Address(8);
    uint32_t reason = kNoSoundNow, answer = kNone;
    Store32(reasonAt, kNoSoundNow);
    const uint32_t system = Load32(kSoundSystem);  // +152 to +154 (bytes): it is ready, and sounds may play
    // Once there are several threads, only the main one plays sounds
    if ((Load32(kThreadsRun) == 0 || TlsSlot(ctx, tls::kThreadIndex) == kMainThread) && Load8(system + 152) != 0 && Load8(system + 153) != 0
        && Load8(system + 154) != 0)
    {
        // Is somebody near enough? Then: is it the time for its next step? Then it plays
        if (!True(Call(ctx, base, sound_can_be_heard, sound, wanted, listener, reasonAt)))
            reason = Load32(reasonAt);
        else if (Call(ctx, base, tag_sequence_update, sound, step) != 0)
            reason = kStepNotOver;
        else
        {
            answer = Call(ctx, base, sound_play_for_listener, sound, Load32(listener), wanted, Load32(step));
            reason = Load32(reasonAt);
            if (reason != kPlays && answer == kNone)
                reason = kNoRoom;
        }
    }
    if (whyNot != 0)
        Store32(whyNot, reason);
    return answer;
})

// Goes on with all sounds, once in each tick: where the ears of the players are, how the surroundings sound, and all the long sounds.
// Before our hook (sound_slot_log.cpp) comes here it waits until the sound for the last picture is finished, and it can write down which
// sounds play.
//   In:  f1 seconds: how much time has passed
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82126F80, sounds_update, {
    const double seconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // Where the ears are, what can be heard from there, and how it sounds there
    Call(ctx, base, listeners_update, 0u);
    Call(ctx, base, clusters_set_audible);
    ctx.f1.f64 = seconds;
    Call(ctx, base, sounds_update_surroundings);
    ctx.f1.f64 = seconds;
    Call(ctx, base, player_sound_effects_update);
    Call(ctx, base, sound_speakers_update);

    // The whole sound can be in another state for a while. The names of these are guesses
    enum : uint32_t { kInFilmScene = 0, kForSomeTicks = 1, kWithScreenEffect = 2 };
    const uint32_t screenEffect = TlsSlot(ctx, tls::kCortanaEffect), scene = TlsSlot(ctx, tls::kCinematics);
    uint32_t state = kNone;
    if (Load32(screenEffect) != kNone)
        state = kWithScreenEffect;
    else if (scene != 0 && Load8(scene + 5) != 0)
        state = kInFilmScene;
    else if (int32_t(Load32(TlsSlot(ctx, tls::kGameSound) + 52)) >= int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)))
        state = kForSomeTicks;
    // {+640 the state, +644 for how long, +648 the one before, +652 for how long}
    const uint32_t system = Load32(kSoundSystem), stateBefore = Load32(system + 640);
    if (state != stateBefore)
    {
        if (state != kNone && state == Load32(system + 648))
        {
            // Back to the one before: go on where that one had stopped
            const double time = Real(system + 652);
            Store32(system + 640, state);
            StoreFloat(system + 644, time);
        }
        else
        {
            StoreFloat(system + 644, 0);
            Store32(system + 648, stateBefore);
            Store32(system + 640, state);
        }
        StoreFloat(system + 652, 0);
    }

    // With such an effect over the screen this number goes up to 1 within a second, and back to 0 after it
    const uint32_t sounds = TlsSlot(ctx, tls::kGameSound);
    const double before = Real(sounds + 340);
    double share = Single(Load32(screenEffect) != kNone ? before + seconds : before - seconds);
    StoreFloat(sounds + 340, share);
    share = share > 0 ? (share < 1 ? share : 1) : 0;
    StoreFloat(sounds + 340, share);
    StoreFloat(system + 660, share);

    // All long sounds. The iterator: {the table, the entry's handle, where in the table}
    const uint32_t iterator = frame.Address(20), handleAt = frame.Address(24);
    Store32(iterator + 8, kNone);
    Store32(handleAt, kNone);
    Store32(iterator, TlsSlot(ctx, tls::kLoopingSounds));
    for (uint32_t entry = Call(ctx, base, data_iterator_next, iterator); entry != 0; entry = Call(ctx, base, data_iterator_next, iterator))
    {
        const uint32_t handle = Load32(handleAt), kind = Signed8(Load8(entry + kKind));
        if (kind == kOfEffect)
        {
            // The sound of an effect is only heard while the right part of the effect runs
            bool isShown = false;
            if ((Load16(entry + kBits) & kTurnedOff) == 0)
            {
                const uint32_t effect = TlsElement(ctx, tls::kEffects, Load32(entry + kOwner), 156);
                const uint32_t part = effect == 0 ? kNone : Signed8(Load8(TagData(Load32(effect + 8)) + 73));
                if (effect != 0 && part == kNone)
                    isShown = true;
                else if (effect != 0)
                {
                    constexpr uint32_t kRuns = 1, kEnds = 2;
                    const uint32_t running = Call(ctx, base, effect_get_part, effect, part);
                    isShown = running != 0 && (Load8(running + 2) & (kRuns | kEnds)) == kRuns;
                }
            }
            Store16(entry + kBits, isShown ? Load16(entry + kBits) & ~uint32_t(kIsHidden) : Load16(entry + kBits) | kIsHidden);
        }
        else if (kind == kUntilTick)
        {
            const uint32_t lastTick = Load32(entry + kOwner);
            if (lastTick != kNone && int32_t(lastTick) <= int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)))
            {
                const uint32_t own = LongSound(ctx, handle);
                Store16(own + kBits, Load16(own + kBits) | kTurnedOff);
            }
        }

        if (Load8(entry + kKind) != kOfObject)
        {
            Call(ctx, base, looping_sound_entry_update, handle);
            continue;
        }
        if ((Load16(entry + kBits) & kAlwaysOn) != 0 && Call(ctx, base, object_try_and_get_and_verify_type, Load32(entry + kOwner),
            kNone) == 0)
        {
            // The object doesn't exist any more: delete the entry, and it isn't the newest one of its sound any more
            if (Call(ctx, base, looping_sound_find_newest, Load32(entry + kSound)) == handle)
            {
                const uint32_t sound = Load32(entry + kSound), newest = Call(ctx, base, looping_sound_find_newest, sound),
                    own = LongSound(ctx, newest);
                if (newest != kNone && Load32(own + kSound) == sound)
                    Store16(own + kBits, Load16(own + kBits) & ~uint32_t(kIsNewest));
            }
            Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLoopingSounds), handle);
            continue;
        }
        const uint32_t object = Load32(entry + kOwner);
        if (True(Call(ctx, base, object_root_has_flag_40, object)))
        {
            if (CanBeHeard(ctx, base, frame, object))
                Call(ctx, base, looping_sound_entry_update, handle);
            else
                Store16(entry + kBits, Load16(entry + kBits) & ~uint32_t(kHasBegun));
        }
    }
    // Two notes that this was done, the first only from the second tick on. Who reads them isn't known
    const uint32_t systemNow = Load32(kSoundSystem);
    if (int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) > 1)
        Store8(systemNow + 612, 1);
    Store8(systemNow + 158, 1);
    return Call(ctx, base, object_sounds_update);
})

// Tells whether a sound that belongs to an object can do its next step. Our hook (sound_slot_log.cpp) can write down when that is so.
//   In:  r3 handle: its entry {.., +3 (byte) its state, +4 (2 bytes) bits, .., +12 the sound that plays, .., 20 bytes}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821FA018, object_sound_may_go_on, {
    const uint32_t handle = ctx.r3.u32;
    enum : uint32_t { kWaits = 0, kPlays = 1 };
    enum : uint32_t { kOwnerSaidNo = 0x8, kIsStopped = 0x10 };
    enum : uint32_t { kNoFromOwner = 0x20 };  // see playing_sound_may_go_on
    GuestFrame frame(ctx, base, 32);
    const uint32_t entry = Load32(Load32(kPendingSounds) + 68) + uint32_t(uint16_t(handle)) * 20;
    const uint32_t state = Load8(entry + 3);
    const uint32_t bits = Load16(entry + 4);
    // It doesn't play yet: it may begin if nobody has stopped it
    if (state == kWaits)
        return (bits & kIsStopped) == 0 ? 1u : 0u;
    if (state != kPlays)
        return 0u;
    // It shall end: that is a step, too
    if ((bits & (kOwnerSaidNo | kIsStopped)) != 0)
        return 1u;
    // Else the one to whom it belongs decides
    const uint32_t playing = Load32(entry + 12), answerBits = frame.Address(0);
    const uint32_t ownersFunction = Load32(Load32(Load32(kPlayedSounds) + 68) + uint32_t(uint16_t(playing)) * 192 + 144);
    Store16(answerBits, 0);
    const uint32_t mayGoOn = Call(ctx, base, playing_sound_may_go_on, playing, ownersFunction, answerBits);
    if ((Load16(answerBits) & kNoFromOwner) != 0)
        Store16(entry + 4, Load16(entry + 4) | kOwnerSaidNo);
    return mayGoOn;
})

// Brings the long sounds back in order after the state of the game has changed at once, for example when a player goes back to the last
// checkpoint: the music that was started with the marks for that goes on where it should. Our hook (sound_slot_log.cpp) can write down
// how the list changes.
//   In:  r3 how: bits: 0x10 also what surrounds the players, 0x20 also the music
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821FC268, long_sounds_begin_again, {
    const uint32_t how = ctx.r3.u32;
    enum : uint32_t { kSurroundings = 0x10, kMusic = 0x20 };
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // First the ones that are there. Those that play only once can go
    for (uint32_t handle = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kLoopingSounds), kNone); handle != kNone; )
    {
        const uint32_t entry = LongSound(ctx, handle), bits = Load16(entry + kBits);
        if ((bits & kIsNewest) != 0)
        {
            const uint32_t sound = Load32(entry + kSound);
            if (!True(Call(ctx, base, looping_sound_has_music, sound)) || (how & kMusic) == 0)
            {
                constexpr uint32_t kPlaysOnce = 2, kBeginsOrGoesOn = 3;  // a bit of the tag, and the first two states as bits
                if ((bits & kIsMusic) != 0 || (Load32(TagData(sound)) & kPlaysOnce) != 0)
                    Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kLoopingSounds), handle);
                else if ((ShiftBit(Signed8(Load8(entry + kState))) & kBeginsOrGoesOn) != 0)
                    Call(ctx, base, sound_looping_note_as_newest, sound, handle);
            }
        }
        handle = NextHandle(ctx, base, TlsSlot(ctx, tls::kLoopingSounds), handle);
    }

    if ((how & kMusic) != 0)
    {
        // Then the music that was noted: {the sound, +4 its state, +8 how loud, +12 a number, +16 (byte) it is in its other state}
        enum : uint32_t { kBegins = 0, kGoesOn = 1, kEnds = 2 };
        const uint32_t cursor = frame.Address(0), note = frame.Address(16);
        Store32(cursor, kNone);
        while (True(Call(ctx, base, sound_iterator_next_marked, cursor, note)))
        {
            const uint32_t sound = Load32(note);
            uint32_t handle = Call(ctx, base, looping_sound_find_newest, sound);
            const uint32_t state = Load32(note + 4);
            if (handle == kNone)
            {
                // Not there any more: make it again
                if ((state != kEnds && Call(ctx, base, looping_sound_find_newest, sound) != kNone) || sound == kNone)
                    continue;
                ctx.f1.f64 = Real(note + 8);
                handle = Call(ctx, base, sound_looping_make_music, sound);
                if (handle == kNone)
                    continue;
                if (state != kEnds)
                    Call(ctx, base, sound_looping_note_as_newest, sound, handle);
            }
            const uint32_t entry = LongSound(ctx, handle);
            Store16(entry + kBits, Load8(note + 16) != 0 ? Load16(entry + kBits) | kOtherState
                : Load16(entry + kBits) & ~uint32_t(kOtherState));
            const uint32_t number = Load32(note + 12);
            Store16(entry + kBits, Load16(entry + kBits) | kIsMusic);
            Store32(entry + kName, number);
            Store8(entry + kState, state < kEnds ? state : uint32_t(kEnds));
            if (state > kGoesOn)
                Store16(entry + kBits, Load16(entry + kBits) | kTurnedOff);
        }
    }

    Call(ctx, base, sound_tags_playback_reset);
    ctx.f1.f64 = 0;
    Call(ctx, base, player_sound_effects_update);
    Call(ctx, base, listeners_update, 0u);
    if ((how & kSurroundings) != 0 && Load8(TlsSlot(ctx, tls::kGameSound) + 337) == 0)
    {
        ctx.f1.f64 = Real(kLargest);  // so much time has passed that everything is where it should be
        Call(ctx, base, sounds_update_surroundings);
    }
    Store8(TlsSlot(ctx, tls::kGameSound) + 337, 0);
    return ctx.r3.u32;
})

// Makes an entry for a sound that goes on until it is stopped, such as an engine. It begins to play in the next tick (see
// looping_sound_entry_update). Our hook (sound_slot_log.cpp) can write down how the list changes.
//   In:  r3 object: whom it belongs to, or kNone: it is heard without an object
//        r4 sound: the sound's tag, or kNone
//        r5 marker: where on the object, a name
//        r6 function: name of the object's function that turns it on
//   Out: r3 = the entry's handle, or kNone
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821FC710, long_sound_add, {
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32, marker = ctx.r5.u32, function = ctx.r6.u32;
    constexpr uint32_t kIsOver = 3;
    GuestFrame frame(ctx, base, 64);
    if (sound == kNone)
        return kNone;
    // A free entry in the table
    const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLoopingSounds));
    if (handle == kNone)
        return handle;
    const uint32_t entry = LongSound(ctx, handle);
    // Its state is "over" at first: looping_sound_entry_update begins it in the next tick
    Store32(entry + kSound, sound);
    Store32(entry + 16, kNone);
    Store8(entry + kState, kIsOver);
    Store16(entry + kBits, kHasBegun);
    if (object != kNone)
    {
        Store8(entry + kKind, kOfObject);
        Store32(entry + kOwner, object);
        Store32(entry + kName, function);
        Store16(entry + kMarker, marker);
        return handle;
    }
    // Without an object: it is heard everywhere, and nothing of an object is known
    Store16(entry + kMarker, kNone);
    Store8(entry + kKind, kOfAll);
    Store32(entry + kOwner, 0);
    Store8(entry + 26, kNone);
    Store16(entry + 24, kNone);
    return handle;
})
