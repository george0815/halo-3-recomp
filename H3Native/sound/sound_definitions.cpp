// Questions about sounds: how far can one be heard, how is it compressed, how long is it, how loud, which of two is more
// important?
//
// A sound's definition holds little itself. It has numbers that name entries in one large table for the whole map, the
// "sound gestalt": there are the compression, the pitch ranges (sets of recordings for a range of pitches), the
// "permutations" (different recordings of the same sound, so that it doesn't always sound the same) and how far it can be
// heard. The class of a sound ("weapon fire", "dialogue", "music"...) has more, in the game's globals.
//
// Most of these functions read the definitions (“tags”) from the copy that this project has unpacked into C++ structures,
// not from the game's own memory. When our copy can't answer, they let the original function handle it.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "game/game_state_layout.h"
#include "game_function.h"
#include "guest_call.h"
#include "memory.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "tags/tag_cache.h"
#include "types/variables_sound.h"

H3_GAME_FUNCTION(82127B38, structure_cluster_pair_audibility);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp: f1 -> f1 (math; dB to amplitude presumably), pure
H3_GAME_FUNCTION(820F9528, gain_to_decibels);
H3_GAME_FUNCTION(820F9810, sound_class_get_gain);  // r3 sound class -> r3 real bits, pure
H3_GAME_FUNCTION(821F6A88, sound_permutation_get_language_duration);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(8223E0F0, sound_permutation_reference_valid);

namespace
{
    using namespace h3::native::vars;
    namespace host = h3::native::tags::host;
    using h3::GuestRef;
    using h3::native::objects::Load32;
    constexpr uint32_t kNone = 0xFFFFFFFF;

    // The file with what is known about all sounds; +4 says in which bits the number of variants is kept
    constexpr uint32_t kSoundGestaltHighCounts = kSoundTags + 4;

    constexpr uint32_t kSoundGestaltGroup = host::sound_cache_file_gestalt_tag::kGroup;
    constexpr uint32_t kSoundGroup = host::sound_tag::kGroup;

    // The host copy of the sound gestalt the game points at, or nullptr if there is none or no 'ugh!' tag has its
    // address. The slot is looked up once per map load and gestalt address (per thread: no locking).
    const host::sound_cache_file_gestalt_tag* SoundGestalt()
    {
        uint32_t address = Load32(kSoundTags);
        uint32_t identity = h3::native::tags::LoadedTagsIdentity();
        if (!address || !identity)
            return nullptr;
        // Remember which tag it is, until another map is loaded: this function is called very often
        thread_local uint32_t cachedIdentity = 0, cachedAddress = 0, cachedSlot = kNone;
        if (identity != cachedIdentity || address != cachedAddress)
        {
            cachedSlot = kNone;
            uint32_t count = h3::native::tags::TagSlotCount();
            // Look for the tag of this kind at this address
            for (uint32_t slot = 0; slot < count; slot++)
                if (h3::native::tags::SlotGroupTag(slot) == kSoundGestaltGroup &&
                    h3::native::tags::TagSlotAddress(slot) == address)
                {
                    cachedSlot = slot;
                    break;
                }
            cachedIdentity = identity;
            cachedAddress = address;
        }
        if (cachedSlot == kNone)
            return nullptr;
        return h3::native::tags::TagBySlotOf<host::sound_cache_file_gestalt_tag>(cachedSlot);
    }

    // A pitch range's permutation count (from its encoded first permutation and counts), as the gestalt globals' byte
    // selects.
    int32_t PitchRangePermutationCount(int32_t encoded)
    {
        uint32_t bits = uint32_t(encoded);
        // 6 bits of the number say how many there are. Which 6 depends on the map's version
        return int32_t(uint8_t(GuestRef<uint8_t>(kSoundGestaltHighCounts)) != 0 ? (bits >> 26) & 0x3F : (bits >> 20) & 0x3F);
    }

    // The game globals' sound classes entry for a sound's class (the s8 at the sound tag data's +2; no range check in
    // the originals), or nullptr if the host copy can't say (no Sound Globals: the originals read through null then).
    const host::sound_class_block* SoundClassOfSound(uint32_t soundTagData)
    {
        const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
        if (!globals)
            return nullptr;
        const auto& soundGlobals = globals->globals.sound_globals;
        if (soundGlobals.storedCount == 0 || soundGlobals.count <= 0)
            return nullptr;
        uint32_t datum = soundGlobals[0].sound_classes.datum;
        if (datum == kNone)
            return nullptr;  // the original reads slot 0xFFFF
        const auto* classes = h3::native::tags::TagBySlotOf<host::sound_classes_tag>(datum & 0xFFFF);
        if (!classes)
            return nullptr;
        // The sound's third byte is the number of its class
        int32_t index = int8_t(uint8_t(GuestRef<uint8_t>(soundTagData + 2)));
        const auto& block = classes->sound_classes.sound_classes;
        if (index < 0 || index >= block.count)
            return nullptr;
        return &block[index];
    }

    // Sound class flag 5: deterministic.
    constexpr uint16_t kSoundClassDeterministic = 1u << 5;
}

// Gives which recording was played last from a pitch range, so that it isn't played twice in a row.
//   In:  r3 pitch range; r4 sound
//   Out: r3 = its number, or NONE for classes for which all consoles must choose the same
// (name unconfirmed)
H3_REPLACE_INT(821F6888, sound_pitch_range_get_permutation_byte, {
    const host::sound_class_block* soundClass = SoundClassOfSound(ctx.r4.u32);
    if (!soundClass)
        return std::nullopt;
    // All consoles have to choose the same
    if (soundClass->flags & kSoundClassDeterministic)
        return kNone;
    return uint32_t(int32_t(int8_t(uint8_t(GuestRef<uint8_t>(ctx.r3.u32 + 5)))));
})

// Gives where the marks "was played already" begin for the recordings of a pitch range.
//   In:  r3 pitch range; r4 sound
//   Out: r3 = its number, or NONE when it has none
// (name unconfirmed)
H3_REPLACE_INT(821F6900, sound_pitch_range_get_first_runtime_permutation_flag, {
    const host::sound_class_block* soundClass = SoundClassOfSound(ctx.r4.u32);
    if (!soundClass)
        return std::nullopt;
    // The opposite of the function above: NONE unless the class has flag 5
    if (!(soundClass->flags & kSoundClassDeterministic))
        return kNone;
    uint16_t index = GuestRef<uint16_t>(ctx.r3.u32 + 6);
    return index == 0xFFFF ? kNone : uint32_t(index);
})

// Gives the rules for how sound goes through walls and around corners. With several players at one console there
// are none.
//   In:  r3 0 for none
//   Out: r3 = address of the tag, or 0
// (name unconfirmed)
H3_REPLACE_INT(821275A0, sound_global_propagation_get, {
    constexpr uint32_t kTlsPlayerMappingGlobals = 216;
    constexpr uint32_t kMappingCount = 180;  // s16 (local player count?)
    uint32_t mapping = Load32(Load32(ctx.r13.u32) + kTlsPlayerMappingGlobals);
    // More than one player at this console
    if (int16_t(uint16_t(GuestRef<uint16_t>(mapping + kMappingCount))) > 1)
        return 0u;
    if ((ctx.r3.u32 & 0xFF) == 0)
        return 0u;
    const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
    if (!globals)
        return std::nullopt;
    const auto& soundGlobals = globals->globals.sound_globals;
    if (soundGlobals.storedCount == 0 || soundGlobals.count <= 0)
        return std::nullopt;  // the original reads through null then
    uint32_t datum = soundGlobals[0].sound_propagation.datum;
    if (datum == kNone)
        return 0u;
    uint32_t address = h3::native::tags::TagSlotAddress(datum & 0xFFFF);
    return address ? std::optional<uint32_t>(address) : std::nullopt;
})

// Gives how a sound has to be played: its filters, echoes and so on.
//   In:  r3 sound, or NONE; r4 which one: the two upper bits are the kind (0 the sound's own, 1 one of the game's,
//        2 one of the level's), the rest its number; or NONE for the sound's own
//   Out: r3 = address, or 0 for none
// (name unconfirmed)
H3_REPLACE_INT(820F8688, sound_get_playback, {
    constexpr uint32_t kPlatformPlaybackBytes = 76;
    constexpr uint32_t kPlatformPlayback = 4;
    constexpr uint32_t kCustomPlaybackBytes = 72;
    uint32_t sound = ctx.r3.u32;
    uint32_t encoded = ctx.r4.u32;
    // The two upper bits
    uint32_t kind = encoded == kNone ? 0 : encoded >> 30;
    if (encoded == kNone && sound == kNone)
        return 0u;
    // The sound's own
    if (kind == 0)
    {
        if (sound & 0x8000)
            return std::nullopt;  // the original indexes the tag table with a negative short
        uint32_t slot = sound & 0xFFFF;
        uint32_t group = h3::native::tags::SlotGroupTag(slot);
        if (group == 0)
            return std::nullopt;  // empty slot: the original reads the group table at -1
        // It isn't a sound (a looping sound, for example)
        if (group != kSoundGroup)
            return 0u;
        const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(slot);
        if (!tag)
            return std::nullopt;
        // Most sounds have no settings of their own for this
        int32_t custom = tag->sound.ugh_custom_playback_index;
        if (custom == -1)
            return 0u;
        // The settings of all sounds are together in one big file
        const host::sound_cache_file_gestalt_tag* gestalt = SoundGestalt();
        if (!gestalt)
            return std::nullopt;
        return gestalt->sound_cache_file_gestalt.custom_playbacks.address + uint32_t(custom) * kCustomPlaybackBytes;
    }
    if (kind == 3)
        return 0u;
    uint32_t collection;
    // From the game's globals, or from the level
    if (kind == 1)
    {
        const host::globals_tag* globals = h3::native::tags::GlobalGameGlobals();
        if (!globals)
            return std::nullopt;
        const auto& soundGlobals = globals->globals.sound_globals;
        // The globals have no sounds at all
        if (soundGlobals.storedCount == 0 || soundGlobals.address == 0)
            return 0u;
        if (soundGlobals.count <= 0)
            return std::nullopt;
        collection = soundGlobals[0].sound_effects.datum;
    }
    else
    {
        // The level names its own collection of sound effects
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        collection = scenario->scenario.sound_effect_collection.datum;
    }
    // There is no collection
    if (collection == kNone)
        return 0u;
    // Find our copy of it
    const auto* effects = h3::native::tags::TagBySlotOf<host::sound_effect_collection_tag>(collection & 0xFFFF);
    if (!effects)
        return std::nullopt;
    // The rest of the number. 76 bytes each
    uint32_t index = encoded & 0x3FFFFFFF;
    return effects->sound_effect_collection.sound_effects.address + index * kPlatformPlaybackBytes + kPlatformPlayback;
})

// Whether a sound has the recording that two numbers name.
//   In:  r3 sound, or NONE; r4 {pitch range, recording} (a byte each)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8223E0F0, sound_permutation_reference_valid, {
    uint32_t sound = ctx.r3.u32;
    // No sound has no recordings
    if (sound == kNone)
        return 0u;
    int32_t pitchRange = int8_t(uint8_t(GuestRef<uint8_t>(ctx.r4.u32)));
    if (pitchRange < 0)
        return 0u;
    // Our own copy of the sound's tag. Without it the original decides
    const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(sound & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // It doesn't have so many pitch ranges
    if (pitchRange >= tag->sound.pitch_range_count)
        return 0u;
    int32_t permutation = int8_t(uint8_t(GuestRef<uint8_t>(ctx.r4.u32 + 1)));
    if (permutation < 0)
        return 0u;
    // How many recordings does this pitch range have? That is in one large tag for all sounds of the map
    const host::sound_cache_file_gestalt_tag* gestalt = SoundGestalt();
    if (!gestalt)
        return std::nullopt;
    const auto& pitchRanges = gestalt->sound_cache_file_gestalt.pitch_ranges;
    // All pitch ranges of the map are in one list; the sound says where its own begin
    int32_t index = int32_t(tag->sound.ugh_first_pitch_range_index) + pitchRange;
    if (index < 0 || index >= pitchRanges.count)
        return std::nullopt;
    int32_t count = PitchRangePermutationCount(pitchRanges[index].encoded_first_permutation_and_counts);
    return permutation < count ? 1u : 0u;
})

namespace
{
    // The gestalt codec of a sound (no group check, like the originals), or nullptr if the host copy can't say.
    const host::sound_gestalt_codec_block* SoundCodec(uint32_t sound)
    {
        const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(sound & 0xFFFF);
        if (!tag)
            return nullptr;
        const host::sound_cache_file_gestalt_tag* gestalt = SoundGestalt();
        if (!gestalt)
            return nullptr;
        const auto& codecs = gestalt->sound_cache_file_gestalt.codecs;
        // The sound says which entry it uses
        int32_t index = tag->sound.ugh_codec_index;
        if (index < 0 || index >= codecs.count)
            return nullptr;
        return &codecs[index];
    }

    constexpr int8_t kEncodingCodec = 4;
    constexpr uint32_t kCompressionXmaMask = (1u << 6) | (1u << 7);  // xma, xma v2.0
}

// Whether a sound is compressed as XMA, the Xbox 360's own format.
//   In:  r3 sound
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82129A18, sound_is_xma, {
    if (ctx.r3.u32 == kNone)
        return std::nullopt;
    const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(ctx.r3.u32 & 0xFFFF);
    if (!tag)
        return std::nullopt;
    if (tag->sound.flags & 0x1000)
        return 0u;
    // How is it encoded? The big file about all sounds knows that
    const host::sound_gestalt_codec_block* codec = SoundCodec(ctx.r3.u32);
    if (!codec)
        return std::nullopt;
    if (uint8_t(codec->encoding) == kEncodingCodec)
        return 0u;
    // A bit for each kind of compression
    uint32_t shift = uint32_t(int32_t(codec->compression)) & 0x3F;  // slw: 32-63 give 0
    uint32_t bit = shift >= 32 ? 0 : 1u << shift;
    return (bit & kCompressionXmaMask) ? 1u : 0u;
})

// Whether two sounds are compressed in the same way: then one can follow the other in the same channel.
//   In:  r3 and r4 sounds
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821A7CB8, sound_codecs_match, {
    // The original would read something senseless here: let it do that itself
    if (ctx.r3.u32 == kNone || ctx.r4.u32 == kNone)
        return std::nullopt;
    // How each is compressed, from our copy
    const host::sound_gestalt_codec_block* a = SoundCodec(ctx.r3.u32);
    const host::sound_gestalt_codec_block* b = SoundCodec(ctx.r4.u32);
    if (!a || !b)
        return std::nullopt;
    // How many channels it has, and the format
    return uint8_t(a->encoding) == uint8_t(b->encoding) && uint8_t(a->compression) == uint8_t(b->compression) ? 1u : 0u;
})

namespace
{
    // A distance of a sound's playback parameters (its gestalt playback, or its sound class's when the playback's
    // internal flag bit says to use the class's): the playback field and the class field.
    std::optional<float> SoundDistance(uint32_t sound, uint32_t useClassFlag, float host::playbacks_block_360::*playbackField,
        float classValue(const host::sound_class_block&))
    {
        // Find the sound's definition, and in the big table of all sounds the settings for it
        const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(sound & 0xFFFF);
        if (!tag)
            return std::nullopt;
        const host::sound_cache_file_gestalt_tag* gestalt = SoundGestalt();
        if (!gestalt)
            return std::nullopt;
        const auto& playbacks = gestalt->sound_cache_file_gestalt.playbacks;
        int32_t index = tag->sound.ugh_playback_index;
        if (index < 0 || index >= playbacks.count)
            return std::nullopt;  // no range check in the originals
        const host::playbacks_block_360& playback = playbacks[index];
        // Internal flags ('!': the game may set them) from guest memory.
        // A bit says whether the sound has a value of its own; otherwise its class's counts
        constexpr uint32_t kPlaybackBytes = 68;
        if (!(Load32(playbacks.address + uint32_t(index) * kPlaybackBytes) & useClassFlag))
            return playback.*playbackField;
        const host::sound_class_block* soundClass = SoundClassOfSound(h3::native::tags::TagSlotAddress(sound & 0xFFFF));
        if (!soundClass)
            return std::nullopt;
        return classValue(*soundClass);
    }
}

// Gives from which distance on a sound isn't started at all.
//   In:  r3 sound
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820F8C08, sound_get_dont_play_distance, {
    return SoundDistance(ctx.r3.u32, 1u << 0, &host::playbacks_block_360::don_t_play_distance,
        [](const host::sound_class_block& c) { return c.attack_bounds[0]; });
})

// Gives up to which distance a sound has its full volume.
//   In:  r3 sound
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820F9298, sound_get_minimum_distance, {
    return SoundDistance(ctx.r3.u32, 1u << 2, &host::playbacks_block_360::minimum_distance,
        [](const host::sound_class_block& c) { return c.distance_bounds[0]; });
})

// Gives at which distance a sound can't be heard any more.
//   In:  r3 sound
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(820F8B88, sound_get_maximum_distance, {
    return SoundDistance(ctx.r3.u32, 1u << 3, &host::playbacks_block_360::maximum_distance,
        [](const host::sound_class_block& c) { return c.distance_bounds[1]; });
})

// Whether a sound has flag 0x20 and comes from a weapon.
//   In:  r3 sound, or NONE; r4 object, or NONE
//   Out: r3 = 1 or 0
// (name unconfirmed; what the flag means isn't known)
H3_REPLACE_INT(821FC7D0, sound_flag_5_applies_to_object, {
    uint32_t sound = ctx.r3.u32;
    if (sound == kNone)
        return 0u;
    const auto* tag = h3::native::tags::TagBySlotOf<host::sound_tag>(sound & 0xFFFF);
    if (!tag)
        return std::nullopt;
    // The sound doesn't have the flag, or there is no object: no
    if (!(tag->sound.flags & (1u << 5)))
        return 0u;
    if (ctx.r4.u32 == kNone)
        return 0u;
    // Find the object's entry in the list of all objects
    uint32_t header = h3::native::objects::DataArrayElement(ctx, h3::native::objects::kTlsObjects, ctx.r4.u32,
        h3::native::objects::kObjectHeaderBytes);
    // A bit for each type; 4 is a weapon
    uint32_t type = uint32_t(uint8_t(GuestRef<uint8_t>(header + 3))) & 63;  // slw: 32-63 give 0
    return (type < 32 && ((1u << type) & 4)) ? 1u : 0u;
})

// Whether somebody can hear a sound from another area of the level.
//   In:  r3 which player at this console, or NONE; r4 where the sound comes from {+0 flags, +3 kind, +52 area}; f1
//        how loud
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820F9050, sound_source_audible_from_listener, {
    constexpr uint32_t kListenerBytes = 80;
    constexpr uint32_t kListenerCluster = 176;
    constexpr uint32_t kSourceCluster = 52;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealAudibleThreshold = 0x820332B0;  // 256.0
    using h3::native::objects::LoadFloat;
    uint32_t listener = ctx.r3.u32;
    uint32_t source = ctx.r4.u32;
    float volume = float(ctx.f1.f64);
    // Nobody listens: everything counts as heard
    if (listener == kNone)
        return 1u;
    // With this flag, or for another kind of sound, the other areas don't count
    if (uint16_t(GuestRef<uint16_t>(source)) & 1)
        return 0u;
    if ((uint8_t(GuestRef<uint8_t>(source + 3)) & 0xF0) != 0x10)
        return 0u;
    // In which area is each? 0xFF is "outside"
    uint32_t listenerCluster = Load32(kSoundSystem) + listener * kListenerBytes + kListenerCluster;
    if (uint8_t(GuestRef<uint8_t>(source + kSourceCluster)) == 0xFF)
        return 1u;
    if (uint8_t(GuestRef<uint8_t>(listenerCluster)) == 0xFF)
        return 1u;
    uint16_t sourceReference = GuestRef<uint16_t>(source + kSourceCluster);
    uint16_t listenerReference = GuestRef<uint16_t>(listenerCluster);
    // The same area: other rules count
    if (sourceReference == listenerReference)
        return 0u;
    int32_t bsp = int8_t(uint8_t(listenerReference >> 8));
    // Both in the same part of the level? Then the level has a table of how well one area hears the other
    float audibility = LoadFloat(kRealZero);
    if (bsp == int8_t(uint8_t(sourceReference >> 8)))
    {
        const host::scenario_tag* scenario = h3::native::tags::GlobalScenario();
        if (!scenario)
            return std::nullopt;
        const auto& bsps = scenario->scenario.structure_bsps;
        if (bsp < 0 || bsp >= bsps.storedCount || bsp >= bsps.count)
            return std::nullopt;
        uint32_t data = h3::native::objects::RawTagAddress(bsps[bsp].structure_bsp.datum);
        if (!data)
            return std::nullopt;
        // The level has a table that says how much each area hears of each other one
        h3::native::Call(ctx, base, structure_cluster_pair_audibility, data, listenerReference & 0xFF, sourceReference & 0xFF);
        audibility = float(ctx.f1.f64);
    }
    return audibility * volume < LoadFloat(kRealAudibleThreshold) ? 0u : 1u;
})

// Gives how loud a sound is, in decibels: from its class, from itself and from what is given.
//   In:  r3 sound; r4 what to add, as a number's bits; f1 0 for the least, 1 for the most, or between
//   Out: r3 = the volume, as a number's bits
// (name unconfirmed)
H3_REPLACE_INT(820F9390, sound_get_gain, {
    constexpr uint32_t kRealScale = 0x820009BC;  // 0.1151293
    constexpr uint32_t kGestaltEntries = 28;
    constexpr uint32_t kGestaltEntryBytes = 20;
    uint32_t sound = ctx.r3.u32;
    uint32_t extra = ctx.r4.u32;
    double interpolation = ctx.f1.f64;
    // The class of the sound decides how loud it can be
    const host::sound_class_block* soundClass = SoundClassOfSound(sound);
    if (!soundClass)
        return std::nullopt;
    // The settings that belong to this sound, in the big file about all sounds
    uint32_t gestalt = Load32(kSoundTags);
    int32_t index = int16_t(GuestRef<uint16_t>(sound + 14));
    uint32_t entry = Load32(gestalt + kGestaltEntries) + uint32_t(index) * kGestaltEntryBytes;
    auto real = [](uint32_t address) { return double(h3::native::objects::LoadFloat(address)); };
    double scale = real(kRealScale);
    // The sound's limits come on top of its class's
    double maximum = double(float(real(entry + 4) + double(soundClass->gain_bounds[1])));
    double minimum = double(float(real(entry) + double(soundClass->gain_bounds[0])));
    // Decibels can't be mixed well: change them into how strong the sound is, mix, and change it back
    ctx.f1.f64 = double(float(minimum * scale));
    h3::native::Call(ctx, base, game_exp);
    double low = double(float(ctx.f1.f64));
    ctx.f1.f64 = double(float(maximum * scale));
    h3::native::Call(ctx, base, game_exp);
    double high = double(float(ctx.f1.f64));
    double span = double(float(high - low));
    ctx.f1.f64 = double(float(span * interpolation + low));
    uint32_t a = h3::native::Call(ctx, base, gain_to_decibels);
    uint32_t b = h3::native::Call(ctx, base, sound_class_get_gain, uint32_t(int32_t(int8_t(GuestRef<uint8_t>(sound + 2)))));
    // These functions give their answer as a number's bits in r3
    auto bitsReal = [](uint32_t bits) {
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return double(value);
    };
    float sum = float(bitsReal(a) + double(float(bitsReal(b) + bitsReal(extra))));
    uint32_t result;
    std::memcpy(&result, &sum, sizeof(result));
    return result;
})

H3_GAME_FUNCTION(82290230, scenario_single_bsp_value_positive);

// Gives how far apart two areas of the level are for sounds that go around corners.
//   In:  r3 address of the BSP; r4 and r5 the two areas
//   Out: f1 = 0 for the same area or when nothing is known, 256 for "can't be heard"
// (name unconfirmed)
H3_REPLACE_FLOAT(82127B38, structure_cluster_pair_audibility, {
    namespace objects = h3::native::objects;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealFull = 0x820332B0;  // 256.0
    constexpr uint32_t kRealStep = 0x820020D0;  // 0.003952569
    uint32_t data = ctx.r3.u32;
    int32_t a = int32_t(ctx.r4.u32);
    int32_t b = int32_t(ctx.r5.u32);
    float zero = objects::LoadFloat(kRealZero);
    if (a == b)
        return zero;
    if ((h3::native::Call(ctx, base, scenario_single_bsp_value_positive, data) & 0xFF) == 0)
        return zero;
    uint32_t table = objects::Load32(data + 716);
    // The table has each pair only once, the smaller number first: it looks like a triangle
    uint32_t low = uint32_t(a > b ? b : a);
    uint32_t high = uint32_t(a > b ? a : b);
    int32_t triangle = int32_t((low + 1) * low) / 2;  // srawi + addze: rounds toward 0
    // All rows before this one, each one shorter than the last, and then the place in the row
    uint32_t offset = (objects::Load32(data + 180) - 1) * low - uint32_t(triangle) + objects::Load32(table + 52) + high;
    uint32_t value = objects::Load8(offset - 1);
    // 0 and 255 are special; 1 to 254 lie evenly between a least and a most
    if (value == 0)
        return zero;
    if (value == 255)
        return objects::LoadFloat(kRealFull);
    float minimum = objects::LoadFloat(table + 4);
    float range = float(double(objects::LoadFloat(table + 8)) - double(minimum));
    float step = float(double(float(double(int64_t(value - 1)))) * double(objects::LoadFloat(kRealStep)));
    return float(double(step) * double(range) + double(minimum));
})

namespace objects = h3::native::objects;

H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(821F6600, sound_permutation_get_milliseconds);  // f1 duration of an unpitched permutation

// Gives how long a recording of speech is in a certain language, at the pitch at which it is played.
//   In:  r3 sound; r4 pitch range; r5 recording; r6 language
//   Out: f1
// (name unconfirmed)
H3_REPLACE_FLOAT(821F6A88, sound_permutation_get_language_duration, {
    constexpr uint32_t kRealDurationScale = 0x8202AED4;  // 1 / 30
    constexpr uint32_t kRealPitchScale = 0x82058804;  // -0.0005776227
    constexpr uint32_t kRealResultScale = 0x820336F0;  // 1000.0
    auto real = [](uint32_t address) { return double(objects::LoadFloat(address)); };
    uint32_t gestalt = Load32(kSoundTags);
    // 28 bytes for each language: +8 all durations, +20 where those of each pitch range begin
    uint32_t languages = Load32(gestalt + 100);
    uint32_t pitchRanges = Load32(gestalt + 64);
    uint32_t parameters = Load32(gestalt + 52);
    uint32_t sound = objects::RawTagAddress(ctx.r3.u32);
    uint32_t language = languages + ctx.r6.u32 * 28;
    uint32_t pitchRange = uint32_t(int32_t(objects::LoadS16(sound + 6))) + ctx.r4.u32;
    uint32_t durationRange = uint32_t(int32_t(objects::LoadS16(sound + 8))) + ctx.r4.u32;
    uint32_t first = uint32_t(int32_t(objects::LoadS16(Load32(language + 20) + durationRange * 4))) + ctx.r5.u32;
    uint32_t duration = objects::Load16(Load32(language + 8) + first * 2);  // never below 0
    // In thirtieths of a second
    double scaledDuration = double(float(double(float(double(int64_t(duration)))) * real(kRealDurationScale)));
    int32_t parameter = objects::LoadS16(pitchRanges + pitchRange * 12 + 2);
    int32_t value = objects::LoadS16(parameters + uint32_t(parameter) * 14);
    // A higher pitch makes it shorter
    ctx.f1.f64 = double(float(double(float(double(int64_t(value)))) * real(kRealPitchScale)));
    h3::native::Call(ctx, base, game_exp);
    double pitch = double(float(ctx.f1.f64));
    double product = double(float(pitch * scaledDuration));
    return float(product * real(kRealResultScale));
})

// Gives how long a recording of a sound is.
//   In:  r3 sound, or NONE; r4 {pitch range, recording} (a byte each)
//   Out: f1 = seconds
// (name unconfirmed)
H3_REPLACE_FLOAT(8223DFF8, sound_permutation_get_duration, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kRealZero = 0x8202251C;  // 0.0
    constexpr uint32_t kRealScale = 0x8203AA78;  // 0.001
    uint32_t datum = ctx.r3.u32;
    uint32_t pair = ctx.r4.u32;
    double scale = double(objects::LoadFloat(kRealScale));
    if (datum == kNone)
        return float(double(objects::LoadFloat(kRealZero)) * scale);
    uint32_t sound = objects::RawTagAddress(datum);
    if ((h3::native::Call(ctx, base, sound_permutation_reference_valid, datum, pair) & 0xFF) == 0)
    {
        // No such recording: the longest one of the sound
        double ticks = double(float(double(int64_t(int32_t(Load32(sound + 20))))));
        return float(ticks * scale);
    }
    uint32_t soundClass = h3::native::Call(ctx, base, sound_class_get, uint32_t(int32_t(objects::LoadS8(sound + 2))));
    uint32_t pitchRange = uint32_t(int32_t(objects::LoadS8(pair)));
    uint32_t permutation = uint32_t(int32_t(objects::LoadS8(pair + 1)));
    // Speech is different in each language
    if ((objects::Load16(soundClass + 8) >> 7) & 1)
    {
        uint32_t language = Load32(objects::TlsSlot(ctx, tls::kGameGlobals) + 36);
        h3::native::Call(ctx, base, sound_permutation_get_language_duration, datum, pitchRange, permutation, language);
    }
    else
        h3::native::Call(ctx, base, sound_permutation_get_milliseconds, datum, pitchRange, permutation);
    return float(ctx.f1.f64 * scale);
})

// Gives for how long somebody speaks, in ticks. When there is no recording, a usual time.
//   In:  r3 kind of speech; r4 sound, or NONE; r5 {pitch range, recording}
//   Out: r3 = ticks
// (name unconfirmed)
H3_REPLACE_INT(82352538, sound_get_duration_ticks, {
    namespace tls = h3::native::game::tls;
    constexpr uint32_t kRealDefault = 0x82026484;  // 1.5
    constexpr uint32_t kRealHalf = 0x82022DC0;  // 0.5
    double half = double(objects::LoadFloat(kRealHalf));
    double seconds;
    uint32_t datum = ctx.r4.u32;
    if (datum != kNone)
    {
        // It has a definition: that says how long
        h3::native::Call(ctx, base, sound_permutation_get_duration, datum, ctx.r5.u32);
        seconds = ctx.f1.f64;
    }
    // No definition: half a second for kind 12, otherwise the usual time
    else if (int16_t(uint16_t(ctx.r3.u32)) == 12)
        seconds = half;
    else
        seconds = double(objects::LoadFloat(kRealDefault));
    uint32_t gameTime = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // Seconds times ticks per second, plus a half to round to the nearest
    double ticksPerSecond = double(float(double(int64_t(objects::LoadS16(gameTime + h3::native::game::game_time::kTicksPerSecond)))));
    double ticks = double(float(ticksPerSecond * seconds + half));
    return uint32_t(int32_t(int16_t(uint16_t(uint32_t(objects::TruncateToInt32(ticks))))));
})

H3_GAME_FUNCTION(821A53C8, sound_class_get_promoted_priority);
H3_GAME_FUNCTION(820F8E38, sound_get_distance);  // (r3 s8, r4 sound source) -> f1 distance

// Whether one sound that plays is more important than another: the less important one has to stop when there are
// too many.
//   In:  r3 and r4 the two sounds; f1 how far away the first one is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(821A5498, sound_source_more_important, {
    constexpr uint32_t kPlayingSoundBytes = 192;
    double distance = ctx.f1.f64;
    uint32_t elements = Load32(Load32(kPlayedSounds) + 68);
    uint32_t first = elements + (ctx.r3.u32 & 0xFFFF) * kPlayingSoundBytes;
    uint32_t second = elements + (ctx.r4.u32 & 0xFFFF) * kPlayingSoundBytes;
    // Which sounds are they, and of which class?
    uint32_t firstSound = Load32(first + 12);
    uint32_t secondSound = Load32(second + 12);
    auto soundClass = [](uint32_t datum) { return uint32_t(int32_t(objects::LoadS8(objects::RawTagAddress(datum) + 2))); };
    uint32_t firstClass = soundClass(firstSound);
    uint32_t secondClass = soundClass(secondSound);
    // How important a sound is depends on its class and on how far away it is
    int32_t ours = int32_t(h3::native::Call(ctx, base, sound_class_get_promoted_priority, uint32_t(objects::TruncateToInt32(distance)),
        firstClass));
    uint32_t selector = uint32_t(int32_t(objects::LoadS8(second + 169)));
    h3::native::Call(ctx, base, sound_get_distance, selector, second + 24);
    double theirDistance = ctx.f1.f64;
    int32_t theirs = int32_t(h3::native::Call(ctx, base, sound_class_get_promoted_priority,
        uint32_t(objects::TruncateToInt32(theirDistance)), secondClass));
    if (ours > theirs)
        return 1u;
    if (ours < theirs)
        return 0u;
    // The same sound twice: maybe one of them is marked as more important
    if (firstSound == secondSound)
    {
        int32_t a = objects::LoadS8(first + 168), b = objects::LoadS8(second + 168);
        if (a > b)
            return 1u;
        if (a < b)
            return 0u;
    }
    h3::native::Call(ctx, base, sound_get_distance, selector, second + 24);
    // Still the same: the nearer one
    return distance < ctx.f1.f64 ? 1u : 0u;
})

#endif
