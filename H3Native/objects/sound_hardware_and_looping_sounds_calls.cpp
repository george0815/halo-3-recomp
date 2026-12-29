// Sound and the hardware below it: voices, textures as the sound chip sees them, the locks around these, and the update of sounds that go on

#include "hooks/random_seed.h"
#include "cseries/atomics.h"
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
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F87D8, sound_play_if_heard);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820FA068, sound_choose_pitch_range);
H3_GAME_FUNCTION(820FA848, sound_release_permutation);
H3_GAME_FUNCTION(82129770, sounds_mark_out_of_reach);
H3_GAME_FUNCTION(82129B10, sound_instances_crossfade);
H3_GAME_FUNCTION(821380E0, voice_stop);
H3_GAME_FUNCTION(821381E8, shared_item_cancel);
H3_GAME_FUNCTION(82138648, shared_item_end);
H3_GAME_FUNCTION(821389E8, sound_wait_until_free);
H3_GAME_FUNCTION(82139230, packet_pool_move_to_waiting);
H3_GAME_FUNCTION(8213AAB8, sound_get_playing_tag);
H3_GAME_FUNCTION(8213ABA8, looping_sounds_get_greatest_distance);
H3_GAME_FUNCTION(8213B1A8, sound_end);
H3_GAME_FUNCTION(821A76D8, sound_channel_reset);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F7C20, sound_get_distance_fade);
H3_GAME_FUNCTION(821F85C0, playing_sound_delete);
H3_GAME_FUNCTION(821F8620, sound_channel_find);
H3_GAME_FUNCTION(821F86F8, sound_source_play_track);
H3_GAME_FUNCTION(821F9748, looping_sound_make_start_message);
H3_GAME_FUNCTION(8242D298, stub_return_false);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826C0220, sound_voice_stop_with_part);
PPC_EXTERN_FUNC(sub_826C7D20);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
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

    // A texture of a set: 96 bytes {what the hardware wants to know about it in 48 bytes, .., +64 where that comes from, .., +80 (2 bytes)
    // for which hardware, ..}
    constexpr uint32_t kTextureBytes = 96, kIsPrepared = 1u << 17;
}

// Tells a sound's voice to stop (its own function 15), while no other thread works on sounds.
//   In:  r3 the voice; r4 1 to stop it at once
//   Out: r3 = what the function gives
// (name unconfirmed)
H3_REPLACE_INT(821380E0, voice_stop, {
    const uint32_t voice = ctx.r3.u32, atOnce = ctx.r4.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, voice, 60, atOnce);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Somebody has finished with one of the things that several threads share. Takes it from the list of those that wait; if it wasn't
// there, asks the part below it, and gives the thing back.
//   In:  r3 the thing {.., +76 the part below it}; r4 bits: 1 there is nothing left to wait for
//   Out: r3 = below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(82138138, shared_item_end_use, {
    constexpr uint32_t kWasNotWaiting = 0x80004004;
    const uint32_t thing = ctx.r3.u32;
    uint32_t bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t status = frame.Address(0);
    // Did it still wait? Then it is over with that
    uint32_t result = Call(ctx, base, shared_item_cancel, thing);
    if (result != kWasNotWaiting)
        return result;
    // The part below gets the same request
    if (const uint32_t below = Load32(thing + 76); below != 0)
    {
        result = CallMethod(ctx, base, below, 52, bits);
        if (int32_t(result) < 0)
            return result;
        if ((bits & 1) == 0)
        {
            // Is the part below done?
            result = CallMethod(ctx, base, Load32(thing + 76), 44, status);
            if (int32_t(result) < 0)
                return result;
            if ((Load8(status) & 1) == 0)
                bits = (bits & 0xFF) | 1;
        }
    }
    return Call(ctx, base, shared_item_end, thing, bits);
})

// Lets the voice at the end of the sound engine go on, or stop, when a buffer has been played.
//   In:  r3 the device {.., +16 the voice, .., +184 its state, .., +264 (byte) bits, .., +296 a lock}; r4 bits: 1 all of it has ended
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82138468, sound_device_buffer_ended, {
    enum { kIsActive = 1, kIsEnding = 2, kStartsSoon = 4, kIsPausing = 16 };  // the voice's bits
    constexpr uint32_t kHowMany = 0x82018F10;
    const uint32_t device = ctx.r3.u32, hasEnded = ctx.r4.u32 & 1;
    // (bit 2: something waits for the end)
    if (hasEnded != 0 && (Load8(device + 264) & 2) != 0)
    {
        Take(ctx, base, device + 296);
        Call(ctx, base, sub_826C7D20, Load32(device + 184));
        Give(ctx, base, device + 296);
    }

    const uint32_t voice = device + 16;
    Take(ctx, base, kAudioLock);
    // The lock keeps the sound engine from changing the voice meanwhile
    const uint32_t bits = Load8(voice + 156);
    if ((bits & kIsActive) != 0)
    {
        // 87 and 4 are numbers of the voice's own messages: it ends, or it goes on
        if (hasEnded != 0 || (bits & (kIsEnding | kIsPausing)) != 0)
        {
            CallMethod(ctx, base, voice, 84, 87u, 0u);
        }
        else if ((bits & kStartsSoon) == 0)
        {
            CallMethod(ctx, base, voice, 84, 4u, 4u);
            Store16(voice + 158, Load16(kHowMany));
        }
    }
    Give(ctx, base, kAudioLock);
    return 0u;
})

// Gives back one of the things that several threads share: ends it at once, or marks it so that it ends later.
//   In:  r3 the thing {.., +61 (byte) bits: 1 it is in use, 4 it is to end, .., +62 and +64 (2 bytes each) two counters}; r4 bits: 1 end
//        it at once
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82138648, shared_item_end, {
    enum { kIsUsed = 1, kIsToEnd = 4, kEnds = 1 | 4 | 64 };
    const uint32_t thing = ctx.r3.u32, atOnce = ctx.r4.u32 & 1;
    Call(ctx, base, stub_return_false);
    // Later: only mark it. The sound engine ends it when it comes to it
    if (atOnce == 0)
    {
        Take(ctx, base, kAudioLock);
        if ((Load8(thing + 61) & kIsUsed) == 0)
            Give(ctx, base, kAudioLock);
        else
        {
            Take(ctx, base, kAudioLock);
            Store8(thing + 61, Load8(thing + 61) | kIsToEnd);
            Give(ctx, base, kAudioLock);
            Give(ctx, base, kAudioLock);
            Store16(thing + 64, Load16(thing + 62));
        }
    }
    else
    {
        Take(ctx, base, kAudioLock);
        // At once: wait until the hardware doesn't read it any more, and take its marks away
        Call(ctx, base, sound_wait_until_free, Load32(kAudioHardware), thing);
        if ((Load8(thing + 61) & kIsUsed) != 0)
        {
            Take(ctx, base, kAudioLock);
            Store8(thing + 61, Load8(thing + 61) & (0xFF & ~uint32_t(kEnds)));
            Give(ctx, base, kAudioLock);
            CallMethod(ctx, base, thing, 80);
        }
        Give(ctx, base, kAudioLock);
    }
    Call(ctx, base, stub_return_false);
    return 0u;
})

// Stops a voice, and then the part below it.
//   In:  r3 the voice {its functions, .., +76 the part below it, or 0}
//   Out: r3 = below 0 when something went wrong
// (name unconfirmed)
H3_REPLACE_INT(82138B28, voice_stop_with_part, {
    const uint32_t voice = ctx.r3.u32, result = CallMethod(ctx, base, voice, 60, 1u);
    if (int32_t(result) < 0 || Load32(voice + 76) == 0)
        return result;
    return CallMethod(ctx, base, Load32(voice + 76), 32);
})

// Is one of the bits of a sound buffer set?
//   In:  r3 the buffer {.., +4 bits}
//   Out: r3 = 1 or 0: bit 18
// (name unconfirmed)
H3_REPLACE_INT(82138C90, sound_buffer_has_bit, { return Load32(ctx.r3.u32 + 4) >> 18 & 1; })

// Prepares the descriptions of a set of textures for the hardware: copies each from where it was made, and takes the addresses out,
// because the pictures themselves aren't there yet.
//   In:  r3 the set {how many, +4 bits: 0x20000 it is prepared, +8 the textures, 96 bytes each}
//   Out: r3 = 1, or 0 when one of them was made for exactly this hardware and can't be used so
// (name unconfirmed)
H3_REPLACE_INT(82138DE8, texture_set_prepare, {
    constexpr uint32_t kHardwareKind = 0x7FEA1818, kAddress = 0xFFFFF000;  // a register of the hardware, lowest byte first
    enum { kHasPicture = 1, kHasSmaller = 2 };
    const uint32_t set = ctx.r3.u32;
    if ((Load32(set + 4) & kIsPrepared) != 0)
        return 1u;
    const uint32_t count = Load32(set), wrongKind = __builtin_bswap32(Load32(kHardwareKind)) ^ 0x200;
    // First look whether all of them can be used
    for (uint32_t i = 0; i < count; ++i)
        if (Load16(Load32(set + 8) + i * kTextureBytes + 80) == wrongKind)
            return 0u;

    for (uint32_t i = 0; i < Load32(set); ++i)
    {
        const uint32_t texture = Load32(set + 8) + i * kTextureBytes, from = Load32(texture + 64) & ~15u;
        // The first 16 bytes are written before the others, as the two places may be the same
        const uint32_t middle[] = { Load32(from + 16), Load32(from + 20), Load32(from + 24), Load32(from + 28) };
        const uint32_t last[] = { Load32(from + 32), Load32(from + 36), Load32(from + 40), Load32(from + 44) };
        Copy(texture, from, 16);
        for (uint32_t k = 0; k < 4; ++k)
        {
            Store32(texture + 16 + 4 * k, middle[k]);
            Store32(texture + 32 + 4 * k, last[k]);
        }
        // Which pictures does the texture have: the large one, and the smaller copies? Take out the addresses of those that it has not
        const uint32_t head = Load32(texture), pictures = head >> 20 & 3;
        if ((pictures & kHasPicture) == 0)
        {
            Store32(texture + 20, 0);
            Store32(texture, head & kAddress);
            Store32(Load32(set + 8) + i * kTextureBytes + 84, 0);
        }
        if ((pictures & kHasSmaller) == 0)
        {
            const uint32_t smaller = Load32(texture + 4);
            Store32(texture + 24, 0);
            Store32(texture + 4, smaller & kAddress);
            Store32(Load32(set + 8) + i * kTextureBytes + 88, 0);
        }
        // (none at all)
        if (pictures == 0)
            Store32(texture + 16, Load32(texture + 16) & 0x7FFFFFFF);
    }
    Store32(set + 4, Load32(set + 4) | kIsPrepared);
    return 1u;
})

// Ends what a voice still has to do, and makes it silent.
//   In:  r3 the voice {its functions, .., +152 what it plays, +156 (byte) bits: 1 it is active}
//   Out: r3 = 0, or 0x8000FFFF while it is still active
// (name unconfirmed)
H3_REPLACE_INT(82139010, voice_end_all, {
    const uint32_t voice = ctx.r3.u32;
    if ((Load8(voice + 156) & 1) != 0)
        return 0x8000FFFFu;
    // One after another, until there is nothing left
    while (CallMethod(ctx, base, voice, 92, 0u, 0x80004004u) != 0)
    {
    }
    CallMethod(ctx, base, voice, 84, 24u, 0u);
    Store32(voice + 152, 0);
    return 0u;
})

// Gives a number of a texture that tells how its colors are kept: the format of the second part.
//   In:  r3 the set of textures (see 82138DE8); r4 which one
//   Out: r3 = five bits
// (name unconfirmed)
H3_REPLACE_INT(82139160, texture_set_get_second_format, {
    const uint32_t set = ctx.r3.u32;
    uint32_t texture = ctx.r4.u32 * kTextureBytes + Load32(set + 8);
    if ((Load32(set + 4) & kIsPrepared) == 0)
        texture = Load32(texture + 64);
    return Load32(texture + 12) >> 26 & 31;
})

// The same for the first part.
//   In:  r3 the set of textures; r4 which one
//   Out: r3 = five bits
// (name unconfirmed)
H3_REPLACE_INT(82139198, texture_set_get_first_format, {
    const uint32_t set = ctx.r3.u32;
    uint32_t texture = ctx.r4.u32 * kTextureBytes + Load32(set + 8);
    if ((Load32(set + 4) & kIsPrepared) == 0)
        texture = Load32(texture + 64);
    return Load32(texture + 8) >> 26 & 31;
})

// Takes a free packet from a pool, and tells the pool's owner about it.
//   In:  r3 the pool {.., +160 a function of the owner, or 0; the word before the pool is the owner's}; r4 a packet that is known
//        already, or 0; r5 passed on
//   Out: r3 = the packet, or 0 when none is free
// (name unconfirmed)
H3_REPLACE_INT(821391D0, packet_pool_take, {
    const uint32_t pool = ctx.r3.u32, given = ctx.r4.u32, extra = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128 - 80);
    const uint32_t packet = Call(ctx, base, packet_pool_move_to_waiting, pool, given);
    if (packet == 0 || Load32(pool + 160) == 0)
        return packet;
    // Tell the owner: {whose pool, the packet's number, what was handed over}
    const uint32_t message = frame.Address(0), function = Load32(pool + 160);
    Store32(message + 8, extra);
    Store32(message, Load32(pool - 4));
    Store32(message + 4, Load32(packet + 36));
    CallIndirect(ctx, base, function, message);
    return packet;
})

// Takes a packet out of a pool's list of free ones and hangs it at the end of those that wait.
//   In:  r3 the pool {its functions, +4 the free ones {first, last, where in a packet its links are}, +16 those that wait (the same),
//        .., +104 48 bytes of state}; r4 the packet, or 0 for the first free one
//   Out: r3 = the packet, or 0 when none is free
// (name unconfirmed)
H3_REPLACE_INT(82139230, packet_pool_move_to_waiting, {
    const uint32_t pool = ctx.r3.u32, available = pool + 4, waiting = pool + 16;
    uint32_t packet = ctx.r4.u32;
    Take(ctx, base, kAudioLock);
    if (packet == 0)
    {
        // An empty list points to itself
        const uint32_t first = Load32(available);
        packet = first != available ? first - Load32(available + 8) : 0;
        if (packet == 0)
        {
            Give(ctx, base, kAudioLock);
            return 0u;
        }
    }
    // Out of the list that it is in: its neighbors now know each other
    const uint32_t link = packet + Load32(available + 8);
    if (Load32(link) != link)
    {
        Store32(Load32(link) + 4, Load32(link + 4));
        Store32(Load32(link + 4), Load32(link));
        Store32(link + 4, link);
        Store32(link, link);
    }
    // To the end of the other
    const uint32_t newLink = packet + Load32(waiting + 8);
    Store32(newLink, waiting);
    Store32(newLink + 4, Load32(waiting + 4));
    Store32(waiting + 4, newLink);
    Store32(Load32(newLink + 4), newLink);
    Call(ctx, base, memory_fill, pool + 104, 0u, 48u);
    Store8(packet + 116, 0);
    CallMethod(ctx, base, pool, 84, 32u, 32u);
    Give(ctx, base, kAudioLock);
    return packet;
})

// Stops the voice of a channel, and what belongs to it.
//   In:  r3 the channel {.., +12 its voice}
//   Out: r3 is what the last function left
// (name unconfirmed)
H3_REPLACE_INT(821394C0, channel_stop_voice, {
    const uint32_t channel = ctx.r3.u32;
    Call(ctx, base, voice_stop, Load32(channel + 12), 1u);
    return Call(ctx, base, sound_voice_stop_with_part, Load32(channel + 12));
})

// Notes for one picture which channels are free and what the sound engine counts.
//   In:  nothing
//   Out: r3 = the notes {a bit for each channel in 7 words, +28 5 numbers, +48 5 numbers, +68 the bits as they were before anything
//        was started}
// (name unconfirmed)
H3_REPLACE_INT(82139578, sound_note_free_channels, {
    constexpr uint32_t kChannelBytes = 32, kState = 0xF000;
    const uint32_t notes = Load32(kSoundSystem);
    // Begin with everything 0
    Call(ctx, base, memory_fill, notes, 0u, 96u);
    // Is this channel free? The upper four bits of its word are its state, 0 for free
    for (int32_t i = 0; i < int32_t(Load32(kSoundVoices + 6312)); ++i)
    {
        const uint32_t word = notes + uint32_t(i >> 5) * 4, bit = 1u << (i & 31);
        const bool isFree = (Load16(kSoundVoices + 40 + uint32_t(i) * kChannelBytes) & kState) == 0;
        Store32(word, isFree ? Load32(word) | bit : Load32(word) & ~bit);
    }
    // The numbers of the sound engine
    for (uint32_t i = 0; i < 5; ++i)
    {
        Store32(notes + 28 + 4 * i, Load32(kSoundVoices + 4 * i));
        Store32(notes + 48 + 4 * i, Load32(kSoundVoices + 20 + 4 * i));
    }
    Copy(notes + 68, notes, 28);
    return ctx.r3.u32;
})

// Sets the values of an effect of the sound engine (its own function 8), while no other thread works on sounds.
//   In:  r3 the voice with the effect; r4 which effect; r5 the values; r6 how many bytes; r7 when
//   Out: r3 = what the function gives
// (name unconfirmed)
H3_REPLACE_INT(82139C80, voice_set_effect_values, {
    const uint32_t voice = ctx.r3.u32, effect = ctx.r4.u32, values = ctx.r5.u32, bytes = ctx.r6.u32, when = ctx.r7.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, voice, 32, effect, values, bytes, when);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Passes values on to one of the effects in a row.
//   In:  r3 the row {.., +36 the effects, 8 bytes each, .., +60 (byte) how many}; r4 which one (byte); r5 to r7 passed on
//   Out: r3 = what the effect gives, or 0x80070057 when there is no such effect
// (name unconfirmed)
H3_REPLACE_INT(82139CF0, effect_row_set_values, {
    const uint32_t row = ctx.r3.u32, which = ctx.r4.u32 & 0xFF, first = ctx.r5.u32, second = ctx.r6.u32, third = ctx.r7.u32;
    if (which >= Load8(row + 60))
        return 0x80070057u;
    return CallMethod(ctx, base, Load32(Load32(row + 36) + which * 8), 16, first, second, third);
})

// Sets how loud a voice goes to each of the outputs (its own function 10), while no other thread works on sounds.
//   In:  r3 the voice; r4 a list of values
//   Out: r3 = what the function gives
// (name unconfirmed)
H3_REPLACE_INT(82139E20, voice_set_outputs, {
    const uint32_t voice = ctx.r3.u32, values = ctx.r4.u32;
    Call(ctx, base, __imp__RtlEnterCriticalSection, kEngineLock);
    const uint32_t result = CallMethod(ctx, base, voice, 40, values);
    Call(ctx, base, __imp__RtlLeaveCriticalSection, kEngineLock);
    return result;
})

// Gives each output of a voice its new values.
//   In:  r3 the voice {.., +61 (byte) bits, .., +72 its outputs, 12 bytes each {.., +4 the output}}; r4 the list {(byte) how many, +4
//        8 bytes for each {(byte) which output, +4 the values}}
//   Out: r3 = 0, or below 0 as soon as one didn't work
// (name unconfirmed)
H3_REPLACE_INT(82139E78, voice_update_outputs, {
    const uint32_t voice = ctx.r3.u32, list = ctx.r4.u32, isIdle = ~uint32_t(Load8(voice + 61)) & 1;
    uint32_t result = 0;
    for (uint32_t i = 0; i < Load8(list) && int32_t(result) >= 0; ++i)
    {
        const uint32_t entry = Load32(list + 4) + i * 8, output = Load32(voice + 72) + uint32_t(Load8(entry)) * 12;
        result = CallMethod(ctx, base, Load32(output + 4), 56, Load32(entry + 4), isIdle);
    }
    return result;
})

namespace
{
    // A sound that goes on (such as an engine, wind or music): 292 bytes in the list at 0x827E3650
    //   {.., +4 its tag, .., +16 where it is, .., +20 how strong it should be, .., +92 (byte) bits: 1 it ends, 2 marked, 4 no single
    //   sounds, +93 (byte) stay when marked, +94 (byte) 2 for silent, +95 (byte) at which picture it was last asked for, +96 what it
    //   belongs to, +100 when each of its single sounds comes next, .., +148 its tracks, 36 bytes each {the sound that plays now, ..,
    //   +14 (byte) .., +16 how strong it is now, ..}}
    constexpr uint32_t kLoopingBytes = 292;
    // A sound that plays now: 192 bytes {.., +2 (byte) kind, +12 its tag, +16 the looping sound, .., +107 (byte) .., .., +116 the next one
    // of the same track, .., +152 pitch, +156 how loud, .., +164 (byte) range of pitch, .., +176 (2 bytes) its channel, or 0xFFFF}
    constexpr uint32_t kPlayingBytes = 192;
    constexpr uint32_t kSilence = 0xC2800000;  // -64 decibels

    uint32_t PlayingSound(uint32_t handle) { return Element(Load32(kPlayedSounds), handle, kPlayingBytes); }
    uint32_t LoopingSound(uint32_t handle) { return Element(Load32(kLoopingSoundTable), handle, kLoopingBytes); }

    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        const uint32_t index = Call(ctx, base, data_next_index, table, (handle + 1) & 0xFFFF);
        if (index == kNone)
            return kNone;
        return uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * index)) << 16 | index;
    }

    // Moves a track's strength toward what it should be, as fast as its kind of sound allows
    void MoveStrength(uint32_t source, uint32_t track)
    {
        const uint32_t playing = Load32(track);
        if (playing == kNone)
            return;
        const uint32_t kind = uint32_t(Short(TagData(Load32(PlayingSound(playing) + 12)) + 12));
        const double perSecond = Real(Load32(Load32(kSoundTags) + 16) + kind * 68 + 24);
        if (std::fabs(perSecond) < Real(kAlmostNothing))
        {
            StoreFloat(track + 16, Real(source + 20));  // at once
            return;
        }
        const double now = Real(track + 16), most = Single(Real(Load32(kSoundSystem) + 608) * perSecond);
        const double wanted = Single(Real(source + 20) - now), least = -most;
        double step = most;
        if ((wanted > least ? wanted : least) < most)
            step = wanted > least ? wanted : least;
        StoreFloat(track + 16, Single(step + now));
    }
}

// Lets all sounds that go on go on: each track gets its pitch, begins its next piece or another range of pitch, and the single sounds
// that belong to them (such as birds) come at random times. Those that nobody has asked for anymore end.
//   In:  r3 (byte) not 0 when the game goes on
//   Out: r3 = -1
// (name unconfirmed)
H3_REPLACE_INT(8213A0E0, looping_sounds_update, {
    enum { kEnds = 1, kIsMarked = 2, kHasNoSingles = 4 };
    enum { kOnlyBefore = 1, kOnlyAtEnd = 2 };                                                      // when a single sound may come
    constexpr uint32_t kOwnerBytes = 28;
    constexpr uint32_t kThousand = 0x820336F0, kCrossfade = 0x82022B14, kMostRanges = 12, kMixesRanges = 0x800, kGoesOn = 2;
    constexpr uint32_t kSilent = 2, kIsQuietFarAway = 0x80;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t goesOn = ctx.r3.u32 & 0xFF;
    GuestFrame frame(ctx, base, 624 - 80);

    for (uint32_t handle = Call(ctx, base, data_next_handle, Load32(kLoopingSoundTable), kNone); handle != kNone;
         handle = NextHandle(ctx, base, Load32(kLoopingSoundTable), handle))
    {
        // Nobody has asked for it in this picture: end it
        const uint32_t source = LoopingSound(handle);
        if (goesOn != 0 && Load8(source + 95) != Load8(Load32(kSoundSystem) + 160) &&
            ((Load8(source + 92) & kIsMarked) == 0 || Load8(source + 93) == 0))
        {
            Call(ctx, base, playing_sound_delete, handle);
            continue;
        }

        // Each track of the sound, such as the engine and the wheels of a car
        const uint32_t definition = TagData(Load32(source + 4));
        for (int32_t number = 0; number < int32_t(Load32(definition + 40)); ++number)
        {
            const uint32_t track = source + 148 + uint32_t(number) * 36, rules = Load32(definition + 44) + uint32_t(number) * 144;
            Store8(track + 14, 0);
            // (nothing of it is heard)
            if (Load8(source + 94) == kSilent)
                continue;
            MoveStrength(source, track);
            if (goesOn == 0 || Load32(track) == kNone)
                continue;

            // The pitch, from how strong the track is
            const uint32_t playing = PlayingSound(Load32(track)), tag = Load32(playing + 12), sound = TagData(tag);
            const uint32_t pitches = Load32(Load32(kSoundTags) + 28) + uint32_t(Short(sound + 14)) * 20;
            const double low = Single(double(Short(pitches + 8))), high = Single(double(Short(pitches + 10)));
            const double pitch = Single(Single(Single(high - low) * Real(track + 16) + low) + Real(playing + 152));
            // Its random number: the owner's, so that all sounds of one owner fit together
            uint32_t owner = Load32(kSoundCache);
            if (Load32(source + 96) != kNone)
                owner = Element(Load32(kSoundImpulses), Load32(source + 96), kOwnerBytes);
            if (Load32(owner + 4) == kNone)
                NextRandom(owner + 8);
            const uint32_t seed = frame.Address(8);
            Store32(seed, Load32(owner + 8));
            const uint32_t oldRange = uint32_t(Byte(playing + 164)), trackNumber = uint32_t(int32_t(int16_t(number)));
            ctx.f1.f64 = pitch;
            // A sound is recorded at several pitches. Which recording fits?
            const int32_t range = int16_t(Call(ctx, base, sound_choose_pitch_range, sound, 0u, oldRange));

            if ((Load16(sound) & kMixesRanges) == 0)
            {
                // Only one range at a time: go over to the new one
                if (range == int32_t(oldRange))
                    continue;
                const uint32_t loop = Load32(playing + 16);
                uint32_t next = Call(ctx, base, sound_channel_find, loop, Load32(playing + 12), uint32_t(range), trackNumber);
                // (none could be started; the old one stays)
                if (next == kNone)
                {
                    next = Call(ctx, base, sound_source_play_track, loop, Load32(playing + 12), uint32_t(range), trackNumber, kGoesOn,
                        seed);
                }
                if (next == kNone)
                    continue;
                StoreFloat(PlayingSound(next) + 152, Real(playing + 152));
                const uint32_t before = Load32(track);
                ctx.f1.f64 = Real(kCrossfade);
                Call(ctx, base, sound_instances_crossfade, 1u, 10u, 0u, next, before);
                Store32(track, next);
                continue;
            }

            // All ranges that fit the pitch play together, each as loud as it fits. Which ones play already?
            std::array<uint32_t, kMostRanges> loudness, sounds;
            loudness.fill(kSilence);
            sounds.fill(kNone);
            const uint32_t first = Load32(track);
            for (uint32_t other = first; other != kNone;)
            {
                const uint32_t data = PlayingSound(other);
                if (Load32(data + 12) == tag && Load8(data + 2) == 2)
                    sounds[size_t(Byte(data + 164))] = other;
                other = Load32(data + 116);
                if (other == first)
                    break;  // they hang together in a ring
            }
            uint32_t fitting = 0;
            for (int32_t i = 0; i < Byte(sound + 3); ++i)
            {
                const uint32_t entry = Load32(Load32(kSoundTags) + 64) + uint32_t(Short(sound + 6) + i) * 12;
                const uint32_t limits = uint32_t(Short(entry + 2)) * 14 + Load32(Load32(kSoundTags) + 52);
                ctx.f1.f64 = pitch;
                loudness[size_t(i)] = Call(ctx, base, sound_get_distance_fade, sound, entry);
                if (!(pitch < Single(double(Short(limits + 2)))) && !(pitch > Single(double(Short(limits + 4)))))
                    fitting |= ShiftBit(uint32_t(i));
            }
            const int32_t ranges = Byte(sound + 3);
            for (int32_t i = 0; i < ranges; ++i)
            {
                uint32_t& other = sounds[size_t(i)];
                const bool fits = (fitting & ShiftBit(uint32_t(i))) != 0;
                if (!fits && other != kNone)
                {
                    // This one isn't heard anymore
                    const uint32_t data = PlayingSound(other);
                    if (Load16(data + 176) != 0xFFFF)
                    {
                        Call(ctx, base, sound_channel_reset, uint32_t(Load16(data + 176)));
                        Store16(data + 176, 0xFFFF);
                    }
                    Call(ctx, base, sound_release_permutation, data);
                    Call(ctx, base, sound_end, other, 8u);
                    other = kNone;
                }
                if (fits && other == kNone)
                {
                    const uint32_t started = Call(ctx, base, sound_source_play_track, handle, tag, uint32_t(i), trackNumber, kGoesOn, seed);
                    if (started != kNone)
                    {
                        if (range == i)
                            Store32(track, started);
                        other = started;
                        Store32(PlayingSound(started) + 156, kSilence);
                    }
                }
                if (other == kNone)
                    continue;
                const uint32_t data = PlayingSound(other);
                StoreFloat(data + 156, Single(Real(rules + 8) + double(std::bit_cast<float>(loudness[size_t(i)]))));
                Store8(data + 107, 0xFF);
            }
        }

        // The single sounds
        if (Load8(source + 94) == kSilent || (Load8(source + 92) & kHasNoSingles) != 0)
            continue;
        for (int32_t i = 0; i < int32_t(Load32(definition + 52)); ++i)
        {
            const uint32_t when = source + 100 + uint32_t(i) * 4, single = Load32(definition + 56) + uint32_t(i) * 60;
            if (Load32(single + 16) == kNone || int32_t(Load32(when)) >= int32_t(Load32(Load32(kSoundSystem) + 168)))
                continue;
            // Some come only while the sound goes on, others only when it ends
            const uint32_t bits = Load32(single + 32);
            if ((bits & kOnlyBefore) != 0 && (Load8(source + 92) & kEnds) != 0)
                continue;
            if ((bits & kOnlyAtEnd) != 0 && (Load8(source + 92) & kEnds) == 0)
                continue;
            // Where does it come from? It has a place of its own around the sound
            const uint32_t message = frame.Address(192), problem = frame.Address(24);
            Store16(message + 12, 0);
            if (!True(Call(ctx, base, looping_sound_make_start_message, single, handle, message)))
                continue;
            if (Call(ctx, base, sound_play_if_heard, Load32(single + 16), message, problem) == kNone && Load32(problem) != 1)
                continue;
            // The next one comes after a random time between two limits
            const double part = NextRandomUnit(h3::hooks::LocalRandomSeedAddress()), least = Real(single + 20),
                more = Single(Real(single + 24) - least);
            const double now = ToReal(Load32(Load32(kSoundSystem) + 168));
            Store32(when, uint32_t(objects::TruncateToInt32(Single(Single(more * part + least) * Real(kThousand) + now))));
        }
    }

    // Of sounds that are of the same kind only the nearest ones are heard
    const uint32_t seen = frame.Address(32);
    for (uint32_t i = 0; i < 4; ++i)
        Store32(seen + 4 * i, 0);
    for (uint32_t handle = NextHandle(ctx, base, Load32(kLoopingSoundTable), kNone); handle != kNone;
         handle = NextHandle(ctx, base, Load32(kLoopingSoundTable), handle))
    {
        // Each of them is looked at once: the first of a kind marks all others of the same kind
        const uint32_t index = handle & 0xFFFF;
        if ((Load32(seen + (index >> 5) * 4) & ShiftBit(index & 31)) != 0)
            continue;
        const uint32_t tag = Load32(LoopingSound(handle) + 4);
        if ((Load32(TagData(tag)) & kIsQuietFarAway) != 0)
            continue;
        const uint32_t playing = Call(ctx, base, sound_get_playing_tag, handle);
        if (playing == kNone)
            continue;
        Call(ctx, base, looping_sounds_get_greatest_distance, handle, seen, tag, playing);
        Call(ctx, base, sounds_mark_out_of_reach, handle, playing);
    }
    return ctx.r3.u32;
})

// How far away may a sound that goes on be to be heard still, when only a certain number of the same kind may be heard?
//   In:  r3 the first of them; r4 a bit for each that was looked at (is changed); r5 the tag of the looping sound; r6 the tag of the
//        sound that it plays now
//   Out: f1 = the distance
// (name unconfirmed)
H3_REPLACE_FLOAT(8213ABA8, looping_sounds_get_greatest_distance, {
    constexpr uint32_t kLeast = 0x82022024, kLimitBytes = 152, kMost = 16;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t firstHandle = ctx.r3.u32, seen = ctx.r4.u32, looping = ctx.r5.u32, wanted = ctx.r6.u32;
    GuestFrame frame(ctx, base, 272 - 80);
    const uint32_t distanceAt = frame.Address(0);
    const double largest = Real(kLargest);
    std::array<double, kMost> nearest;
    nearest.fill(largest);
    // How many of this kind may be heard
    const int32_t kind = Short(TagData(looping) + 36);
    const uint32_t globals = Load32(kGameGlobalsTag), limits = Load32(globals + 188) != 0 ? Load32(globals + 192) : 0;
    const int32_t count = Short(Load32(TagData(Load32(limits + 12)) + 4) + uint32_t(kind) * kLimitBytes);

    double greatest = largest;
    int32_t worst = -1;  // the place whose distance is the greatest
    for (uint32_t handle = firstHandle; handle != kNone; handle = NextHandle(ctx, base, Load32(kLoopingSoundTable), handle))
    {
        const uint32_t index = handle & 0xFFFF, source = LoopingSound(handle), word = seen + (index >> 5) * 4;
        // Only those of the same kind, and each only once
        if (Call(ctx, base, sound_get_playing_tag, handle) != wanted || (Load32(word) & ShiftBit(index & 31)) != 0)
            continue;
        Store32(word, Load32(word) | ShiftBit(index & 31));
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = largest;
        Call(ctx, base, sound_find_nearest_listener, source + 16, 0u, 0u, distanceAt);
        // How far is it from the nearest player?
        const double distance = Real(distanceAt);
        if (distance > greatest)
            continue;
        // Look for the farthest one of those that are noted
        if (worst == -1)
        {
            double most = Real(kLeast);
            for (int32_t i = 0; i < count; ++i)
            {
                if (nearest[size_t(i)] > most)
                {
                    worst = i;
                    most = nearest[size_t(i)];
                }
            }
        }
        if (worst == -1)
            continue;
        // It takes the place of the one that is farthest away
        const double before = nearest[size_t(worst)];
        if (before > distance)
        {
            nearest[size_t(worst)] = distance;
            greatest = before;
            worst = -1;
        }
        else if (greatest > distance)
        {
            greatest = distance;
        }
    }
    return greatest;
})
