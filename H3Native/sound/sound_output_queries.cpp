// Sound queries that write their answer to caller-provided outputs,
// decompiled as H3_REPLACE_STORES (docs/ROADMAP.md 6.3 milestone A;
// replace.h for the mechanism). Tags are read the way the originals read
// them (RawTagAddress, no checks); the sound globals at 0x827E3640 (lis
// -32130 = 0x827E0000 + 13888) stay in guest memory. Names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>

PPC_EXTERN_FUNC(sub_820F8688);  // sound reference lookup (recompiled, pure)
PPC_EXTERN_FUNC(sub_822008F0);
PPC_EXTERN_FUNC(sub_821FC7D0);  // sound_flag_5_applies_to_object (native replacement, pure)  // output user search (recompiled; writes its r4 byte / r5 word only)

namespace
{
    namespace objects = h3::native::objects;
    using h3::native::GuestStores;
    using h3::native::Run;

    constexpr uint32_t kSoundGlobals = 0x827E3640;
    constexpr uint32_t kLowestGuestAddress = 0x10000;

    void WatchOut(GuestStores& stores, Run run, uint32_t address, uint32_t size)
    {
        if (run == Run::Check && address >= kLowestGuestAddress)
            stores.Watch(address, size);
    }
}

// sound_get_playback_parameters(r3, r4 sound datum, r5 request, r6 out
// 5 words) -> whether the request's flags byte (+1) is nonzero. Flags bit
// 0: the sound's (s16 +12) 68-byte entry in the sound globals' +16 array
// has a parameter block at +52 (low 3 bits set): its bit 0 sets out bit 1,
// bit 1 copies +8 to out +4, bit 2 sets out bit 0 and copies +12 to out
// +8. Flags bit 1: out = { 1, -64, 0, request +28, +32 } (65 with bit 2)
// (name unconfirmed).
H3_REPLACE_STORES(821FFEE8, sound_get_playback_parameters, {
    constexpr uint32_t kMinusSixtyFour = 0xC2800000;  // lis -15744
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
    if (flags & 1)
    {
        uint32_t array = objects::Load32(objects::Load32(kSoundGlobals) + 16);
        int32_t index = objects::LoadS16(objects::RawTagAddress(datum) + 12);
        uint32_t parameters = array + uint32_t(index) * 68 + 52;
        if ((objects::Load32(parameters) & 7) != 0 && parameters != 0)
        {
            uint32_t bits = objects::Load32(parameters);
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
    if (flags & 2)
    {
        stores.Store32(out, 1u);
        stores.Store32(out + 8, 0u);
        stores.Store32(out + 4, kMinusSixtyFour);
        stores.Store32(out + 12, objects::Load32(request + 28));
        stores.Store32(out + 16, objects::Load32(request + 32));
        if (flags & 4)
            stores.Store32(out, 65u);
    }
    return flags != 0 ? 1u : 0u;
})

// sound_get_reference_block(r3 sound datum, r4 reference, r5 out) -> 1
// when the first element of the found 'snd!' entry's +60 block (count,
// +64 address) has a positive +16 (0 otherwise; out gets that element):
// the entry is sub_820F8688's (r3, r4) if its block count is set, else
// for r4 = NONE the sound's own (s8 +17, 72-byte entries at the sound
// globals' +88) when its group is 'snd!' (cache file globals 0x82945F50
// + 12304's group table, by the tag table's s16 group index). The count
// tested positive and the element are sub_820F8688's (name unconfirmed).
H3_REPLACE_STORES(821FAAD0, sound_get_reference_block, {
    constexpr uint32_t kCacheGroups = 0x82945F50 + 12304;  // lis -32108 = 0x82940000 + 24400
    constexpr uint32_t kTagInstances = 0x827CFF0C;         // lis -32131 = 0x827D0000 - 244
    constexpr uint32_t kSoundGroup = 0x736E6421;           // 'snd!' (lis 29550, ori 25633)
    uint32_t sound = ctx.r3.u32, reference = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t found = h3::native::Call(ctx, base, sub_820F8688, sound, reference);
    uint32_t entry = 0;
    if (sound != objects::kNone)
    {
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
    if (found != 0 && objects::Load32(found + 60) != 0)
        entry = found;
    else if (reference != objects::kNone || entry == 0 || objects::Load32(entry + 60) == 0)
        return 0u;
    if (entry == 0 || int32_t(objects::Load32(found + 60)) <= 0)
        return 0u;
    uint32_t element = objects::Load32(found + 64);
    if (element == 0)
        return 0u;
    WatchOut(stores, run, out, 4);
    stores.Store32(out, element);
    return int32_t(objects::Load32(element + 16)) > 0 ? 1u : 0u;
})

// sound_source_find_output_user(r3 source, r4 sound datum, r5 out index)
// -> 1 when no output user hears it (sub_822008F0 over the 4 output
// users; skipped for sounds with flags +0 bit 1) or for a NONE source;
// else whether the found user's u8 +182 in the 80-byte table at
// 0x827D1F10 (lis -32131 = 0x827D0000 + 7952) is 0. out = the user index
// or NONE (name unconfirmed).
H3_REPLACE_STORES(821FCBD8, sound_source_find_output_user, {
    constexpr uint32_t kUserTable = 0x827D1F10;
    uint32_t source = ctx.r3.u32, datum = ctx.r4.u32, out = ctx.r5.u32;
    uint32_t index = objects::kNone;
    uint32_t result = 1;
    if (source != objects::kNone)
    {
        int8_t searching = 1;
        if ((objects::Load16(objects::RawTagAddress(datum)) & 2) == 0)
        {
            h3::native::GuestFrame frame(ctx, base, 16);
            h3::GuestRef<uint8_t>(frame.Address(0)) = 1;  // the original's 80(r1) and 84(r1)
            h3::GuestRef<uint32_t>(frame.Address(4)) = objects::kNone;
            h3::native::Call(ctx, base, sub_822008F0, source, frame.Address(0), frame.Address(4));
            searching = int8_t(objects::Load8(frame.Address(0)));
            index = objects::Load32(frame.Address(4));
        }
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
    // The scenario datum the audibility readers use (lis -32139 =
    // 0x82750000 - 18540).
    constexpr uint32_t kScenarioDatum = 0x8274B794;

    // A cluster reference's room in an audibility lookup (sub_820FB3F8's
    // r3: +0 the 'Zone Set Audibility' element, then per bsp a word pair
    // whose second word is the bsp's s16 room index array): the s16 at
    // (s8 bsp + 1) x 8, indexed by the cluster.
    int32_t AudibilityRoom(uint32_t lookup, uint32_t reference)
    {
        int32_t bsp = int8_t(uint8_t(reference >> 8));
        uint32_t rooms = objects::Load32(lookup + uint32_t(bsp + 1) * 8);
        return objects::LoadS16(rooms + (reference & 0xFF) * 2);
    }

    // The pair index of two different rooms in the audibility element's
    // triangular tables (rooms = +4): (rooms - 1) x low - (low + 1) x low
    // / 2 + high - 1, in the originals' 32-bit arithmetic.
    int32_t AudibilityPairIndex(uint32_t audibility, int32_t a, int32_t b)
    {
        int32_t low = a > b ? b : a, high = a > b ? a : b;
        int32_t triangle = int32_t(uint32_t(low + 1) * uint32_t(low)) / 2;
        uint32_t rooms = objects::Load32(audibility + 4) - 1;
        return int32_t(rooms * uint32_t(low) - uint32_t(triangle) + uint32_t(high) - 1);
    }
}

// game_audibility_lookup_new(r3 out, r4 (only stored in the caller's
// parameter area), r5 zone set index) -> r3: out zeroed (4 + 16 x 8
// bytes), then for a zone set (scenario +88, 36 bytes) with an
// Audibility Index (+32) the 'Zone Set Audibility' element (100 bytes,
// scenario +76) in out +0 and per structure bsp (scenario +20 count) the
// element's bsp cluster to room bounds word +4 and the room indices
// (+92, s16) from its first room (+0) (name unconfirmed).
H3_REPLACE_STORES(820FB3F8, game_audibility_lookup_new, {
    uint32_t out = ctx.r3.u32;
    int32_t zoneSet = int32_t(ctx.r5.u32);
    stores.Store32(ctx.r1.u32 + 28, ctx.r4.u32);  // stw r4,28(r1): the caller's parameter area
    uint32_t scenario = objects::RawTagAddress(objects::Load32(kScenarioDatum));
    uint32_t audibility = 0;
    bool found = false;
    int32_t bsps = 0;
    if (zoneSet != -1)
    {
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
    uint32_t bounds = objects::Load32(audibility + 80), indices = objects::Load32(audibility + 92);
    for (int32_t i = 0; i < bsps; i++)
    {
        uint32_t entry = bounds + uint32_t(i) * 8;
        stores.Store32(out + 4 + uint32_t(i) * 8, objects::Load32(entry + 4));
        stores.Store32(out + 8 + uint32_t(i) * 8, objects::Load32(entry) * 2 + indices);
    }
    return out;
})

// game_audibility_rooms_door_bit(r3 lookup, r4 cluster reference, r5
// cluster reference) -> bool: false without an audibility element or for
// the same room; else the pair's bit in the element's +44 bit vector
// (name unconfirmed: door-connected rooms, probably). Both references are
// stored in the caller's parameter area (sth r4,30 / r5,38).
H3_REPLACE_STORES(820FB4D0, game_audibility_rooms_door_bit, {
    uint32_t lookup = ctx.r3.u32;
    stores.Store16(ctx.r1.u32 + 30, uint16_t(ctx.r4.u32));
    stores.Store16(ctx.r1.u32 + 38, uint16_t(ctx.r5.u32));
    uint32_t audibility = objects::Load32(lookup);
    if (audibility == 0)
        return 0u;
    int32_t a = AudibilityRoom(lookup, ctx.r4.u32 & 0xFFFF), b = AudibilityRoom(lookup, ctx.r5.u32 & 0xFFFF);
    if (a == b)
        return 0u;
    int32_t pair = AudibilityPairIndex(audibility, a, b);
    uint32_t word = objects::Load32(objects::Load32(audibility + 44) + uint32_t(pair >> 5) * 4);
    return (word & (1u << (pair & 31))) != 0 ? 1u : 0u;
})

// game_audibility_get_room_distance(r3 lookup, r4 cluster reference, r5
// cluster reference) -> 0 without an audibility element or for the same
// room; else the pair's byte in the element's +56 table: 0 gives 0, 255
// gives 256 (0x820332B0), others room distance bounds min (+8) + (byte -
// 1) x 1/253 (0x820020D0) x (max (+12) - min) (name unconfirmed). Its
// sth of both references into the caller's parameter area isn't modelled
// (FLOAT; the ABI gives that area to the callee).
H3_REPLACE_FLOAT(820FB5B0, game_audibility_get_room_distance, {
    constexpr uint32_t kRealZero = 0x8202251C;   // lis -32254, +9500
    constexpr uint32_t kRealFar = 0x820332B0;    // lis -32253, +12976
    constexpr uint32_t kByteScale = 0x820020D0;  // lis -32256, +8400
    uint32_t lookup = ctx.r3.u32;
    float zero = objects::LoadFloat(kRealZero);
    uint32_t audibility = objects::Load32(lookup);
    if (audibility == 0)
        return zero;
    int32_t a = AudibilityRoom(lookup, ctx.r4.u32 & 0xFFFF), b = AudibilityRoom(lookup, ctx.r5.u32 & 0xFFFF);
    if (a == b)
        return zero;
    int32_t pair = AudibilityPairIndex(audibility, a, b);
    uint8_t value = objects::Load8(objects::Load32(audibility + 56) + uint32_t(pair));
    if (value == 0)
        return zero;
    if (value == 255)
        return objects::LoadFloat(kRealFar);
    double low = double(objects::LoadFloat(audibility + 8));
    double span = objects::Single(double(objects::LoadFloat(audibility + 12)) - low);
    double steps = objects::Single(double(float(double(int64_t(value - 1)))) * double(objects::LoadFloat(kByteScale)));
    return float(steps * span + low);
})

PPC_EXTERN_FUNC(sub_820F8E38);  // (r3 s8, r4 sound source) -> f1 distance (recompiled; stores only to its own frame)
PPC_EXTERN_FUNC(sub_821A5498);  // sound_source_more_important (native, sound_definitions.cpp)

// sound_find_channel_to_replace(r3 playing sound, r4 out reason) -> s16
// channel index: out = 0; among the channels (36 bytes from 0x827D1F08's
// pointer; count s16 +656 of 0x827D1F10's) of the sound's channel type
// (s8 +1 of the 3-byte entry at the sound globals' +4 by the sound
// tag's s16 +4) the first free one (+0 NONE), else the least important
// playing sound the new one outranks (sub_821A5498 at the new sound's
// distance, sub_820F8E38, then against the best so far at its distance;
// out = 9 for each new best); NONE when none (name unconfirmed).
H3_REPLACE_STORES(821A5210, sound_find_channel_to_replace, {
    constexpr uint32_t kPlayingSounds = 0x827D1F0C;  // lis -32131 = 0x827D0000 + 7948
    constexpr uint32_t kChannels = 0x827D1F08;       // + 7944
    constexpr uint32_t kChannelCount = 0x827D1F10;   // + 7952
    constexpr uint32_t kPlayingSoundBytes = 192;
    uint32_t sound = ctx.r3.u32, out = ctx.r4.u32;
    WatchOut(stores, run, out, 4);
    uint32_t elements = objects::Load32(objects::Load32(kPlayingSounds) + 68);
    auto distance = [&](uint32_t index) {
        uint32_t element = elements + (index & 0xFFFF) * kPlayingSoundBytes;
        h3::native::Call(ctx, base, sub_820F8E38, uint32_t(int32_t(objects::LoadS8(element + 169))), element + 24);
        return ctx.f1.f64;
    };
    uint32_t element = elements + (sound & 0xFFFF) * kPlayingSoundBytes;
    uint32_t tag = objects::RawTagAddress(objects::Load32(element + 12));
    double ours = distance(sound);
    int32_t count = objects::LoadS16(objects::Load32(kChannelCount) + 656);
    stores.Store32(out, 0);
    int32_t best = -1;
    uint32_t bestSound = objects::kNone;
    double bestDistance = 0;
    if (count <= 0)
        return uint32_t(best);
    int32_t type = objects::LoadS8(objects::Load32(objects::Load32(kSoundGlobals) + 4) +
        uint32_t(int32_t(objects::LoadS16(tag + 4))) * 3 + 1);
    uint32_t channels = objects::Load32(kChannels);
    for (int32_t i = 0; i < count; i++)
    {
        uint32_t channel = channels + uint32_t(i) * 36;
        if (objects::LoadS8(channel + 8) != type)
            continue;
        uint32_t playing = objects::Load32(channel);
        if (playing == objects::kNone)
            return uint32_t(i);
        ctx.f1.f64 = ours;
        if ((h3::native::Call(ctx, base, sub_821A5498, sound, playing) & 0xFF) == 0)
            continue;
        if (int16_t(uint16_t(uint32_t(best))) != -1)
        {
            ctx.f1.f64 = bestDistance;
            if ((h3::native::Call(ctx, base, sub_821A5498, bestSound, playing) & 0xFF) == 0)
                continue;
        }
        stores.Store32(out, 9);
        best = i;
        bestSound = playing;
        bestDistance = distance(playing);
    }
    return uint32_t(best);
})

// sound_source_initialize(r3 sound datum, r4 object, r5 s16, r6 point, r7
// vector, r8 out) -> r3 as entry when the object is NONE, else
// sound_flag_5_applies_to_object(r3, r4). Out: +0 byte = r5 (0 for -1),
// +4 the point, +16 the vector (word copies), +36 = NONE, or with the
// flag and a weapon (header type 2) whose data byte +353 is set, its
// data +364 (name unconfirmed).
H3_REPLACE_STORES(821FCA20, sound_source_initialize, {
    uint32_t object = ctx.r4.u32, point = ctx.r6.u32, vector = ctx.r7.u32, out = ctx.r8.u32;
    if ((out < point + 12 && point < out + 40) || (out < vector + 12 && vector < out + 40))
        return std::nullopt;  // the stores would change what it copies
    WatchOut(stores, run, out, 40);
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 4 + i, objects::Load32(point + i));
    for (uint32_t i = 0; i < 12; i += 4)
        stores.Store32(out + 16 + i, objects::Load32(vector + i));
    int16_t index = int16_t(ctx.r5.u32);
    stores.Store8(out, index == -1 ? 0 : uint8_t(index));
    stores.Store32(out + 36, objects::kNone);
    if (object == objects::kNone)
        return ctx.r3.u32;
    uint32_t applies = h3::native::Call(ctx, base, sub_821FC7D0, ctx.r3.u32, object);
    if (uint8_t(applies) == 0)
        return applies;
    uint32_t header = objects::ObjectHeader(ctx, object);
    uint32_t type = objects::Load8(header + 3) & 63u;  // slw: 32-63 give 0
    if (type >= 32 || ((1u << type) & 4) == 0)
        return applies;
    uint32_t data = objects::Load32(header + 12);
    if (objects::Load8(data + 353) != 0)
        stores.Store32(out + 36, objects::Load32(data + 364));
    return applies;
})

#endif
