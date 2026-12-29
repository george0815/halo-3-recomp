// The two functions that keep the game's sounds going from tick to tick: one for a channel that plays a sound in several parts, and one
// for the background sounds of the rooms around a player.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8208B4D8, level_drawing_get_flag);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(820F9390, sound_get_gain);
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9B38, sound_channel_settings_get);
H3_GAME_FUNCTION(820FA4F8, sound_permutation_pick_random);
H3_GAME_FUNCTION(820FA7E8, sound_channel_start);
H3_GAME_FUNCTION(82127618, structure_get_background_sounds);
H3_GAME_FUNCTION(82127C50, disc_distance);
H3_GAME_FUNCTION(82129E48, sound_doppler_pitch);
H3_GAME_FUNCTION(8213ADB8, sound_channel_is_audible);
H3_GAME_FUNCTION(8213AE18, sound_voice_queue_permutation);
H3_GAME_FUNCTION(8213E2D8, sound_channel_apply);
H3_GAME_FUNCTION(821A73A8, entry_flag_3_set);
H3_GAME_FUNCTION(821A7CB8, sound_codecs_match);
H3_GAME_FUNCTION(821F92F0, sound_play_next_part);
H3_GAME_FUNCTION(821F9590, sound_record_value_get);
H3_GAME_FUNCTION(821F9618, sound_permutation_played);
H3_GAME_FUNCTION(82288C88, sound_layer_set);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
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

    constexpr uint32_t kMinusSixtyFour = 0xC2800000, kTinyNumber = 0x8202490C;
    // Goes from one value to another, but by one step at most
    double StepTo(double from, double to, double step)
    {
        const double way = Single(to - from), least = -step, atLeast = way > least ? way : least;
        return Single(from + (atLeast < step ? atLeast : step));
    }
    // From 0 to 1: first slowly, then fast, then slowly again
    double SmoothStep(double t, double zero, double one)
    {
        constexpr uint32_t kThree = 0x820242D4, kTwo = 0x820242D8;
        const double square = Single(t * t);
        const double value = Single(square * Real(kThree) - Single(Single(t * square) * Real(kTwo)));
        return value > zero ? (value < one ? value : one) : zero;
    }
    // Which piece of a recording comes after this one, or -1
    int32_t NextPiece(uint32_t recording, uint32_t piece)
    {
        const int32_t now = int16_t(piece);
        return recording != 0 && now < int32_t(Load16(recording + 12)) - 1 ? int16_t(now + 1) : -1;
    }
    // Sets up a new entry in the list of sounds that go on. Gives its handle, or NONE
    uint32_t NewSound(PPCContext& ctx, uint8_t* base, uint32_t tag, double strength)
    {
        constexpr uint32_t kSoundSize = 28;
        const uint32_t handle = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kLoopingSounds));
        if (handle == kNone)
            return kNone;
        const uint32_t sound = TlsElement(ctx, tls::kLoopingSounds, handle, kSoundSize);
        Store32(sound + 12, tag);
        Store32(sound + 16, kNone);
        Store8(sound + 2, 3);
        Store16(sound + 4, 512 | 1);
        Store16(sound + 6, 0xFFFF);
        Store8(sound + 3, 0);
        Store32(sound + 20, 0);
        Store8(sound + 26, 0xFF);
        Store16(sound + 24, 0xFFFF);
        StoreFloat(sound + 8, strength);
        return handle;
    }
}

// Goes on with a channel that plays one part of a sound that has several (a beginning, a middle that repeats, an end): gives it its new
// loudness and pitch, and gives it the next piece in time, so that no gap is heard.
//   In:  r3 channel; r4 loudness to add in decibels, the bits of a real number; r5 how it shall sound {.., +20 how strongly speed changes
//        the pitch, ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8213D7F0, sound_channel_update_looping, {
    constexpr uint32_t kFollowing = 0x8203616C;
    constexpr uint32_t kChannelSize = 36, kPlayingSize = 192, kTrackSize = 36, kTrackDefinitionSize = 144, kStateSize = 28;
    enum : uint32_t { kNeedsPiece = 8, kIsOver = 64, kHasBegun = 512 };                          // bits of the sound that plays
    enum : uint32_t { kEndsAfterThis = 2, kHasOwnSeed = 16, kHasState = 32 };                    // bits of the definition; names unconfirmed
    constexpr int32_t kStateIsFull = 5;
    const uint32_t channelNumber = ctx.r3.u32, extra = ctx.r4.u32, how = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1424);
    const uint32_t channel = Load32(kSoundChannels) + uint32_t(int32_t(int16_t(channelNumber))) * kChannelSize, handle = Load32(channel);
    const uint32_t playing = Load32(Load32(kPlayedSounds) + 68) + (handle & 0xFFFF) * kPlayingSize, part = playing + 100;
    const uint32_t tables = Load32(kSoundTags), sound = TagData(Load32(playing + 12)), loopHandle = Load32(playing + 16);
    // Where the range of pitches is described that plays now. The next part of a loop is a sound of its own, so ask for the tag each time
    const auto PitchRange = [&] {
        const uint32_t now = TagData(Load32(playing + 12));
        return Load32(Load32(kSoundTags) + 64) + uint32_t(Short(now + 6) + int8_t(Load8(playing + 164))) * 12;
    };
    uint32_t range = PitchRange();
    if (loopHandle == kNone)
        return ctx.r3.u32;
    // The loop to which it belongs {number, .., +4 tag, .., +16 bits, .., +92 bits, +96 state, .., +148 its tracks}
    const uint32_t loops = Load32(kLoopingSoundTable);
    if (int32_t(loopHandle & 0xFFFF) >= int32_t(Load32(loops + 56)))
        return ctx.r3.u32;
    const uint32_t loop = Load32(loops + 68) + Load32(loops + 36) * (loopHandle & 0xFFFF);
    if (Short(loop) == 0 || Short(loop) != int32_t(loopHandle) >> 16)
        return ctx.r3.u32;
    const uint32_t loopDefinition = TagData(Load32(loop + 4)), trackNumber = uint32_t(int32_t(int8_t(Load8(part + 4))));
    const uint32_t track = loop + trackNumber * kTrackSize + 148, trackDefinition = Load32(loopDefinition + 44) + trackNumber * kTrackDefinitionSize;
    const auto State = [&](uint32_t which) { return Load32(Load32(kSoundImpulses) + 68) + (which & 0xFFFF) * kStateSize; };
    const uint32_t state = Load32(loop + 96) == kNone ? Load32(kSoundCache) : State(Load32(loop + 96));
    const bool isMain = Load32(track) == handle;  // the channel that the track counts on, not one that fades out

    // How it sounds now {.., +8 pitch, +12 loudness, .., +92 state; then +96 bits and more for each loudspeaker}
    const uint32_t settings = frame.Address(48), layer = settings + 96, scratch = frame.Address(32);
    const auto Whole16 = [](uint32_t at) { return Single(double(Short(at))); };
    const uint32_t pitches = Load32(tables + 28) + uint32_t(Short(sound + 14)) * 20;
    const double lowest = Whole16(pitches + 8);
    const double pitch = Single(Single(Single(Whole16(pitches + 10) - lowest) * Real(track + 16) + Real(playing + 152)) + lowest);
    const double strength = Real(playing + 28);
    Store32(settings, 0);
    Call(ctx, base, memory_fill, settings + 4, 0u, 92u);
    Store32(layer, 0);
    Call(ctx, base, memory_fill, layer + 4, 0u, 1104u);
    Store32(scratch, extra);
    StoreFloat(scratch, Single(Real(playing + 32) + Single(Real(playing + 156) + Real(scratch))));
    ctx.f1.f64 = strength;
    Store32(settings + 12, Call(ctx, base, sound_get_gain, sound, Load32(scratch)));
    const uint32_t effect = Load16(trackDefinition + 100);
    Store32(layer + 4, effect);
    if (effect != 0)
        Store32(layer, Load32(layer) | 1);
    Store32(settings + 92, (Load32(loopDefinition) & kHasState) != 0 ? Load32(loop + 96) : kNone);

    // Its pitch, between the lowest and the highest that this recording is good for
    const uint32_t limits = Load32(Load32(kSoundTags) + 52) + uint32_t(Short(range + 2)) * 14;
    const double least = Whole16(limits + 10), most = Whole16(limits + 12), atLeast = pitch > least ? pitch : least;
    const double fitting = Single((atLeast < most ? atLeast : most) - Whole16(limits));
    StoreFloat(settings + 8, fitting);
    constexpr uint32_t kChangesWithSpeed = 2;
    if ((Load16(playing + 6) & kChangesWithSpeed) != 0)
    {
        const uint32_t soundClass = Call(ctx, base, sound_class_get, uint32_t(int32_t(int8_t(Load8(sound + 2)))));
        const uint32_t listener = uint32_t(int32_t(int8_t(Load8(playing + 169))));
        double change;
        if (const uint32_t which = Load32(loop + 96); which == kNone)
        {
            Call(ctx, base, sound_doppler_pitch, listener, playing + 36);
            change = ctx.f1.f64;
        }
        else
        {
            const uint32_t now = State(which);
            change = Load32(now + 4) != kNone ? Real(now + (listener + 3) * 4) : Real(kZero);
        }
        StoreFloat(settings + 8, Single(Single(Real(soundClass + 128) * Real(how + 20)) * change + fitting));
    }
    Call(ctx, base, sound_channel_settings_get, channelNumber, playing, how, settings);
    if ((Load8(loop + 16) & 1) != 0)
        Store8(settings + 1184, 1);

    const auto Set = [&](uint32_t bit) { Store16(playing + 4, Load16(playing + 4) | bit); };
    // The recording that it plays now {.., +8 first piece, +12 how many pieces, +14 how loud}
    const auto Recording = [&](uint32_t from) {
        const int32_t first = int32_t(Load32(from + 8) << 12) >> 12;
        return Load32(Load32(kSoundTags) + 76) + uint32_t(first + int8_t(Load8(playing + 165))) * 16;
    };
    const auto AddLoudness = [&](uint32_t recording) {
        StoreFloat(settings + 12, Single(Single(double(int8_t(Load8(recording + 14)))) + Real(settings + 12)));
    };
    const auto End = [&] {
        Set(kIsOver);
        Call(ctx, base, entry_flag_3_set, channelNumber);
    };
    const auto Finish = [&] {
        if (isMain)
        {
            Store32(part + 8, Load32(track + 8));
            Store32(part + 12, Load32(track + 4));
        }
        return ctx.r3.u32;
    };

    if ((Load16(playing + 4) & kHasBegun) == 0)
    {
        // Begins
        const uint32_t recording = Recording(range);
        AddLoudness(recording);
        Call(ctx, base, sound_channel_apply, channelNumber, settings);
        Call(ctx, base, sound_voice_queue_permutation, channelNumber, recording, uint32_t(Load16(playing + 166)));
        if ((Load32(loopDefinition) & kHasState) != 0)
        {
            uint32_t count = kNone;
            if (Load32(state + 4) != kNone)
            {
                const uint32_t bits = Load8(state + 3);
                count = bits >> 2;
                Store8(state + 3, ((count - 1) << 2 | (bits & 3)) & 0xFE);
            }
            Store8(part + 6, count);
        }
        Set(kHasBegun);
        return Finish();
    }

    // What the hardware's voice does: it can take one more piece unless it is full
    const uint32_t bits = Load16(playing + 4);
    const int32_t phase = int8_t(Load8(playing + 2));
    if ((bits & kIsOver) == 0 && (phase < 1 || phase > 3))
        End();
    else if ((bits & kIsOver) == 0)
    {
        const int32_t voice = Short(Load32(kSoundChannels) + uint32_t(int32_t(Short(playing + 176))) * kChannelSize + 12);
        const int32_t voiceState = int16_t(Load16(kSoundPlaces + uint32_t(voice) * 32)) >> 12;
        // Looks for the next piece. Says whether the sound itself is over
        const auto ChooseNext = [&] {
            const uint32_t definitionBits = Load32(loopDefinition);
            uint32_t seed = kSeedForEffects;
            if ((definitionBits & (kHasState | kHasOwnSeed)) != 0)
                seed = isMain ? track + 8 : part + 8;
            const uint32_t pitchRange = Load8(playing + 164), piece = Load16(playing + 166), recording = Recording(PitchRange());
            const uint32_t version = uint32_t(int32_t(int8_t(Load8(playing + 165))));
            int32_t next = NextPiece(recording, piece);
            const bool isLast = next == -1;
            // The track wants to go on with another part: perhaps it must wait for the end of this one
            constexpr uint32_t kWaitsForEnd = 41;
            const uint32_t now = uint32_t(int32_t(int8_t(Load8(track + 12)))), wanted = uint32_t(int32_t(int8_t(Load8(track + 13))));
            const bool mustEnd = (ShiftBit(now) & kWaitsForEnd) != 0 &&
                                 (Load32(kFollowing - 28 + now * 4) == wanted || Load32(kFollowing - 56 + now * 4) == wanted);
            const auto CanChange = [&] {
                if ((Load8(part + 5) & 1) != 0 || !isMain || now == wanted)
                    return false;
                if (isLast)
                    return true;
                constexpr uint32_t kMayChangeHere = 0x10000000;
                const uint32_t entry = Load32(Load32(kSoundTags) + 152) + (Load32(recording + 8) + uint32_t(int32_t(int16_t(piece)))) * 20;
                return !mustEnd && (Load32(entry + 4) & kMayChangeHere) != 0;
            };
            if (CanChange())
            {
                const auto PartSound = [&](uint32_t which) { return Load32(trackDefinition + Load32(kFollowing + which * 4) + 12); };
                const uint32_t to = PartSound(wanted);
                if (to == kNone || !True(Call(ctx, base, sound_codecs_match, PartSound(now), to)))
                {
                    End();
                    return false;
                }
                if (True(Call(ctx, base, sound_play_next_part, loop, track, Load32(channel), seed)))
                    return true;
                Set(kNeedsPiece);
                range = PitchRange();
                return false;
            }
            uint32_t chosen = version;
            if (isLast && (definitionBits & kEndsAfterThis) != 0)
            {
                Store8(playing + 2, 4);
                if (isMain)
                    Store8(loop + 92, Load8(loop + 92) | 8);
                chosen = kNone;
            }
            else if (isLast)
            {
                // Another version of the same part, at random
                const uint32_t used = frame.Address(4), rangeNumber = uint32_t(int32_t(int8_t(pitchRange)));
                const uint32_t partNumber = uint32_t(int32_t(int8_t(Load8(part + 4))));
                Store32(used, isMain ? Call(ctx, base, sound_record_value_get, sound, loopDefinition, loop, partNumber, rangeNumber, 0u)
                    : Load32(part + 12));
                // Read which version plays now again, after the call above
                const uint32_t versionNow = uint32_t(int32_t(int8_t(Load8(playing + 165))));
                chosen = Call(ctx, base, sound_permutation_pick_random, sound, uint32_t(int32_t(int8_t(Load8(playing + 164)))), versionNow,
                    used, seed, 0u, 0u);
                if (isMain)
                    Call(ctx, base, sound_permutation_played, sound, loopDefinition, loop, uint32_t(int32_t(int8_t(Load8(part + 4)))),
                         uint32_t(int32_t(int8_t(Load8(playing + 164)))), chosen, Load32(used));
                else
                    Store32(part + 12, Load32(used));
                next = 0;
            }
            if (int16_t(chosen) == -1)
                End();
            else
            {
                Call(ctx, base, sound_channel_start, Load32(channel), Load32(playing + 12), uint32_t(int32_t(int8_t(Load8(playing + 164)))),
                    chosen, uint32_t(next));
                Set(kNeedsPiece);
            }
            return false;
        };
        if ((bits & kNeedsPiece) == 0 && !(voiceState == kStateIsFull && Load8(track + 12) == Load8(track + 13)) && ChooseNext())
            return ctx.r3.u32;

        // Gives the voice its next piece as soon as that is loaded
        if ((Load16(playing + 4) & kNeedsPiece) != 0)
        {
            const uint32_t recording = Recording(range);
            if (True(Call(ctx, base, sound_channel_is_audible, Load32(channel), 0u)) && voiceState != kStateIsFull)
            {
                Call(ctx, base, sound_voice_queue_permutation, channelNumber, recording, uint32_t(Load16(playing + 166)));
                Store16(playing + 4, Load16(playing + 4) & ~uint32_t(kNeedsPiece));
                if (isMain && Load8(track + 12) == Load8(track + 13) && NextPiece(recording, Load16(playing + 166)) == -1)
                {
                    if (const uint32_t now = Load8(playing + 2); now == 1 || now == 3)
                        Store8(playing + 2, now + 1);
                }
            }
        }
    }
    const int32_t voice = Short(channel + 12);
    AddLoudness(Recording(range));
    Call(ctx, base, sound_layer_set, kSoundKinds, uint32_t(voice), settings, frame.Address(168));
    return Finish();
})

// Goes on with the background sounds that a player hears: those of the room and of the next ones, and one that a script or a place adds.
// New ones begin, and those that aren't heard any more fade out.
//   In:  r3 the room {BSP (s8), number (u8)}; r4 which user, or NONE; r5 {.., +40 the place}; f1 how much time has gone by; r7 another
//        sound {.., +28 tag, +32 loudness, +36 what is added to the others}, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820FD418, background_sounds_update, {
    constexpr uint32_t kSoundSize = 28;
    constexpr uint32_t kRoomSoundSize = 84, kDoorSize = 40, kReach = 0x82032900, kPerDecibel = 0x820009BC, kTwo = 0x820242D8;
    // Bits of a sound that goes on; names unconfirmed
    enum : uint32_t { kEnds = 2, kIsSpecial = 16, kIsQuiet = 256, kIsHeard = 1024, kIsAdded = 4096 };
    constexpr uint32_t kMostRooms = 2;
    const uint32_t where = ctx.r3.u32, user = ctx.r4.u32, listener = ctx.r5.u32, place = listener + 40, added = ctx.r7.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1504);
    const double zero = Real(kZero), one = Real(kOne), two = Real(kTwo), tiny = Real(kTinyNumber);
    // The part of the level in which the listener is; it has the list of rooms
    const uint32_t room = Load8(where + 1), scenarioAtFirst = Load32(kScenario);
    const uint32_t structure = TagData(Load32(Load32(scenarioAtFirst + 24) + uint32_t(int32_t(int8_t(Load8(where)))) * 108 + 12));
    const auto Sound = [&](uint32_t handle) { return TlsElement(ctx, tls::kLoopingSounds, handle, kSoundSize); };

    // The player's body, or the vehicle in which they sit
    uint32_t body = kNone;
    for (uint32_t i = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 50) * 4); i != kNone; i = Load32(Data(ctx,
        i) + 16))
        body = i;
    const uint32_t countAt = frame.Address(16), sounds = frame.Address(528), loudnesses = frame.Address(256), doors = frame.Address(784),
                   rooms = frame.Address(1040);
    Store32(countAt, 0);
    Store32(frame.Address(12), countAt);  // the ninth and the tenth value go on the stack
    Store32(frame.Address(4), rooms);
    ctx.f1.f64 = Real(kReach);
    Call(ctx, base, structure_get_background_sounds, Load32(kScenarioTagNumber), where, listener, body, countAt, sounds, loudnesses, doors);

    // The first two that are different
    struct RoomSound
    {
        double distance, near, middle, far;
        int16_t number;
        uint8_t bsp, room;
        uint32_t tag, loudness;
    } heard[kMostRooms] = {};
    uint32_t heardCount = 0;
    const uint32_t count = Load32(countAt), scenario = Load32(kScenario);
    const auto RoomSoundTag = [&](uint32_t number) {
        const uint32_t entry = number == kNone ? 0 : Load32(structure + 268) + number * kRoomSoundSize;
        return entry == 0 ? kNone : Load32(entry + 40);
    };
    // {.., +60 how far it is heard, +64 bits, +68 three numbers for how loud, .., +80 seconds}
    const auto RoomSettings = [&](uint32_t number) { return Load32(scenario + 1228) + number * kRoomSoundSize; };
    const auto DoorDistance = [&](uint32_t i) {
        Call(ctx, base, disc_distance, structure, Load32(structure + 112) + Load32(doors + i * 4) * kDoorSize, place);
        return ctx.f1.f64;
    };
    enum : uint32_t { kHasLoudness = 1, kMiddleFromOther = 2, kFarFromOther = 4, kIsOff = 8 };  // bits of a room's settings
    for (uint32_t i = 0; int32_t(i) < int32_t(count) && heardCount != kMostRooms; ++i)
    {
        const uint32_t number = Load32(sounds + i * 4), tag = RoomSoundTag(number);
        if (tag == kNone || (heardCount != 0 && heard[0].tag == tag))
            continue;
        // How loud the room sounds near its door, in the middle, and far away: three numbers from its settings, or 1
        RoomSound& entry_ = heard[heardCount++];
        const uint32_t settings = RoomSettings(number), bits = Load32(settings + 64);
        entry_.tag = tag;
        entry_.number = int16_t(number);
        entry_.loudness = Load32(loudnesses + i * 4);
        entry_.bsp = Load8(where);
        entry_.room = uint8_t(Load32(rooms + i * 4));
        const bool hasLoudness = (bits & kHasLoudness) != 0;
        entry_.near = hasLoudness ? Real(settings + 68) : one;
        entry_.middle = hasLoudness ? Real(settings + 72) : one;
        entry_.far = hasLoudness ? Real(settings + 76) : one;
        if ((bits & kIsOff) != 0)
        {
            entry_.near = Single(entry_.near * zero);
            entry_.middle = Single(entry_.middle * zero);
            entry_.far = Single(entry_.far * zero);
        }
        entry_.distance = Load32(doors + i * 4) != kNone ? DoorDistance(i) : zero;
    }
    // Is the listener in the room of the first one, or only near it?
    const bool isInRoom = Load32(rooms) == room;  // the first one is that of the room itself
    if (int32_t(count) > 1 && heardCount != 0 && isInRoom)
        for (uint32_t i = 1; int32_t(i) < int32_t(count); ++i)
        {
            // The nearest room that sounds different decides how it changes near the door
            const uint32_t number = Load32(sounds + i * 4);
            if (number == kNone || RoomSoundTag(number) == heard[0].tag)
                continue;
            const uint32_t own = RoomSettings(uint32_t(int32_t(heard[0].number)));
            heard[0].distance = DoorDistance(i);
            const uint32_t bits = Load32(own + 64), other = RoomSettings(number);
            const auto OfOther = [&] { return (Load32(other + 64) & kHasLoudness) != 0 ? Real(other + 68) : one; };
            if ((bits & kFarFromOther) != 0)
                heard[0].far = OfOther();
            if ((bits & kMiddleFromOther) != 0)
                heard[0].middle = OfOther();
            break;
        }

    // What shall be heard now
    struct Wanted
    {
        uint32_t tag;
        double strength, step, loudness;
        uint32_t place;
        uint8_t bsp, room;
        uint32_t number;
        bool isClear, isSpecial;
    } wanted[kMostRooms + 1] = {};
    uint32_t wantedCount = 0;
    const uint32_t scratch = frame.Address(16);
    const auto FromBits = [&](uint32_t value) {
        Store32(scratch, value);
        return Real(scratch);
    };
    const auto StepOf = [&](uint32_t settings) {
        const double seconds = Real(settings + 80);
        return Single(time / (std::fabs(seconds) < tiny ? two : seconds));
    };
    for (uint32_t i = 0; i < heardCount; ++i)
    {
        const RoomSound& from = heard[i];
        const uint32_t settings = RoomSettings(uint32_t(int32_t(from.number)));
        const double reach = Real(settings + 60);
        double t;
        if (std::fabs(reach) < tiny)
            t = from.distance < zero ? zero : one;
        else
        {
            t = Single(from.distance / reach);
            t = t > zero ? (t < one ? t : one) : zero;
        }
        const double end = isInRoom ? from.near : from.far;
        Wanted& to = wanted[wantedCount++];
        to.strength = Single(Single(end - from.middle) * SmoothStep(t, zero, one) + from.middle);
        to.tag = from.tag;
        to.loudness = FromBits(from.loudness);
        to.isClear = i == 0 && (!True(Call(ctx, base, level_drawing_get_flag)) || Load8(TlsSlot(ctx, tls::kGameSound) + 336) != 0);
        to.number = uint32_t(int32_t(from.number));
        to.bsp = from.bsp;
        to.room = from.room;
        to.place = i;
        to.step = StepOf(settings);
        to.isSpecial = false;
    }
    const uint32_t ownNumber = isInRoom && heardCount != 0 ? uint32_t(int32_t(heard[0].number)) : kNone;
    // The other sound comes on top, and can make those of the rooms quieter
    if (added != 0)
    {
        // Does it play already? If not, begin it. Then bring it a step nearer to the wanted loudness
        for (uint32_t i = 0; i < wantedCount; ++i)
            wanted[i].loudness = Single(Real(added + 36) + wanted[i].loudness);
        if (const uint32_t tag = Load32(added + 28); tag != kNone)
            wanted[wantedCount++] = {tag, one, one, Real(added + 32), 2, 0xFF, 0xFF, kNone, true, false};
    }

    // The background sounds that go on already
    const uint32_t iterator = frame.Address(36), known = frame.Address(256);
    const auto Begin = [&] {
        Store32(iterator + 8, kNone);
        Store32(iterator + 4, kNone);
        Store32(iterator, TlsSlot(ctx, tls::kLoopingSounds));
        return Call(ctx, base, data_iterator_next, iterator);
    };
    const auto IsBackground = [&](uint32_t sound) {
        return (Load8(sound + 3) == 0 && Load8(sound + 26) != 255) || (Load16(sound + 4) & kIsAdded) != 0;
    };
    uint32_t knownCount = 0;
    for (uint32_t sound = Begin(); sound != 0; sound = Call(ctx, base, data_iterator_next, iterator))
    {
        if (!IsBackground(sound))
            continue;
        Store32(known + 4 + knownCount++ * 4, Load32(iterator + 4));
        Store16(sound + 4, Load16(sound + 4) & ~uint32_t(kIsHeard));
    }
    const auto Gain = [&](double decibels) {
        ctx.f1.f64 = Single(decibels * Real(kPerDecibel));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    };
    const auto SetLoudness = [&](uint32_t sound, double gain) {
        ctx.f1.f64 = gain;
        Store32(sound + 20, Call(ctx, base, gain_to_decibels));
    };
    for (uint32_t i = 0; i < wantedCount; ++i)
    {
        const Wanted& to = wanted[i];
        uint32_t handle = kNone;
        for (uint32_t j = 0; j < knownCount && handle == kNone; ++j)
            if (const uint32_t entry_ = Load32(known + 4 + j * 4); entry_ != kNone && Load32(Sound(entry_) + 12) == to.tag)
                handle = entry_;
        if (handle == kNone)
        {
            if (to.tag != kNone)
                handle = NewSound(ctx, base, to.tag, to.strength);
            if (handle == kNone)
                continue;
            Store32(Sound(handle) + 20, kMinusSixtyFour);  // begins with silence
        }
        const uint32_t sound = Sound(handle);
        const double before = Gain(Real(sound + 20)), after = Gain(to.loudness);
        SetLoudness(sound, StepTo(before, after, to.step));
        const auto Mark = [&](uint32_t bit, bool isSet) { Store16(sound + 4, isSet ? Load16(sound + 4) | bit : Load16(sound + 4) & ~bit); };
        Mark(kIsHeard, true);
        Mark(kIsQuiet, !to.isClear);
        Mark(kIsSpecial, to.isSpecial);
        if (to.place == 2)
            Mark(kIsAdded, true);
        Store8(sound + 24, to.bsp);
        Store8(sound + 25, to.room);
        StoreFloat(sound + 8, StepTo(Real(sound + 8), to.strength, to.step));
        Store8(sound + 26, to.number);
    }

    // Those that are not heard any more fade out
    for (uint32_t sound = Begin(); sound != 0; sound = Call(ctx, base, data_iterator_next, iterator))
    {
        const uint32_t bits = Load16(sound + 4);
        if (!IsBackground(sound) || (bits & kIsHeard) != 0)
            continue;
        const uint32_t number = Load8(sound + 3) != 0 ? kNone : uint32_t(int32_t(int8_t(Load8(sound + 26))));
        const double step = (bits & kIsAdded) != 0 ? one : StepOf(Load32(Load32(kScenario) + 1228) + number * kRoomSoundSize);
        const auto Fade = [&](double from) {
            const double least = -step, atLeast = -from > least ? -from : least;
            return Single(from + (atLeast < step ? atLeast : step));
        };
        const double gain = Fade(Gain(Real(sound + 20)));
        StoreFloat(sound + 8, Fade(Real(sound + 8)));
        // Quite silent: it ends
        if (std::fabs(gain) < tiny)
        {
            const uint32_t now = Sound(Load32(iterator + 4));
            Store16(now + 4, Load16(now + 4) | kEnds);
        }
        else
            SetLoudness(sound, gain);
    }

    // And one more sound that belongs to the room, one for each user
    const uint32_t entry = ownNumber == kNone ? 0 : Load32(structure + 268) + ownNumber * kRoomSoundSize;
    const uint32_t tag = entry == 0 ? kNone : Load32(entry + 56), mine = TlsSlot(ctx, tls::kGameSound) + user * 12;
    if (const uint32_t handle = Load32(mine); handle != kNone)
    {
        const uint32_t sound = Sound(handle);
        if (Load32(sound + 12) == tag)
            return ctx.r3.u32;
        Store16(sound + 4, Load16(sound + 4) | kEnds);
        Store32(mine, kNone);
    }
    if (tag != kNone)
        Store32(mine, NewSound(ctx, base, tag, one));
    return ctx.r3.u32;
})
