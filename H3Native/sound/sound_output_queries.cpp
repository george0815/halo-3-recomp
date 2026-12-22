// Answers questions about sounds: with which settings to play one, through which walls it is heard, and which old sound has
// to make room for a new one.
//
// For how sounds go through a level: it is divided into rooms (one or more clusters). For each pair of rooms the level's
// file says whether there is a door between them, and how long the way is that a sound has to go.
//
// These functions read the definitions ("tags") straight from the game's memory, as the original does. They keep what they
// want to change in "stores", and it is written at the end.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_820F8688);  // sound_get_playback: sound reference lookup
PPC_EXTERN_FUNC(sub_822008F0);  // player_controller_claim
PPC_EXTERN_FUNC(sub_821FC7D0);  // sound_flag_5_applies_to_object

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    constexpr uint32_t kSoundGlobals = 0x827E3640;  // the file with what is known about all sounds; +4 which way its numbers are stored
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    void WatchOut(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= kLowestGuestAddress)
            stores.Watch(address, size);
    }
}

// Gives with what volume and pitch to play a sound, from its definition and from who asked for it.
//   In:  r4 sound; r5 request {+1 flags, +28 and +32 numbers}; r6 where to put it {flags, volume, pitch, two more}
//   Out: r3 = 1 when there is something to change, else 0
// (name unconfirmed)
H3_REPLACE_STORES(821FFEE8, sound_get_playback_parameters, {
    constexpr uint32_t kMinusSixtyFour = 0xC2800000;
    uint32_t datum = ctx.r4.u32, request = ctx.r5.u32, out = ctx.r6.u32;
    if (out + 20 > request && out < request + 36)
        return std::nullopt;  // the stores would change what it reads
    WatchOut(stores, run, out, 20);
    uint8_t flags = objects::Load8(request + 1);
    bool haveFirst = false;
    uint32_t first = 0;
    auto firstWord = [&] {
        if (!haveFirst)
            first = objects::Load32(out), haveFirst = true;
        return first;
    };
    // From the definition; bits say which ones it sets
    if (flags & 1)
    {
        // The class of the sound names its set of values
        uint32_t array = objects::Load32(objects::Load32(kSoundGlobals) + 16);
        int32_t index = objects::LoadS16(objects::RawTagAddress(datum) + 12);
        uint32_t parameters = array + uint32_t(index) * 68 + 52;
        if ((objects::Load32(parameters) & 7) != 0 && parameters != 0)
        {
            uint32_t bits = objects::Load32(parameters);
            // Bit 0: the first flag. Bit 1: the first value. Bit 2: the second value, with its flag
            if (bits & 1)
            {
                first = firstWord() | 2;
                stores.Store32(out, first);
            }
            if (bits & 2)
                stores.Store32(out + 4, objects::Load32(parameters + 8));
            if (bits & 4)
            {
                first = firstWord() | 1;
                stores.Store32(out, first);
                stores.Store32(out + 8, objects::Load32(parameters + 12));
            }
        }
    }
    // From the request: begin silent (-64 decibels) and become louder
    if (flags & 2)
    {
        stores.Store32(out, 1u);
        stores.Store32(out + 8, 0u);
        stores.Store32(out + 4, kMinusSixtyFour);
        stores.Store32(out + 12, objects::Load32(request + 28));
        stores.Store32(out + 16, objects::Load32(request + 32));
        // Another kind of fading: that is one more bit in the first word
        if (flags & 4)
            stores.Store32(out, 65u);
    }
    return flags != 0 ? 1u : 0u;
})

// Gives how a sound is spread over several loudspeakers or directions, if its definition says something about that.
//   In:  r3 sound; r4 another sound, or NONE; r5 where to put it
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(821FAAD0, sound_get_reference_block, {
    constexpr uint32_t kCacheGroups = 0x82945F50 + 12304;  // the loaded level's file: whether it is loaded, +4 where its definitions are, +40 how large that is
    constexpr uint32_t kTagInstances = 0x827CFF0C;  // the tag table: 8 bytes for each definition, +4 where it is
    constexpr uint32_t kSoundGroup = 0x736E6421;  // the kind 'snd!': a sound
    uint32_t sound = ctx.r3.u32, reference = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t found = h3::native::Call(ctx, base, sub_820F8688, sound, reference);
    uint32_t entry = 0;
    if (sound != objects::kNone)
    {
        // Is it really a sound? Each tag has a kind, a word of four letters
        uint32_t groups = objects::Load32(objects::Load32(kCacheGroups) + 4);
        int32_t slot = int16_t(uint16_t(sound));
        int32_t groupIndex = objects::LoadS16(objects::Load32(kTagInstances) + uint32_t(slot) * 8);
        if (objects::Load32(groups + uint32_t(groupIndex) * 16) == kSoundGroup)
        {
            int32_t index = objects::LoadS8(objects::RawTagAddress(sound) + 17);
            if (index != -1)
                entry = objects::Load32(objects::Load32(kSoundGlobals) + 88) + uint32_t(index) * 72;
        }
    }
    // The settings that are used now come first, then the sound's own ones
    if (found != 0 && objects::Load32(found + 60) != 0)
        entry = found;
    else if (reference != objects::kNone || entry == 0 || objects::Load32(entry + 60) == 0)
        return 0u;
    if (entry == 0 || int32_t(objects::Load32(found + 60)) <= 0)
        return 0u;
    // The first entry of its list
    uint32_t element = objects::Load32(found + 64);
    if (element == 0)
        return 0u;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, element);
    // Is there anything in it?
    return int32_t(objects::Load32(element + 16)) > 0 ? 1u : 0u;
})

// Finds which of the four players hears a sound from close by.
//   In:  r3 who makes it, or NONE; r4 sound; r5 where to put which player, or NONE
//   Out: r3 = 1 when nobody does or they can't, else 0
// (name unconfirmed)
H3_REPLACE_STORES(821FCBD8, sound_source_find_output_user, {
    constexpr uint32_t kUserTable = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time
    uint32_t source = ctx.r3.u32, datum = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t index = objects::kNone;
    uint32_t result = 1;
    if (source != objects::kNone)
    {
        int8_t searching = 1;
        // Some sounds are always for everybody
        if ((objects::Load16(objects::RawTagAddress(datum)) & 2) == 0)
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            // It goes over all players, and each may say "that's me"
            h3::GuestRef<uint8_t>(frame.Address(0)) = 1;  // the original's 80(r1) and 84(r1)
            h3::GuestRef<uint32_t>(frame.Address(4)) = objects::kNone;
            h3::native::Call(ctx, base, sub_822008F0, source, frame.Address(0), frame.Address(4));
            searching = int8_t(objects::Load8(frame.Address(0)));
            index = objects::Load32(frame.Address(4));
        }
        // Nobody has said it: 1. Else ask the entry of the player who did
        if (searching == 1)
            result = 1;
        else if (index == objects::kNone)
            result = 0;
        else
            result = objects::Load8(objects::Load32(kUserTable) + index * 80 + 182) == 0 ? 1 : 0;
    }
    WatchOut(stores, run, out, 4);
    stores.Store32(out, index);
    return result;
})

namespace
{
    constexpr uint32_t kScenarioDatum = 0x8274B794;  // number of the level's file in the tag table

    // A cluster reference's room in an audibility lookup (sub_820FB3F8's r3: +0 the 'Zone Set Audibility' element,
    // then per bsp a word pair whose second word is the bsp's s16 room index array): the s16 at (s8 bsp + 1) x 8,
    // indexed by the cluster.
    int32_t AudibilityRoom(uint32_t lookup, uint32_t reference)
    {
        // The upper byte of a cluster's number is the part of the level, the lower one the cluster in it
        int32_t bsp = int8_t(uint8_t(reference >> 8));
        uint32_t rooms = objects::Load32(lookup + uint32_t(bsp + 1) * 8);
        return objects::LoadS16(rooms + (reference & 0xFF) * 2);
    }

    // The pair index of two different rooms in the audibility element's triangular tables (rooms = +4): (rooms - 1) x
    // low - (low + 1) x low / 2 + high - 1, in the originals' 32-bit arithmetic.
    int32_t AudibilityPairIndex(uint32_t audibility, int32_t a, int32_t b)
    {
        // A table for each pair, but only once: "from 2 to 5" is the same as "from 5 to 2". So it is a triangle, row
        // after row
        int32_t low = a > b ? b : a, high = a > b ? a : b;
        int32_t triangle = int32_t(uint32_t(low + 1) * uint32_t(low)) / 2;
        uint32_t rooms = objects::Load32(audibility + 4) - 1;
        return int32_t(rooms * uint32_t(low) - uint32_t(triangle) + uint32_t(high) - 1);
    }
}

// Prepares a table with which one can quickly look up which room a cluster belongs to.
//   In:  r3 where to put it (4 bytes, then 8 for each part of the level); r5 zone set: which parts are loaded
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_STORES(820FB3F8, game_audibility_lookup_new, {
    uint32_t out = ctx.r3.u32;
    int32_t zoneSet = int32_t(ctx.r5.u32);
    // The original leaves its registers on the stack; so do we
    stores.Store32(ctx.r1.u32 + 28, ctx.r4.u32);  // The original leaves it on the stack; so do we
    uint32_t scenario = objects::RawTagAddress(objects::Load32(kScenarioDatum));
    uint32_t audibility = 0;
    bool found = false;
    int32_t bsps = 0;
    if (zoneSet != -1)
    {
        // Has this zone set such data?
        uint32_t index = objects::Load32(objects::Load32(scenario + 88) + uint32_t(zoneSet) * 36 + 32);
        if (index != 0xFFFFFFFF)
        {
            found = true;
            audibility = objects::Load32(scenario + 76) + index * 100;
            bsps = int32_t(objects::Load32(scenario + 20));
        }
    }
    if (bsps > 256)
        return std::nullopt;
    uint32_t size = 4 + uint32_t(bsps > 16 ? bsps : 16) * 8;
    if (out + size > scenario && out < scenario + 96)
        return std::nullopt;  // the stores would change what it reads
    WatchOut(stores, run, out, size);
    // Empty everything first: the caller can have up to 16 parts of a level
    stores.Store32(out, 0);
    for (uint32_t i = 0; i < 16; i++)
    {
        stores.Store32(out + 8 + i * 8, 0);
        stores.Store32(out + 4 + i * 8, 0);
    }
    if (!found)
        return out;
    stores.Store32(out, audibility);
    if (bsps <= 0)
        return out;
    // Where each part begins in the long list
    uint32_t bounds = objects::Load32(audibility + 80), indices = objects::Load32(audibility + 92);
    for (int32_t i = 0; i < bsps; i++)
    {
        uint32_t entry = bounds + uint32_t(i) * 8;
        stores.Store32(out + 4 + uint32_t(i) * 8, objects::Load32(entry + 4));
        // For each part: where do its rooms begin in the list?
        stores.Store32(out + 8 + uint32_t(i) * 8, objects::Load32(entry) * 2 + indices);
    }
    return out;
})

// Whether there is a door between the rooms of two clusters.
//   In:  r3 table from game_audibility_lookup_new; r4 and r5 clusters
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_STORES(820FB4D0, game_audibility_rooms_door_bit, {
    uint32_t lookup = ctx.r3.u32;
    // The original leaves the numbers on the stack; so do we
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    stores.Store16(ctx.r1.u32 + 38, uint16_t(ctx.r5.u32));
    uint32_t audibility = objects::Load32(lookup);
    if (audibility == 0)
        return 0u;
    int32_t a = AudibilityRoom(lookup, ctx.r4.u32 & 0xFFFF), b = AudibilityRoom(lookup, ctx.r5.u32 & 0xFFFF);
    if (a == b)
        return 0u;
    int32_t pair = AudibilityPairIndex(audibility, a, b);
    // One bit for each pair. >> 5 picks the word (32 bits in each), & 31 the bit
    uint32_t word = objects::Load32(objects::Load32(audibility + 44) + uint32_t(pair >> 5) * 4);
    return (word & (1u << (pair & 31))) != 0 ? 1u : 0u;
})

// Gives how long the way of a sound is from one cluster's room to another's.
//   In:  r3 table from game_audibility_lookup_new; r4 and r5 clusters
//   Out: f1 = distance; 0 in the same room, 256 when there is no way
// (name unconfirmed)
H3_REPLACE_FLOAT(820FB5B0, game_audibility_get_room_distance, {
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealFar = 0x820332B0;  // 256.0
    constexpr uint32_t kByteScale = 0x820020D0;  // 0.003952569
    uint32_t lookup = ctx.r3.u32;
    float zero = objects::LoadFloat(kRealZero);
    uint32_t audibility = objects::Load32(lookup);
    if (audibility == 0)
        return zero;
    int32_t a = AudibilityRoom(lookup, ctx.r4.u32 & 0xFFFF), b = AudibilityRoom(lookup, ctx.r5.u32 & 0xFFFF);
    if (a == b)
        return zero;
    int32_t pair = AudibilityPairIndex(audibility, a, b);
    // One byte for each pair: 0 next to each other, 255 no way
    uint8_t value = objects::Load8(objects::Load32(audibility + 56) + uint32_t(pair));
    if (value == 0)
        return zero;
    if (value == 255)
        return objects::LoadFloat(kRealFar);
    // Else 1 to 254 lie between a shortest and a longest distance
    double low = double(objects::LoadFloat(audibility + 8));
    double span = objects::Single(double(objects::LoadFloat(audibility + 12)) - low);
    double steps = objects::Single(double(float(double(int64_t(value - 1)))) * double(objects::LoadFloat(kByteScale)));
    return float(steps * span + low);
})

PPC_EXTERN_FUNC(sub_820F8E38);  // (r3 s8, r4 sound source) -> f1 distance
PPC_EXTERN_FUNC(sub_821A5498);  // sound_source_more_important

// Finds on which channel to play a new sound: a free one, or that of the least important sound.
//   In:  r3 new sound; r4 where to put why: 0 free, 9 another one has to stop
//   Out: r3 = channel, or -1 when all others are more important
// (name unconfirmed)
H3_REPLACE_STORES(821A5210, sound_find_channel_to_replace, {
    constexpr uint32_t kPlayingSounds = 0x827D1F0C;  // the looping sounds, 192 bytes each
    constexpr uint32_t kChannels = 0x827D1F08;  // the sound channels, 36 bytes each
    constexpr uint32_t kChannelCount = 0x827D1F10;  // the sound system: the listeners (80 bytes each) and its time
    constexpr uint32_t kPlayingSoundBytes = 192;
    uint32_t sound = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 4);
    uint32_t elements = objects::Load32(objects::Load32(kPlayingSounds) + 68);
    // How far is a sound from the one who listens?
    auto distance = [&](uint32_t index) {
        uint32_t element = elements + (index & 0xFFFF) * kPlayingSoundBytes;
        h3::native::Call(ctx, base, sub_820F8E38, uint32_t(int32_t(objects::LoadS8(element + 169))), element + 24);
        return ctx.f1.f64;
    };
    // The sound that wants to play, and how far away it is
    uint32_t element = elements + (sound & 0xFFFF) * kPlayingSoundBytes;
    uint32_t tag = objects::RawTagAddress(objects::Load32(element + 12));
    double ours = distance(sound);
    // Only this many channels are there; go over them
    int32_t count = objects::LoadS16(objects::Load32(kChannelCount) + 656);
    stores.Store32(out, 0);
    int32_t best = -1;
    uint32_t bestSound = objects::kNone;
    double bestDistance = 0;
    if (count <= 0)
        return uint32_t(best);
    // There are kinds of channels: with or without echo, for example. It has to be the right kind
    int32_t type = objects::LoadS8(objects::Load32(objects::Load32(kSoundGlobals) + 4) +
        uint32_t(int32_t(objects::LoadS16(tag + 4))) * 3 + 1);
    uint32_t channels = objects::Load32(kChannels);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t channel = channels + uint32_t(i) * 36;
        if (objects::LoadS8(channel + 8) != type)
            continue;
        uint32_t playing = objects::Load32(channel);
        // A free one
        if (playing == objects::kNone)
            return uint32_t(i);
        ctx.f1.f64 = ours;
        // Is the new one more important than this one?
        if ((h3::native::Call(ctx, base, sub_821A5498, sound, playing) & 0xFF) == 0)
            continue;
        // And is this one less important than the best so far?
        if (int16_t(uint16_t(uint32_t(best))) != -1)
        {
            ctx.f1.f64 = bestDistance;
            if ((h3::native::Call(ctx, base, sub_821A5498, bestSound, playing) & 0xFF) == 0)
                continue;
        }
        // It is the best one so far
        stores.Store32(out, 9);
        best = i;
        bestSound = playing;
        bestDistance = distance(playing);
    }
    return uint32_t(best);
})

// Fills in where a sound comes from.
//   In:  r3 sound; r4 object, or NONE; r5 kind of place, or -1; r6 where; r7 how it moves; r8 where to put it
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_STORES(821FCA20, sound_source_initialize, {
    uint32_t object = ctx.r4.u32, point = ctx.r6.u32, vector = ctx.r7.u32, out = ctx.r8.u32;
    if ((out < point + 12 && point < out + 40) || (out < vector + 12 && vector < out + 40))
        return std::nullopt;  // the stores would change what it copies
    WatchOut(stores, run, out, 40);
    // Where it is, and in which direction it goes
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 4 + i, objects::Load32(point + i));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 16 + i, objects::Load32(vector + i));
    // "None" counts as 0 here
    int16_t index = int16_t(ctx.r5.u32);
    stores.Store8(out, index == -1 ? 0 : uint8_t(index));
    stores.Store32(out + 36, objects::kNone);
    if (object == objects::kNone)
        return ctx.r3.u32;
    // A weapon's own sounds can count as those of the one who carries it
    uint32_t applies = h3::native::Call(ctx, base, sub_821FC7D0, ctx.r3.u32, object);
    if (uint8_t(applies) == 0)
        return applies;
    uint32_t header = objects::ObjectHeader(ctx, object);
    // 4 is the bit of type 2: weapons
    uint32_t type = objects::Load8(header + 3) & 63u;  // slw: 32-63 give 0
    if (type >= 32 || ((1u << type) & 4) == 0)
        return applies;
    uint32_t data = objects::Load32(header + 12);
    // Is it carried by somebody?
    if (objects::Load8(data + 353) != 0)
        stores.Store32(out + 36, objects::Load32(data + 364));
    return applies;
})

#endif
