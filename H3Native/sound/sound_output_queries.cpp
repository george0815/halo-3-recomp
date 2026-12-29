// Answers questions about sounds: with which settings to play one, through which walls it is heard, and which old sound has
// to make room for a new one.
//
// For how sounds go through a level: it is divided into rooms (one or more clusters). For each pair of rooms the level's
// file says whether there is a door between them, and how long the way is that a sound has to go.
//
// These functions read the definitions ("tags") straight from the game's memory, as the original does.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820F8688, sound_get_playback);
H3_GAME_FUNCTION(821FC7D0, sound_flag_5_applies_to_object);
H3_GAME_FUNCTION(822008F0, player_controller_claim);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::LoadS8;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
}

// Gives with what volume and pitch to play a sound, from its definition and from who asked for it.
//   In:  r4 sound; r5 request {+1 flags: 1 from the definition, 2 begin silent, 4 another kind of fading, +28 and +32 numbers}; r6 where to
//          put it {flags, volume, pitch, two more}
//   Out: r3 = 1 when there is something to change, else 0
// (name unconfirmed)
H3_REPLACE_INT(821FFEE8, sound_get_playback_parameters, {
    const uint32_t sound = ctx.r4.u32, request = ctx.r5.u32, out = ctx.r6.u32;
    constexpr uint32_t kFromDefinition = 1, kBeginsSilent = 2, kFadesOtherwise = 4, kClassBytes = 68;
    const auto Asks = [&](uint32_t flag) { return (Load8(request + 1) & flag) != 0; };
    if (Asks(kFromDefinition))
    {
        // The sound names a set of values {which are given, .., +8 volume, +12 pitch}
        const uint32_t values = Load32(Load32(kSoundTags) + 16) + SignedShort(TagData(sound) + 12) * kClassBytes + 52;
        if ((Load32(values) & 1) != 0)
            Store32(out, Load32(out) | 2);
        if ((Load32(values) & 2) != 0)
            Store32(out + 4, Load32(values + 8));
        if ((Load32(values) & 4) != 0)
        {
            Store32(out, Load32(out) | 1);
            Store32(out + 8, Load32(values + 12));
        }
    }
    // The request can have it begin silent (-64 decibels) and become louder
    if (Asks(kBeginsSilent))
    {
        Store32(out, 1);
        Store32(out + 8, 0);
        StoreFloat(out + 4, -64.0);
        Store32(out + 12, Load32(request + 28));
        Store32(out + 16, Load32(request + 32));
        // Another kind of fading is one more flag
        if (Asks(kFadesOtherwise))
            Store32(out, 0x40 | 1);
    }
    return Load8(request + 1) != 0;
})

// Gives how a sound is spread over several loudspeakers or directions, if its definition says something about that.
//   In:  r3 sound; r4 another sound, or NONE; r5 where to put it
//   Out: r3 = 1, or 0 when there is nothing
// (name unconfirmed)
H3_REPLACE_INT(821FAAD0, sound_get_reference_block, {
    const uint32_t sound = ctx.r3.u32, other = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kKinds = kLevelFile + 12304, kSoundKind = 0x736E6421, kKindBytes = 16, kEntryBytes = 72;  // 'snd!'
    GuestFrame frame(ctx, base, 16);
    const uint32_t playback = Call(ctx, base, sound_get_playback, sound, other);
    // The sound's own settings. Is it really a sound? Each tag has a kind, a word of four letters
    uint32_t own = 0;
    if (sound != kNone)
    {
        const uint32_t kind = SignedShort(Load32(kTagAddresses) + Signed16(sound) * 8);
        if (Load32(Load32(Load32(kKinds) + 4) + kind * kKindBytes) == kSoundKind)
        {
            const uint32_t which = Signed8(Load8(TagData(sound) + 17));
            if (which != kNone)
                own = Load32(Load32(kSoundTags) + 88) + which * kEntryBytes;
        }
    }
    // Those that are used now come first; else its own ones, when no other sound is named
    if ((playback == 0 || Load32(playback + 60) == 0) && (other != kNone || own == 0 || Load32(own + 60) == 0))
        return 0;
    // From here on the original only looks at the first ones, even when it chose the sound's own. That is probably a mistake; we do the same
    if (int32_t(Load32(playback + 60)) <= 0)
        return 0;
    const uint32_t first = Load32(playback + 64);
    if (first == 0)
        return 0;
    // Is there anything in it?
    const bool hasSome = int32_t(Load32(first + 16)) > 0;
    Store32(out, first);
    return hasSome;
})

// Finds which of the four players hears a sound from close by.
//   In:  r3 who makes it, or NONE; r4 sound; r5 where to put which player, or NONE
//   Out: r3 = 1 when nobody does or they can't, else 0
// (name unconfirmed)
H3_REPLACE_INT(821FCBD8, sound_source_find_output_user, {
    const uint32_t source = ctx.r3.u32, sound = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kIsForEverybody = 2, kPlayerBytes = 80;
    GuestFrame frame(ctx, base, 32);
    const uint32_t isOpen = frame.Address(0), player = frame.Address(4);
    Store32(player, kNone);
    bool isFar = true;
    if (source != kNone)
    {
        // It asks all players, and each may say "that's me". Some sounds are always for everybody
        Store8(isOpen, 1);
        if ((Load16(TagData(sound)) & kIsForEverybody) == 0)
            Call(ctx, base, player_controller_claim, source, isOpen, player);
        // It isn't open any more: look at the entry of the player who said it, if it was one
        if (Load8(isOpen) != 1)
            isFar = Load32(player) != kNone && Load8(Load32(kSoundSystem) + Load32(player) * kPlayerBytes + 182) == 0;
    }
    Store32(out, Load32(player));
    return isFar;
})

// Prepares a table with which one can quickly look up which room a cluster belongs to.
//   In:  r3 where to put it {what is known about the rooms, then for each part of the level {a word, where the rooms of its clusters are}}; r4
//          is not used; r5 zone set: which parts are loaded
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820FB3F8, game_audibility_lookup_new, {
    const uint32_t table = ctx.r3.u32, unused = ctx.r4.u32, zoneSet = ctx.r5.u32;
    constexpr uint32_t kParts = 16, kZoneSetBytes = 36, kAudibilityBytes = 100, kPartBytes = 8;
    // The original leaves this on the stack; so do we
    Store32(ctx.r1.u32 + 28, unused);
    const uint32_t scenario = TagData(Load32(kScenarioTagNumber));
    // Empty everything first
    FillWords(table, 0, 1 + kParts * 2);
    if (zoneSet == kNone)
        return table;
    // Does this zone set have such data?
    const uint32_t which = Load32(Load32(scenario + 88) + zoneSet * kZoneSetBytes + 32);
    if (which == kNone)
        return table;
    const uint32_t audibility = Load32(scenario + 76) + which * kAudibilityBytes;
    Store32(table, audibility);
    // The rooms of all clusters are in one long list. Note for each part of the level where it begins there
    for (int32_t i = 0; i < int32_t(Load32(scenario + 20)); i++)
    {
        const uint32_t part = Load32(audibility + 80) + uint32_t(i) * kPartBytes, begin = Load32(part), word = Load32(part + 4);
        const uint32_t rooms = Load32(audibility + 92) + begin * 2;
        Store32(table + 4 + uint32_t(i) * kPartBytes, word);
        Store32(table + 8 + uint32_t(i) * kPartBytes, rooms);
    }
    return table;
})

namespace
{
    // The room that a cluster belongs to, from the table that game_audibility_lookup_new makes. The upper byte of a cluster's number is the
    // part of the level, the lower one the cluster in it
    int32_t RoomOf(uint32_t table, uint32_t cluster)
    {
        return Short(Load32(table + (Signed8(cluster >> 8) + 1) * 8) + (cluster & 0xFF) * 2);
    }

    // The place of two rooms in a table for all pairs. "From 2 to 5" is the same as "from 5 to 2", so each pair is there once; the table is a
    // triangle, row after row, and each row is one shorter than the one before
    int32_t PlaceOfPair(uint32_t rooms, int32_t one, int32_t other)
    {
        const uint32_t low = uint32_t(std::min(one, other)), high = uint32_t(std::max(one, other));
        return int32_t((rooms - 1) * low - uint32_t(int32_t((low + 1) * low) / 2) + high - 1);
    }
}

// Whether there is a door between the rooms of two clusters.
//   In:  r3 table from game_audibility_lookup_new; r4 and r5 clusters
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820FB4D0, game_audibility_rooms_door_bit, {
    const uint32_t table = ctx.r3.u32, cluster = ctx.r4.u32, otherCluster = ctx.r5.u32;
    // The original leaves the numbers on the stack; so do we
    Store16(ctx.r1.u32 + 30, cluster);
    Store16(ctx.r1.u32 + 38, otherCluster);
    const uint32_t audibility = Load32(table);
    if (audibility == 0)
        return 0;
    const int32_t room = RoomOf(table, cluster), otherRoom = RoomOf(table, otherCluster);
    if (room == otherRoom)
        return 0;
    // One bit for each pair, 32 in each word
    const int32_t pair = PlaceOfPair(Load32(audibility + 4), room, otherRoom);
    return (Load32(Load32(audibility + 44) + uint32_t(pair >> 5) * 4) & 1u << (pair & 31)) != 0;
})

// Gives how long the way of a sound is from one cluster's room to another's.
//   In:  r3 table from game_audibility_lookup_new; r4 and r5 clusters
//   Out: f1 = distance; 0 in the same room, 256 when there is no way
// (name unconfirmed)
H3_REPLACE_FLOAT(820FB5B0, game_audibility_get_room_distance, {
    const uint32_t table = ctx.r3.u32, cluster = ctx.r4.u32, otherCluster = ctx.r5.u32;
    constexpr uint32_t kFar = 0x820332B0, kPerStep = 0x820020D0;  // 256.0, 1 / 253
    constexpr uint32_t kNextToEachOther = 0, kNoWay = 255;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t audibility = Load32(table);
    if (audibility == 0)
        return float(Real(kZero));
    const int32_t room = RoomOf(table, cluster), otherRoom = RoomOf(table, otherCluster);
    if (room == otherRoom)
        return float(Real(kZero));
    // One byte for each pair
    const uint32_t steps = Load8(Load32(audibility + 56) + uint32_t(PlaceOfPair(Load32(audibility + 4), room, otherRoom)));
    if (steps == kNextToEachOther)
        return float(Real(kZero));
    if (steps == kNoWay)
        return float(Real(kFar));
    // Else 1 to 254 lie between the shortest and the longest distance of the level
    const double shortest = Real(audibility + 8), span = Single(Real(audibility + 12) - shortest);
    return float(Single(double(steps - 1) * Real(kPerStep)) * span + shortest);
})

H3_GAME_FUNCTION(820F8E38, sound_get_distance);  // (r3 s8, r4 sound source) -> f1 distance
H3_GAME_FUNCTION(821A5498, sound_source_more_important);

namespace
{
    // How far a sound that is playing is from the one who listens
    double DistanceOf(PPCContext& ctx, uint8_t* base, uint32_t played)
    {
        Call(ctx, base, sound_get_distance, Signed8(Load8(played + 169)), played + 24);
        return ctx.f1.f64;
    }
}

// Finds on which channel to play a new sound: a free one, or that of the least important sound.
//   In:  r3 new sound; r4 where to put why: 0 free, 9 another one has to stop
//   Out: r3 = channel, or NONE when all others are more important
// (name unconfirmed)
H3_REPLACE_INT(821A5210, sound_find_channel_to_replace, {
    const uint32_t sound = ctx.r3.u32, why = ctx.r4.u32;
    constexpr uint32_t kSoundBytes = 192, kChannelBytes = 36, kAnotherStops = 9;
    GuestFrame frame(ctx, base, 128);
    const uint32_t sounds = Load32(kPlayedSounds), played = Element(sounds, sound, kSoundBytes);
    const uint32_t definition = TagData(Load32(played + 12));
    const double distance = DistanceOf(ctx, base, played);
    Store32(why, 0);
    const int32_t count = Short(Load32(kSoundSystem) + 656);
    if (count <= 0)
        return kNone;
    // There are kinds of channels: with or without echo, for example. The sound's class says which it needs
    const uint32_t needed = Load8(Load32(Load32(kSoundTags) + 4) + SignedShort(definition + 4) * 3 + 1), channels = Load32(kSoundChannels);
    uint32_t best = kNone, leastSound = kNone;
    double leastDistance = 0.0;
    for (int32_t i = 0; i < count; i++)
    {
        const uint32_t channel = channels + uint32_t(i) * kChannelBytes;
        if (Load8(channel + 8) != needed)
            continue;
        const uint32_t playing = Load32(channel);
        // A free one
        if (playing == kNone)
            return uint32_t(i);
        // Is the new one more important than this one?
        ctx.f1.f64 = distance;
        if (!True(Call(ctx, base, sound_source_more_important, sound, playing)))
            continue;
        // And is this one less important than the least important so far?
        ctx.f1.f64 = leastDistance;
        if (best != kNone && !True(Call(ctx, base, sound_source_more_important, leastSound, playing)))
            continue;
        Store32(why, kAnotherStops);
        best = uint32_t(i);
        leastSound = playing;
        leastDistance = DistanceOf(ctx, base, Element(sounds, playing, kSoundBytes));
    }
    return best;
})

// Fills in where a sound comes from.
//   In:  r3 sound; r4 object, or NONE; r5 kind of place, or NONE; r6 where; r7 how it moves; r8 where to put it {kind, +4 where, +16 how it
//          moves, +36 who carries it, or NONE}
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821FCA20, sound_source_initialize, {
    const uint32_t sound = ctx.r3.u32, objectId = ctx.r4.u32, kind = ctx.r5.u32, position = ctx.r6.u32, way = ctx.r7.u32, out = ctx.r8.u32;
    constexpr uint32_t kWeapons = 1u << 2;
    GuestFrame frame(ctx, base, 16);
    Copy(out + 4, position, 12);
    Copy(out + 16, way, 12);
    Store8(out, Signed16(kind) == kNone ? 0 : kind);
    Store32(out + 36, kNone);
    if (objectId == kNone)
        return sound;
    // A weapon's own sounds can count as those of the one who carries it
    const uint32_t isTheirs = Call(ctx, base, sound_flag_5_applies_to_object, sound, objectId);
    const uint32_t entry = ObjectEntry(ctx, objectId);
    if (!True(isTheirs) || (ShiftBit(Load8(entry + 3)) & kWeapons) == 0)
        return isTheirs;
    // Is it carried by somebody?
    const uint32_t weapon = Load32(entry + 12);
    if (Load8(weapon + 353) != 0)
        Store32(out + 36, Load32(weapon + 364));
    return isTheirs;
})

#endif
