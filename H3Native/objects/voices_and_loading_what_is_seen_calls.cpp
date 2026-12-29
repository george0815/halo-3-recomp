// Voices, buffers and requests of the sound engine, and what has to be loaded for what will be seen soon

#include "cseries/atomics.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

PPC_EXTERN_FUNC(__imp__KeAcquireSpinLockAtRaisedIrql);
PPC_EXTERN_FUNC(__imp__KeRaiseIrqlToDpcLevel);
PPC_EXTERN_FUNC(__imp__KeReleaseSpinLockFromRaisedIrql);
PPC_EXTERN_FUNC(__imp__KfLowerIrql);
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
H3_GAME_FUNCTION(820B0858, definition_bit_pairs_fill);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(821381E8, shared_item_cancel);
H3_GAME_FUNCTION(8213E670, file_order_begin);
H3_GAME_FUNCTION(8213EC88, voice_begin_locked);
H3_GAME_FUNCTION(8213ED28, shared_item_give_back);
H3_GAME_FUNCTION(8213F028, sound_queue_work);
H3_GAME_FUNCTION(8213F318, shared_item_begin);
H3_GAME_FUNCTION(82140778, screen_get_split);
H3_GAME_FUNCTION(82140890, output_user_listener_iterator_next);
H3_GAME_FUNCTION(82140970, collector_add_model);
H3_GAME_FUNCTION(82140D68, collector_add_own_body);
H3_GAME_FUNCTION(82140DE8, cache_entry_use);
H3_GAME_FUNCTION(82141130, cluster_list_new_with_neighbors);
H3_GAME_FUNCTION(82141190, collector_add_room);
H3_GAME_FUNCTION(82141348, scenario_lightmap_get_bsp_data);
H3_GAME_FUNCTION(821413C0, collector_add_pictures);
H3_GAME_FUNCTION(8220DD28, bit_set_cursor_next);
H3_GAME_FUNCTION(8220E030, cluster_objects_collect);
H3_GAME_FUNCTION(8221EFE8, collector_add_mesh_shaders);
H3_GAME_FUNCTION(8221F718, places_of_tag_collect);
H3_GAME_FUNCTION(8221FB88, object_visit_what_it_shows);
H3_GAME_FUNCTION(8221FDB0, store_fill_if_needed);
H3_GAME_FUNCTION(822413A0, cinematic_objects_mark_resources);
H3_GAME_FUNCTION(82241478, cinematic_visit_shots);
H3_GAME_FUNCTION(8242D298, stub_return_false);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
PPC_EXTERN_FUNC(sub_826C84C0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    using h3::native::CallIndirect;

    // Takes a lock that also stops interrupts {the lock, +4 how often it was taken, +8 by which thread, +12 (byte) the level of interrupts
    // before}. A thread that has it already may take it again
    void Take(PPCContext& ctx, uint8_t* base, uint32_t lock)
    {
        const uint32_t level = Call(ctx, base, __imp__KeRaiseIrqlToDpcLevel), self = ctx.r13.u32;
        if (Load32(lock + 4) == 0 || self != Load32(lock + 8))
        {
            Call(ctx, base, __imp__KeAcquireSpinLockAtRaisedIrql, lock);
            Store32(lock + 8, self);
            Store8(lock + 12, level);
        }
        Store32(lock + 4, Load32(lock + 4) + 1);
    }

    // Gives it back; others get it when it was given back as often as it was taken
    void Give(PPCContext& ctx, uint8_t* base, uint32_t lock)
    {
        if (Load32(lock + 4) == 0 || ctx.r13.u32 != Load32(lock + 8))
            return;
        Store32(lock + 4, Load32(lock + 4) - 1);
        if (Load32(lock + 4) != 0)
            return;
        const uint32_t level = Load8(lock + 12);
        Store8(lock + 12, 0);
        Store32(lock + 8, 0);
        Call(ctx, base, __imp__KeReleaseSpinLockFromRaisedIrql, lock);
        Call(ctx, base, __imp__KfLowerIrql, level);
    }

    // Things in a ring: {next, previous}. The head of a list has also +8 where the links are in each thing
    void TakeOut(uint32_t link)
    {
        if (Load32(link) == link)
            return;
        Store32(Load32(link) + 4, Load32(link + 4));
        Store32(Load32(link + 4), Load32(link));
        Store32(link + 4, link);
        Store32(link, link);
    }
    void AddAtEnd(uint32_t list, uint32_t thing)
    {
        const uint32_t link = thing + Load32(list + 8);
        Store32(link, list);
        Store32(link + 4, Load32(list + 4));
        Store32(list + 4, link);
        Store32(Load32(link + 4), link);
    }
}

// Passes a value on to the part below a voice (its function 23), while no other thread works on sounds.
//   In:  r3 the voice {.., +76 the part below it}; r4 the value
//   Out: r3 = what the function gives
// (name unconfirmed)
H3_REPLACE_INT(8213AF18, voice_pass_on_value, {
    const uint32_t voice = ctx.r3.u32, value = ctx.r4.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, Load32(voice + 76), 92, value);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// May a sound that plays now go on? Its owner is asked; without an owner's yes it depends on the class of the sound.
//   In:  r3 the sound
//        r4 the owner's function (its address is there), or 0
//        r5 bits (2 bytes): 32 is added when the owner said no
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8213AFB8, playing_sound_may_go_on, {
    constexpr uint32_t kPlayingBytes = 192;
    constexpr uint32_t kWasStopped = 1u << 14, kOwnerless = 32, kNeverAlone = 0x1E;  // kinds 1 to 4
    enum { kEndsWithOwner = 1 << 1, kEndsSoon = 1 << 3, kEndsAlways = 1 << 11 };
    const uint32_t owner = ctx.r4.u32, bits = ctx.r5.u32, handle = ctx.r3.u32;
    const uint32_t sound = Element(Load32(kPlayedSounds), handle, kPlayingBytes), tag = Load32(sound + 12), definition = TagData(tag);
    // It belongs to nobody, or all sounds stand still anyway
    if (owner == 0 || Load32(kSoundsAreStopped) != 0 || Load8(Load32(kSoundSystem) + 156) != 0)
        return 1u;
    const uint32_t own = sound + 24;
    // The owner says yes: only somebody who has stopped it can end it
    if (True(CallIndirect(ctx, base, Load32(owner), Load32(sound + 16), tag, sound + 100, own)))
        return (Load16(own) & kWasStopped) == 0 ? 1u : 0u;

    bool goesOn = false;
    const uint32_t kind = uint32_t(Byte(Element(Load32(kPlayedSounds), handle, kPlayingBytes) + 2));
    // No owner any more. Some kinds then always end; for others the class of the sound decides
    if ((ShiftBit(kind) & kNeverAlone) == 0)
    {
        const uint32_t sounds = Call(ctx, base, sound_class_get, uint32_t(Byte(definition + 2)));
        const bool ends = (Load16(sounds + 8) & (kEndsWithOwner | kEndsSoon)) != 0 || (Load16(sounds + 10) & kEndsAlways) != 0;
        goesOn = !ends && (Load16(own) & kWasStopped) == 0;
    }
    Store16(bits, Load16(bits) | kOwnerless);
    return goesOn ? 1u : 0u;
})

// Takes a voice out of the list that it is in, and lets go of everything it sends its sound to. What nobody uses anymore stops.
//   In:  r3 the voice {.., +24 its links, .., +69 (byte) how many outputs, +72 the outputs, 12 bytes each}
//   Out: r3 = 0, or below 0 as soon as something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213B2D0, voice_let_go_of_outputs, {
    const uint32_t voice = ctx.r3.u32;
    Take(ctx, base, kAudioLock);
    TakeOut(voice + 24);
    Give(ctx, base, kAudioLock);
    uint32_t result = 0;
    for (uint32_t i = 0; i < Load8(voice + 69) && int32_t(result) >= 0; ++i)
    {
        // +40 counts who uses it
        const uint32_t output = Load32(Load32(voice + 72) + i * 12);
        Store32(output + 40, Load32(output + 40) - 1);
        result = Load32(output + 40) == 0 ? CallMethod(ctx, base, output, 60, 0u) : 0;
    }
    return result;
})

// Gives the second number of what something points to.
//   In:  r3 where the address is
//   Out: r3 = the number, or 0 when the address is 0
// (name unconfirmed)
H3_REPLACE_INT(8213B680, reference_get_second, {
    const uint32_t thing = Load32(ctx.r3.u32);
    return thing != 0 ? Load32(thing + 4) : 0u;
})

// Hands a buffer to a voice (function 9 of the part below it), while no other thread works on sounds.
//   In:  r3 the voice {.., +76 the part below it}; r4 the buffer; r5 1 when it is the last one
//   Out: r3 = below 0 when it wasn't taken
// (name unconfirmed)
H3_REPLACE_INT(8213E550, voice_submit_buffer, {
    const uint32_t voice = ctx.r3.u32, buffer = ctx.r4.u32, isLast = ctx.r5.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, Load32(voice + 76), 36, buffer, isLast);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Adds an order to a queue that reads files for sounds. Notes how much a loop plays, in case the order has one.
//   In:  r3 the queue {.., +16 the orders, .., +268 and +272 the loop, .., +292 (byte) state: 1 closed, 2 has orders}
//        r4 the order, 32 bytes {.., +8 how often it repeats, .., +16 where that begins, ..}
//        r5 (byte) bits
//   Out: r3 = below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213E5B0, sound_queue_add_order, {
    constexpr uint32_t kClosed = 1, kHasOrders = 2, kForever = kNone, kMostRepeats = 255, kWithLoop = 16;
    const uint32_t queue = ctx.r3.u32, bits = ctx.r5.u32;
    uint32_t order = ctx.r4.u32;
    // Too late. (0x80004001 is Windows' number for "not implemented")
    if (Load8(queue + 292) == kClosed)
        return 0x80004001u;
    GuestFrame frame(ctx, base, 128 - 80);
    Store8(queue + 292, kHasOrders);
    const uint32_t repeats = Load32(order + 8);
    if (repeats > kMostRepeats && repeats != kForever)
    {
        // More than it can count: forever, in a copy of the order
        const uint32_t copy = frame.Address(0);
        Copy(copy, order, 32);
        Store32(copy + 8, kForever);
        order = copy;
    }
    // It has a loop
    if (Load32(order + 8) != 0)
    {
        Store32(queue + 272, Load32(order + 8));
        Store32(queue + 268, Load32(order + 16));
    }
    return Call(ctx, base, file_order_begin, queue + 16, order, (bits & 0xFF) | kWithLoop);
})

// Begins to play a voice, while no other thread works on sounds.
//   In:  r3 the voice; r4 bits (see 8213EC88)
//   Out: r3 = below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213EC40, voice_begin, {
    const uint32_t voice = ctx.r3.u32, bits = ctx.r4.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = Call(ctx, base, voice_begin_locked, voice, bits);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// The same without the lock: begins at once, or puts the voice in the row of those that wait for the next time.
//   In:  r3 the voice {its functions, .., +76 the part below it}
//        r4 bits: 1 it may wait
//   Out: r3 = below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213EC88, voice_begin_locked, {
    constexpr uint32_t kWasNotWaiting = 0x80004004;
    const uint32_t voice = ctx.r3.u32, bits = ctx.r4.u32;
    if ((bits & 1) != 0)
        return Call(ctx, base, shared_item_give_back, voice);
    // It may not wait any longer. That it didn't wait is no error
    uint32_t result = Call(ctx, base, shared_item_cancel, voice);
    if (result != kWasNotWaiting && int32_t(result) < 0)
        return result;
    // Prepare the voice, then the part below it, and then let it begin
    CallMethod(ctx, base, voice, 92);
    result = CallMethod(ctx, base, Load32(voice + 76), 48);
    if (int32_t(result) < 0)
        return result;
    return Call(ctx, base, shared_item_begin, voice);
})

// Tells a voice that no more buffers will come (function 14 of the part below it), while no other thread works on sounds.
//   In:  r3 the voice
//   Out: r3 = what the function gives
// (name unconfirmed)
H3_REPLACE_INT(8213EF48, voice_end_of_buffers, {
    const uint32_t voice = ctx.r3.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, Load32(voice + 76), 56);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Lets the sound engine do its work for one picture, while no other thread works on sounds.
//   In:  nothing
//   Out: r3 = what it gives, or 0x80004005 when there is no engine
// (name unconfirmed)
H3_REPLACE_INT(8213EFB0, sound_engine_work, {
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t engine = Load32(kAudioHardware);
    const uint32_t result = engine != 0 ? Call(ctx, base, sound_queue_work, engine) : 0x80004005u;
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Passes on how loud a voice is: its own loudness times that of its group.
//   In:  r3 the voice {.., +76 the part below it, .., +140 loudness, +144 (byte) group: 0, 1, or none}
//   Out: r3 = what the part below gives
// (name unconfirmed)
H3_REPLACE_INT(8213F110, voice_update_loudness, {
    constexpr uint32_t kGroups = 132, kFull = 0x82000AFC;  // the engine keeps the loudness of the two groups
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t voice = ctx.r3.u32, group = Load8(voice + 144);
    const double ofGroup = Real(group < 2 ? Load32(kAudioHardware) + kGroups + group * 4 : kFull);
    ctx.f1.f64 = Single(Real(voice + 140) * ofGroup);
    return CallMethod(ctx, base, Load32(voice + 76), 88);
})

// Starts the voice at the end of the sound engine, or lets it go on after a break.
//   In:  r3 the device {.., +16 the voice, .., +184 its state, .., +264 (byte) bits, .., +296 a lock}
//   Out: r3 = 0, or below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213F160, sound_device_start, {
    enum { kIsActive = 1, kIsPaused = 4 };  // the voice's bits
    const uint32_t device = ctx.r3.u32, voice = device + 16;
    // Bit 1: there is something to do before. (What sub_826C84C0 does isn't known)
    if ((Load8(device + 264) & 2) != 0)
    {
        Take(ctx, base, device + 296);
        const uint32_t result = Call(ctx, base, sub_826C84C0, Load32(device + 184));
        Give(ctx, base, device + 296);
        if (int32_t(result) < 0)
            return result;
    }
    Take(ctx, base, kAudioLock);
    const uint32_t bits = Load8(voice + 156);
    // The numbers of the voice's function 84 say what to change: the bits that count, and what they shall be
    if ((bits & kIsActive) == 0)
        CallMethod(ctx, base, voice, 84, 3u, 3u);
    else if ((bits & kIsPaused) != 0)
        CallMethod(ctx, base, voice, 84, 6u, 2u);
    Give(ctx, base, kAudioLock);
    return 0u;
})

// Marks one of the things that several threads share as used. If it was about to end it stays; if it wasn't in use it begins.
//   In:  r3 the thing {.., +61 (byte) bits: 1 it is in use, 4 it is to end, 64 it waits}
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(8213F318, shared_item_begin, {
    enum { kIsUsed = 1, kIsToEnd = 4, kWaits = 64 };
    const uint32_t thing = ctx.r3.u32;
    Call(ctx, base, stub_return_false);
    // (stub_return_false does nothing in this version of the game)
    Take(ctx, base, kAudioLock);
    const bool isUsed = (Load8(thing + 61) & kIsUsed) != 0;
    // The same thread may take the lock twice
    Take(ctx, base, kAudioLock);
    if (isUsed)
        Store8(thing + 61, Load8(thing + 61) & (0xFF & ~uint32_t(kIsToEnd)));
    else
        Store8(thing + 61, (Load8(thing + 61) & (0xFF & ~uint32_t(kWaits | kIsUsed))) | kIsUsed);
    Give(ctx, base, kAudioLock);
    // It wasn't in use: tell the thing that it begins
    if (!isUsed)
        CallMethod(ctx, base, thing, 76);
    Give(ctx, base, kAudioLock);
    Call(ctx, base, stub_return_false);
    return 0u;
})

// Begins to use everything that a voice sends its sound to, and hangs the voice into the list of the engine's step that it belongs to.
//   In:  r3 the voice {its functions, .., +69 (byte) how many outputs, +72 the outputs, 12 bytes each, +76 (byte) step}
//   Out: r3 = 0, or below 0 as soon as something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213F530, voice_use_outputs, {
    constexpr uint32_t kStepBytes = 44;
    const uint32_t voice = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t result = 0;
    for (uint32_t i = 0; i < Load8(voice + 69); ++i)
    {
        // The one before went wrong
        if (int32_t(result) < 0)
            return result;
        const uint32_t output = Load32(Load32(voice + 72) + i * 12);
        // One more voice uses it
        Store32(output + 40, Load32(output + 40) + 1);
        result = CallMethod(ctx, base, output, 56);
    }
    if (int32_t(result) < 0)
        return result;

    // Which kind of voice: 0 one that makes sound, 1 one that mixes others
    const uint32_t engine = Load32(kAudioHardware), kindAt = frame.Address(0);
    CallMethod(ctx, base, voice, 52, kindAt);
    const uint32_t kind = Load8(kindAt);
    if (kind > 1)
        return 0u;
    // Those that make sound have one list; those that mix have one for each step, because some have to wait for others
    const uint32_t step = kind == 0 ? engine + 80 : Load32(engine + 124) + uint32_t(Load8(voice + 76)) * kStepBytes;
    if (step == 0)
        return 0u;
    Take(ctx, base, kAudioLock);
    AddAtEnd(Load32(step + 40), voice);
    Give(ctx, base, kAudioLock);
    return 0u;
})

namespace
{
    // Somebody who collects what is needed: 8216 bytes {its functions, +4 a bit for each thing that it has seen, +8196 (byte) kind, +8197
    // (byte) 0, +8200 for which step, +8204 and +8208 0, +8212 who gets what it finds}
    constexpr uint32_t kCollector = 0x82001104, kSeenBytes = 8192, kReceiver = 8212;
    void BeginCollector(PPCContext& ctx, uint8_t* base, uint32_t collector, uint32_t kind, uint32_t step, uint32_t receiver)
    {
        Store32(collector, kCollector);
        Store8(collector + 8197, 0);
        Store32(collector + 8200, step);
        Store32(collector + 8204, 0);
        Store8(collector + 8196, kind);
        Store32(collector + 8208, 0);
        Store32(collector + kReceiver, receiver);
        Call(ctx, base, memory_fill, collector + 4, 0u, kSeenBytes);
    }
}

// Finds out what has to be loaded for what the players at this console see now or soon, one kind of things after the other.
//   In:  r3 the request {.., +4 the level's part of the scenario, +8 its variants, +12 which of the level's parts are loaded, +16 (byte) kind,
//          +20 the objects that were found {.., +260 the objects, .., +8452 how many, +8456 their definitions, .., +16648 how many}}
//        r4 the step: 0 and 6 cutscenes, 1 weapons in the hands, 2 and 7 the level itself, 3 and 8 objects, 4 the level's sounds and effects, 5
//          definitions
//        r5 who gets it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213FB68, loading_collect_needed_things, {
    constexpr uint32_t kSceneCollector = 0x8203E1B4, kVisitScene = 0x822413A0, kSoon = 300;  // ticks
    constexpr uint32_t kLevelWanted = 0x8272F7E2, kFarWanted = 0x8272F7E3, kWeaponsWanted = 0x8272F783;
    constexpr uint32_t kObjectsWanted = 0x8272FAFA, kScenesWanted = 0x8272FAFB;
    constexpr uint32_t kFirstPersonBytes = 9264, kHandBytes = 4540, kPartCount = 16;
    const uint32_t request = ctx.r3.u32, step = ctx.r4.u32, receiver = ctx.r5.u32;
    GuestFrame frame(ctx, base, 66624 - 80);
    if (Load32(kActiveParts) == 0)
        return ctx.r3.u32;

    // What the shots of a cutscene need, now or during the next ten seconds
    if (step == 0 || step == 6)
    {
        const uint32_t cutscene = TlsSlot(ctx, tls::kCinematics);
        if (cutscene == 0 || Load8(cutscene + 5) == 0 || Load8(kScenesWanted) == 0)
            return ctx.r3.u32;
        const uint32_t shot = TlsSlot(ctx, tls::kCinematicNow), collector = frame.Address(step == 0 ? 8 : 16);
        Store32(collector + 4, receiver);
        Store32(collector, kSceneCollector);
        if (Load32(shot) == kNone || Load32(shot + 4) == kNone)
            return ctx.r3.u32;
        const uint32_t scene = TagData(Load32(shot + 4));
        if (scene == 0)
            return ctx.r3.u32;
        // Step 0 takes what the shot needs now, step 6 also what comes soon
        if (step == 0)
            return Call(ctx, base, cinematic_objects_mark_resources, scene, Load32(shot + 8), kSoon, collector);
        return Call(ctx, base, cinematic_visit_shots, kSoon, kVisitScene, collector);
    }

    const uint32_t cursor = frame.Address(48), room = frame.Address(0), kind = Load8(request + 16), found = request + 20;
    Call(ctx, base, screen_get_split, cursor);
    // For each player at this console
    while (True(Call(ctx, base, output_user_listener_iterator_next, cursor)))
    {
        if (step == 1)
        {
            if (Load8(kWeaponsWanted) == 0)
                return ctx.r3.u32;
            // The weapons that the player sees in the own hands, and what the character carries
            const uint32_t collector = frame.Address(50032 - 80);
            BeginCollector(ctx, base, collector, kind, 1, receiver);
            const uint32_t user = Load32(cursor + 12);
            if (user != kNone)
            {
                const uint32_t unit = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 50) * 4);
                // Only if the player looks out of the character's eyes
                if (unit != kNone && Load32(TlsSlot(ctx, tls::kDirectors) + user * 12 + 1412) == 0)
                {
                    const uint32_t view = TlsSlot(ctx, tls::kFirstPersonWeapons) + user * kFirstPersonBytes;
                    std::array<uint32_t, 2> weapons{ kNone, kNone };
                    for (uint32_t hand = 0; hand < 2; ++hand)
                    {
                        const uint32_t held = view + 48 + hand * kHandBytes;
                        if ((Load32(held) & 2) != 0 && Load32(held + 12) != kNone)
                            weapons[hand] = Load32(held + 20);
                    }
                    const uint32_t body = Load32(view + 12);
                    for (uint32_t weapon : weapons)
                        Call(ctx, base, collector_add_model, collector, weapon);
                    Call(ctx, base, collector_add_own_body, collector, Load32(request + 8), body);

                    const uint32_t second = frame.Address(33584 - 80);
                    BeginCollector(ctx, base, second, kind, 1, receiver);
                    // And what the character sits in or hangs on: a vehicle, and maybe what carries that
                    for (uint32_t data = Data(ctx, unit); data != 0 && Load32(data + 16) != kNone; data = Data(ctx, Load32(data + 16)))
                        Call(ctx, base, object_visit_what_it_shows, second, Load32(data + 16));
                    Store32(second, kCollector);
                }
            }
            Store32(collector, kCollector);
            continue;
        }

        // Everything else depends on the room where the camera is
        const uint32_t level = Load32(request + 4), definition = TagData(level), camera = Load32(cursor + 16);
        const uint32_t where = camera != 0 ? uint32_t(Load16(camera + 12)) : kNone;
        Store16(room, where);
        if (Byte(room) == -1)
            continue;
        // The light and shadow pictures of a part of the level
        const auto CollectLight = [&](uint32_t collector, uint32_t part) {
            const uint32_t light = Call(ctx, base, scenario_lightmap_get_bsp_data, Load32(definition + 1788), part);
            if (light == 0)
                return;
            Call(ctx, base, collector_add_pictures, collector, Load32(light + 236));
            Call(ctx, base, collector_add_pictures, collector, Load32(light + 252));
        };
        // Goes through the room and those beside it {how many, +4 the rooms, 2 bytes each, .., +68 which one now}
        const auto ForEachRoom = [&](uint32_t rooms, auto&& visit) {
            Call(ctx, base, cluster_list_new_with_neighbors, rooms, level, room);
            while (true)
            {
                const uint32_t next = Load32(rooms + 68) + 1;
                Store32(rooms + 68, next);
                if (int32_t(next) >= int32_t(Load32(rooms)))
                    break;
                visit(rooms + 4 + next * 2);
            }
        };
        // Goes through all rooms that can be seen from this one {a set of bits for each part, .., +64 how many, .., +128 part, +132 room}
        const auto ForEachVisible = [&](uint32_t sets, uint32_t name, auto&& visit) {
            Store32(sets + 128, 0);
            Store32(sets + 132, kNone);
            Call(ctx, base, definition_bit_pairs_fill, level, sets, Load32(request + 12), where, 0u);
            while (True(Call(ctx, base, bit_set_cursor_next, sets)))
            {
                Store8(name, Load32(sets + 128));
                Store8(name + 1, Load32(sets + 132));
                visit(name);
            }
        };
        const auto CollectObjects = [&](uint32_t collector) {
            for (int32_t i = 0, count = int32_t(Load32(found + 8452)); i < count; ++i)
                Call(ctx, base, object_visit_what_it_shows, collector, Load32(found + 260 + uint32_t(i) * 4));
        };

        // Each step has a collector of its own in the frame; "kCollector" at the end makes it a plain one again
        switch (step)
        {
        // The rooms nearby, with their light
        case 2:
        {
            const uint32_t collector = frame.Address(17136 - 80);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            if (Load8(kLevelWanted) != 0)
            {
                ForEachRoom(frame.Address(160), [&](uint32_t next) {
                    Store16(room, Load16(next));
                    Call(ctx, base, collector_add_room, collector, level, room);
                    CollectLight(collector, uint32_t(Byte(room)));
                });
            }
            Store32(collector, kCollector);
            break;
        }
        // The objects in the rooms nearby
        case 3:
        {
            if (Load8(kObjectsWanted) == 0)
                break;
            const uint32_t collector = frame.Address(8912 - 80);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            ForEachRoom(frame.Address(240), [&](uint32_t next) {
                Store16(room, Load16(next));
                Call(ctx, base, cluster_objects_collect, found, room);
            });
            CollectObjects(collector);
            Store32(collector, kCollector);
            break;
        }
        // Sounds and effects that belong to places in the rooms nearby
        case 4:
        {
            if (Load8(kLevelWanted) == 0)
                break;
            const uint32_t collector = frame.Address(25360 - 80);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            ForEachRoom(frame.Address(80), [&](uint32_t next) {
                Call(ctx, base, places_of_tag_collect, collector, Load32(request + 4), Load32(request + 8), uint32_t(Load16(next)));
            });
            Store32(collector, kCollector);
            break;
        }
        // The definitions of the things that step 3 has found
        case 5:
        {
            if (Load8(kObjectsWanted) == 0)
                break;
            const uint32_t collector = frame.Address(41808 - 80);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            for (int32_t i = 0, count = int32_t(Load32(found + 16648)); i < count; ++i)
                Call(ctx, base, store_fill_if_needed, collector, Load32(found + 8456 + uint32_t(i) * 4));
            Store32(collector, kCollector);
            break;
        }
        // All rooms that can be seen, also far ones
        case 7:
        {
            if (Load8(kLevelWanted) == 0 || Load8(kFarWanted) == 0)
                break;
            const uint32_t collector = frame.Address(688 - 80), sets = frame.Address(320);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            ForEachVisible(sets, frame.Address(2), [&](uint32_t next) {
                Call(ctx, base, collector_add_room, collector, Load32(request + 4), next);
            });
            // The light of every part of the level that can be seen from here
            uint32_t parts = 0;
            for (uint32_t part = 0; part < kPartCount; ++part)
                if (int32_t(Load32(sets + 64 + part * 4)) > 0)
                    parts |= 1u << part;
            for (uint32_t part = 0; part < kPartCount; ++part)
                if ((parts & 1u << part) != 0)
                    CollectLight(collector, part);
            Store32(collector, kCollector);
            break;
        }
        // The objects in all rooms that can be seen
        case 8:
        {
            if (Load8(kFarWanted) == 0 || Load8(kObjectsWanted) == 0)
                break;
            const uint32_t collector = frame.Address(58256 - 80);
            BeginCollector(ctx, base, collector, kind, step, receiver);
            ForEachVisible(frame.Address(464), frame.Address(4),
                [&](uint32_t next) { Call(ctx, base, cluster_objects_collect, found, next); });
            CollectObjects(collector);
            Store32(collector, kCollector);
            break;
        }
        default:
            break;
        }
    }
    return ctx.r3.u32;
})

// Notes for all entries of a cache that are both wanted and there that they are used now.
//   In:  r3 the cache's user {.., +8 its entries {.., +36 how large one is, .., +56 how many, .., +68 the entries}, .., +28 a bit for each
//        that is there}; r4 where the bits of those that are wanted are; r5 to r7 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82140640, cache_entries_use, {
    const uint32_t user = ctx.r3.u32, wanted = Load32(ctx.r4.u32), first = ctx.r5.u32, passed = ctx.r6.u32, mayLoad = ctx.r7.u32;
    const uint32_t there = Load32(user + 28);
    const int32_t words = int32_t((Load32(Load32(user + 8) + 56) + 31) >> 5);
    for (int32_t word = 0; word < words; ++word)
    {
        // From the lowest bit to the highest
        for (uint32_t bits = Load32(wanted + uint32_t(word) * 4) & Load32(there + uint32_t(word) * 4); bits != 0; bits &= bits - 1)
        {
            const uint32_t index = uint32_t(word) * 32 + uint32_t(std::countr_zero(bits)), entries = Load32(user + 8);
            const uint32_t number = Load16(Load32(entries + 68) + Load32(entries + 36) * index), handle = number << 16 | index;
            // The other half has the opposite number
            const uint32_t entry = 0x80000000u | (~number & 0x7FFF) << 16 | (handle >> 1 & 0x7FFF);
            Call(ctx, base, cache_entry_use, user, entry, number >> 15 & 1, first, passed, mayLoad);
        }
    }
    return ctx.r3.u32;
})

// Collects what a model needs, unless that was done already: the first form of each of its parts.
//   In:  r3 the collector (functions: 0 finds a place, 4 is it filled, 8 begins, 12 ends); r4 the model, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82140970, collector_add_model, {
    const uint32_t collector = ctx.r3.u32, model = ctx.r4.u32;
    if (model == kNone)
        return collector;
    GuestFrame frame(ctx, base, 144 - 80);
    const uint32_t place = CallMethod(ctx, base, collector, 0, model, 0u, 0u);
    const uint32_t isThere = CallMethod(ctx, base, collector, 4, place);
    if (True(isThere))
        return isThere;
    CallMethod(ctx, base, collector, 8, place);
    // Which form of each part: always the first
    const uint32_t forms = frame.Address(0), definition = TagData(model);
    // 16 bytes, all 0. (The compiler wrote the first one on its own)
    Store8(forms, 0);
    Call(ctx, base, memory_fill, forms + 1, 0u, 15u);
    for (int32_t i = 0; i < int32_t(Load32(definition + 12)); ++i)
    {
        const int32_t form = Byte(forms + uint32_t(i));
        // -1 would mean that this part isn't shown
        if (form == -1)
            continue;
        const uint32_t part = Load32(definition + 16) + uint32_t(i) * 16, entry = Load32(part + 8) + uint32_t(form) * 16;
        Call(ctx, base, collector_add_mesh_shaders, collector, definition + 100, definition + 72, uint32_t(Short(entry + 4)));
    }
    return CallMethod(ctx, base, collector, 12);
})

// Asks whoever gets the found things for a place for one of them.
//   In:  r3 the collector (see above); r4 to r6 passed on
//   Out: r3 = what that gives
// (name unconfirmed)
H3_REPLACE_INT(82140A90, collector_find_place, {
    const uint32_t collector = ctx.r3.u32, first = ctx.r4.u32, second = ctx.r5.u32, third = ctx.r6.u32;
    return CallMethod(ctx, base, Load32(collector + kReceiver), 0, first, second, third);
})

// Has a thing been collected already? The collector keeps a bit for each, and asks whoever gets the things only the first time.
//   In:  r3 the collector; r4 the thing's place, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82140B98, collector_has_seen, {
    const uint32_t collector = ctx.r3.u32, place = ctx.r4.u32, index = place & 0xFFFF;
    const uint32_t word = collector + 4 + (index >> 5) * 4, bit = 1u << (index & 31);
    // Nothing to do for a thing that isn't there, or that was seen before
    if (place == kNone || (Load32(word) & bit) != 0)
        return 1u;
    const uint32_t isThere = CallMethod(ctx, base, Load32(collector + kReceiver), 4, place);
    // Next time it needn't be asked
    if (True(isThere))
        Store32(word, Load32(word) | bit);
    return isThere;
})

// Collects what the hands and the body of a character need that the player sees through its eyes.
//   In:  r3 the collector; r4 the globals of the game, or NONE; r5 which kind of character, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82140D68, collector_add_own_body, {
    const uint32_t collector = ctx.r3.u32, globals = ctx.r4.u32;
    const int32_t character = int32_t(ctx.r5.u32);
    // Kinds that don't exist
    if (globals == kNone || character < 0)
        return collector;
    const uint32_t definition = TagData(globals);
    if (character >= int32_t(Load32(definition + 356)))
        return collector;
    // The kinds of characters {.., +12 the hands, .., +28 the body}, 84 bytes each
    const uint32_t entry = Load32(definition + 360) + uint32_t(character) * 84;
    Call(ctx, base, collector_add_model, collector, Load32(entry + 28));
    return Call(ctx, base, collector_add_model, collector, Load32(entry + 12));
})
