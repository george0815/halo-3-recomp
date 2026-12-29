// Two functions that run in every tick: one starts, changes and ends a looping sound with all its tracks (an engine, the wind, music), and
// one collects the numbers and texts that the display on the screen (HUD) shows for a player.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_menus.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(820EBA28, object_get_timer_fraction_remaining);
H3_GAME_FUNCTION(820F8B88, sound_get_maximum_distance);
H3_GAME_FUNCTION(820F8C88, sound_find_nearest_listener);
H3_GAME_FUNCTION(820FA068, sound_choose_pitch_range);
H3_GAME_FUNCTION(82129B10, sound_instances_crossfade);
H3_GAME_FUNCTION(8212F300, output_user_find_state_entry);
H3_GAME_FUNCTION(8212F520, chud_part_is_shown);
H3_GAME_FUNCTION(82130F10, chud_get_aspect_layout);
H3_GAME_FUNCTION(82131C80, game_globals_get_color);
H3_GAME_FUNCTION(8213D038, sound_fade_is_audible);
H3_GAME_FUNCTION(8213D348, sound_get_volume_for_listener);  // contact_get_speed
H3_GAME_FUNCTION(821AB178, wide_text_print);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821F7DF8, looping_sound_chain_next);
H3_GAME_FUNCTION(821F8378, looping_sound_new);
H3_GAME_FUNCTION(821F85C0, playing_sound_delete);
H3_GAME_FUNCTION(821F8620, sound_channel_find);
H3_GAME_FUNCTION(821F86F8, sound_source_play_track);
H3_GAME_FUNCTION(821F8BD0, object_sounds_fade_out);
H3_GAME_FUNCTION(821F8D30, sounds_begin_fade);
H3_GAME_FUNCTION(821F9C00, playing_sound_find);
H3_GAME_FUNCTION(82205BF8, speakers_get_shares);
H3_GAME_FUNCTION(82471440, player_display_reset);
H3_GAME_FUNCTION(82472A10, object_update_attached_sounds);
H3_GAME_FUNCTION(82491AF8, menu_text_get_height);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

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

    using namespace h3::native::cseries::vectors;
}

// Starts a looping sound, lets it go on, or ends it. Such a sound has tracks, and each track has a beginning, a middle that is repeated,
// and an end; and the same three again for another state of the thing that makes the sound (a vehicle that boosts, for example).
//   In:  r3 its tag, or NONE; r4 a number to keep; r5 whose; r6 which source of sound; r7 another number to keep; r8 where it comes from
//        {bits, .., 76 bytes}; r9 what to do: 0 begin, 1 go on, 2 end; r10 bits: 1 the other state, 2, 4 and 16 passed on; f1 seconds in
//        which it fades out, or 0
//   Out: r3 (bool) it is over
// (name unconfirmed)
H3_REPLACE_INT(821289E8, looping_sound_update, {
    constexpr uint32_t kPlayingSize = 192, kLoopSize = 292;
    constexpr uint32_t kTicksPerSecond = 0x820336F0;  // 1000.0
    constexpr uint32_t kNextOther = 0x82036150, kNextUsual = 0x82036134, kPartPlaces = 0x8203616C;  // which part comes after which, and where it is
    constexpr uint32_t kTrackSize = 36, kTrackDefinitionSize = 144;
    enum : uint32_t { kBegin = 0, kGoOn = 1, kEnd = 2 };
    enum : uint32_t { kCrossfades = 1, kOverlapsEnd = 2, kOverlapsOther = 4, kFadesOther = 16 };  // bits of a track's definition; names unconfirmed
    // The parts of a track: beginning, middle and end, and what is heard in the other state and on the way to it and back
    enum Part : uint32_t { kFirst = 0, kMiddle = 1, kLast = 2, kToOther = 3, kOtherMiddle = 4, kFromOther = 5, kOtherLast = 6 };
    constexpr uint32_t kOtherParts = 1 << kToOther | 1 << kOtherMiddle | 1 << kOtherLast;
    const uint32_t tag = ctx.r3.u32, number = ctx.r4.u32, source = ctx.r8.u32, bits = ctx.r10.u32;
    const uint32_t which = ctx.r6.u32, more = ctx.r7.u32;
    uint32_t whose = ctx.r5.u32, what = ctx.r9.u32;
    const double fadeSeconds = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    if (tag == kNone)
        return 1;
    const uint32_t settings = Load32(kSoundSystem);
    if (Load8(settings + 152) == 0 || Load8(settings + 153) == 0 || Load8(settings + 154) == 0)
        return what == kEnd ? 1 : 0;
    const uint32_t definition = TagData(tag);
    // Some are heard only once, however many things make them: then they get louder
    const bool isShared = (Load8(source + 3) & 0xF0) != 0 && (Load32(definition) & 128) != 0;
    if (isShared)
        whose = tag | 0x6000;

    // Is it there already?
    const auto Loop = [&](uint32_t which_) { return Load32(Load32(kLoopingSoundTable) + 68) + (which_ & 0xFFFF) * kLoopSize; };
    uint32_t sound = Call(ctx, base, playing_sound_find, tag, whose);
    bool isNew = false;
    if (sound != kNone)
    {
        if ((bits & 16) != 0 && what == kBegin)
            what = kGoOn;
        if (Load8(Loop(sound) + 94) == kEnd && what != kEnd)
        {
            Call(ctx, base, playing_sound_delete, sound);  // it was about to end: begins again
            sound = kNone;
        }
    }
    if (sound == kNone)
    {
        if ((ShiftBit(what) & 3) != 0 && (Load16(source) & 2) == 0)
        {
            sound = Call(ctx, base, looping_sound_new, tag, number, whose, which, more);
            isNew = true;
        }
        if (sound == kNone)
            return isNew ? 0 : 1;
    }
    const uint32_t loop = Loop(sound), place = loop + 16;
    Store16(loop + 2, number);
    if ((Load16(source) & 2) == 0)
        Call(ctx, base, memory_copy, place, source, 76u);
    if (((what == kEnd && Load8(loop + 94) == kEnd) || (Load8(loop + 92) & 8) != 0) && Load8(loop + 93) == 0)
    {
        Call(ctx, base, playing_sound_delete, sound);
        return 1;
    }

    const double zero = Real(kZero), one = Real(kOne);
    const auto Playing = [&](uint32_t handle) { return Load32(Load32(kPlayedSounds) + 68) + (handle & 0xFFFF) * kPlayingSize; };
    const auto FadeOut = [&](uint32_t why, uint32_t handle, double seconds) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, object_sounds_fade_out, why, 0u, handle);
    };
    const auto Crossfade = [&](uint32_t curve, uint32_t begins, uint32_t ends, double seconds) {
        ctx.f1.f64 = seconds;
        Call(ctx, base, sound_instances_crossfade, 1u, curve, 0u, begins, ends);
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(definition + 40)); ++i)
    {
        // {+0 what plays now, .., +8 its own seed, +12 the part that plays, +13 the part that is wanted, +14, +15 it fades out, +16 pitch,
        // +20 four numbers}
        const uint32_t track = loop + i * kTrackSize + 148, from = Load32(definition + 44) + i * kTrackDefinitionSize;
        const uint32_t seed = (Load32(definition) & (32 | 16)) != 0 ? track + 8 : kSeedForEffects, trackNumber = uint32_t(int32_t(int16_t(i)));
        const uint32_t trackBits = Load32(from + 4);
        const auto Play = [&](uint32_t part, uint32_t variant, uint32_t when) {
            return Call(ctx, base, sound_source_play_track, sound, part, variant, trackNumber, when, seed);
        };
        const auto Find = [&](uint32_t part, uint32_t variant) { return Call(ctx, base, sound_channel_find, sound, part, variant,
            trackNumber); };
        const auto SetPart = [&](uint32_t part) {
            Store8(track + 12, part);
            Store8(track + 13, part);
        };
        const auto IsOtherPart = [&] { return (ShiftBit(Signed8(Load8(track + 12))) & kOtherParts) != 0; };
        // Does this track have something for the other state at all?
        const bool hasOther = Load32(from + 116) != kNone || Load32(from + 80) != kNone || Load32(from + 96) != kNone
                              || Load32(from + 132) != kNone ||
                              (trackBits & (kOverlapsOther | kFadesOther)) != 0;
        const bool isOther = (bits & 1) != 0 && hasOther;
        if (isNew)
        {
            StoreFloat(track + 16, Real(loop + 20));
            Store8(track + 14, 0);
        }
        if (isNew || Load32(track) == kNone)
        {
            Store32(track, kNone);
            SetPart(isOther ? kToOther : kFirst);
        }

        const auto Begin = [&] {
            const uint32_t beginning = Load32(from + 32);
            if (beginning == kNone)
                return;
            const uint32_t ending = Find(Load32(from + 64), kNone);
            if ((trackBits & kCrossfades) == 0)
            {
                Store32(track, Play(beginning, kNone, 1));
                SetPart(kFirst);
                return;
            }
            Play(beginning, kNone, 0);
            if (ending != kNone)
            {
                // The end of the last time is still heard: gets quieter
                const uint32_t playing = Playing(ending);
                const double seconds = Real(from + 12);
                const uint32_t loudness = Call(ctx, base, sound_fade_is_audible, ending);
                Store32(playing + 180, loudness);
                Store8(playing + 178, 1);
                Store32(playing + 188, kNone);
                Store32(playing + 184, objects::TruncateToInt32(Single(seconds * Real(kTicksPerSecond))));
                Store16(playing + 4, Load16(playing + 4) | 128);
            }
            ctx.f1.f64 = Real(from + 12);
            Call(ctx, base, sounds_begin_fade, 1u, 1u, 0u, Load32(track));
            SetPart(kFirst);
        };

        // It goes on: does the track have to change to another part?
        const auto GoOn = [&] {
            uint32_t skips = trackBits & kCrossfades;  // parts that are only laid over the others
            if ((trackBits & kOverlapsEnd) != 0)
                skips |= 1 << kLast | 1 << kOtherLast;
            if ((trackBits & kOverlapsOther) != 0)
                skips |= 1 << kToOther | 1 << kFromOther;
            uint32_t wanted = kNone, passing = kNone;
            if (Load8(track + 12) == Load8(track + 13) || isOther != IsOtherPart())
            {
                const uint32_t following = isOther ? kNextOther : kNextUsual;
                uint32_t now = Signed8(Load8(track + 12)), next = Load32(following + now * 4);
                while (next != now)
                {
                    const uint32_t at = Load32(kPartPlaces + next * 4), part = at != kNone && from + at != 0 ? Load32(from + at + 12) : kNone;
                    if (part != kNone)
                    {
                        if ((ShiftBit(next) & skips) == 0)
                        {
                            wanted = part;
                            break;
                        }
                        passing = part;
                    }
                    now = next;
                    next = Load32(following + now * 4);
                }
                Store8(track + 13, next);
                if (passing != kNone)
                    Play(passing, kNone, 0);
            }
            if (wanted == kNone && isOther == IsOtherPart())
                return;

            if (const uint32_t now = Load32(track); now != kNone && !(what == kBegin && (trackBits & kCrossfades) != 0))
            {
                // From one state to the other: one gets louder while the other one gets quieter
                if (Load32(Playing(now) + 12) == wanted || isOther == IsOtherPart() || (trackBits & kOverlapsOther) == 0)
                    return;
                uint32_t next = kNone;
                if (wanted != kNone)
                {
                    next = Find(wanted, kNone);
                    if (next == kNone)
                        next = Play(wanted, kNone, 2);
                    if (next == kNone)
                        return;
                }
                Crossfade(3, next, Load32(track), Real(from + 136));
                Store32(track, next);
                SetPart(isOther ? kOtherMiddle : kMiddle);
                return;
            }
            if (wanted == kNone)
                return;
            // Which recording of it? That depends on the pitch
            const uint32_t recording = TagData(wanted), tables = Load32(kSoundTags);
            const auto Whole16 = [](uint32_t at) { return Single(double(Short(at))); };
            const uint32_t pitches = Load32(tables + 28) + uint32_t(Short(recording + 14)) * 20;
            const double usual = Whole16(Load32(tables + 16) + uint32_t(Short(recording + 12)) * 68 + 36), lowest = Whole16(pitches + 8);
            ctx.f1.f64 = Single(Single(Single(Whole16(pitches + 10) - lowest) * Real(track + 16) + usual) + lowest);
            const uint32_t variant = uint32_t(int32_t(int16_t(Call(ctx, base, sound_choose_pitch_range, recording, 0u, kNone))));
            uint32_t next = Find(wanted, variant);
            if (next == kNone)
                next = Play(wanted, variant, 2);
            if (next == kNone)
                return;
            if (what != kBegin)
                Crossfade(2, next, kNone, Real(kHalf));
            else if ((trackBits & kCrossfades) != 0)
                Crossfade(1, next, kNone, Real(from + 12));
            const uint32_t part = Load8(track + 13);
            Store32(track, next);
            Store8(track + 12, part);
        };

        const auto End = [&] {
            if (Load8(loop + 94) == kEnd)
            {
                // It ends already. With a time given, everything that still plays fades out
                if (fadeSeconds == zero)
                    return;
                const uint32_t cursor = frame.Address(40), now = Load32(track);
                Store32(cursor + 8, 0);
                Store32(cursor, now);
                Store32(cursor + 4, now);
                while (True(Call(ctx, base, looping_sound_chain_next, cursor)))
                {
                    if (Load32(cursor + 4) == kNone || Load8(track + 15) != 0 || Load32(track) == kNone)
                        continue;
                    Store8(track + 15, 1);
                    FadeOut(5, Load32(track), fadeSeconds);
                }
                return;
            }
            if (!(fadeSeconds == zero))
            {
                if (Load32(track) == kNone)
                    return;
                Store8(track + 15, 1);
                FadeOut(5, Load32(track), fadeSeconds);
                return;
            }
            // Plays the end of the state in which it is
            const bool wasOther = IsOtherPart(), endsOther = wasOther && ((trackBits & kFadesOther) != 0 || Load32(from + 96) != kNone);
            const bool overlaps = (trackBits & (endsOther ? kFadesOther : kOverlapsEnd)) != 0;
            const uint32_t ending = Load32(from + (endsOther ? 96 : 64)), endPart = endsOther ? kOtherLast : kLast;
            if (Load32(track) != kNone && (overlaps || ending == kNone))
            {
                if (!overlaps && (Load32(definition) & 2) != 0)
                    return;
                FadeOut(6, Load32(track), Real(from + (wasOther && (trackBits & kFadesOther) != 0 ? 140 : 16)));
            }
            if (ending == kNone)
                return;
            if (overlaps)
                Play(ending, kNone, 0);
            else if (Load32(track) == kNone)
            {
                Store32(track, Play(ending, kNone, 3));
                SetPart(endPart);
            }
            else if (const uint32_t playing = Playing(Load32(track)); Load16(playing + 176) != 0xFFFF)
            {
                Store8(track + 13, endPart);
                Store8(playing + 2, 3);
            }
        };
        if (what == kBegin)
            Begin();
        if (what != kEnd && (Load8(loop + 92) & 8) == 0)
            GoOn();
        else
            End();

        if (!isShared)
            continue;
        // How strongly it is heard from each of four directions: adds up all things that make this sound in the same tick
        const uint32_t strengths = track + 20;
        if (Load8(loop + 95) != Load8(Load32(kSoundSystem) + 160))
            for (uint32_t j = 0; j < 4; ++j)
                Store32(strengths + j * 4, 0);
        const uint32_t heard = Load32(from + Load32(kPartPlaces + Signed8(Load8(track + 12)) * 4) + 12);
        if (heard != kNone)
        {
            const uint32_t loudnessAt = frame.Address(8), distanceAt = frame.Address(12), way = frame.Address(56), shares = frame.Address(96);
            double reach;
            if ((Load16(place) & 8) != 0)
                reach = Real(place + 64);
            else
            {
                Call(ctx, base, sound_get_maximum_distance, heard);
                reach = ctx.f1.f64;
            }
            ctx.f1.f64 = zero;
            ctx.f2.f64 = reach;
            const uint32_t listener = Call(ctx, base, sound_find_nearest_listener, place, 0u, 0u, distanceAt);
            if (listener != kNone)
            {
                Call(ctx, base, sound_get_volume_for_listener, listener, place, heard, loudnessAt, distanceAt, way);
                Call(ctx, base, vector3d_normalize, way);
                Call(ctx, base, speakers_get_shares, way, shares, 1u, 4u);
                const double loudness = Real(loudnessAt);
                double sum = zero;
                for (uint32_t j = 0; j < 4; ++j)
                {
                    const double share = Single(Real(shares + j * 4) * loudness);
                    sum = Single(share * share + sum);
                }
                const double by = sum > one ? Single(one / sum) : one;
                for (uint32_t j = 0; j < 4; ++j)
                    StoreFloat(strengths + j * 4, Single(Single(Real(shares + j * 4) * by) * loudness + Real(strengths + j * 4)));
            }
        }
        Store16(loop + 2, Load16(loop + 2) & ~2u);
    }

    if (Load8(loop + 93) == 0)
    {
        // Nothing of it plays: goes away when nobody is near enough
        const double reach = (Load16(place) & 8) != 0 ? Real(place + 64) : Real(TagData(Load32(loop + 4)) + 16);
        ctx.f1.f64 = zero;
        ctx.f2.f64 = reach;
        if (Call(ctx, base, sound_find_nearest_listener, place, 0u, 0u, 0u) == kNone)
        {
            Call(ctx, base, playing_sound_delete, sound);
            return 0;
        }
    }
    Store8(loop + 92, (Load8(loop + 92) & 0xD8) | (bits & 7) | ((bits & 16) != 0 ? 32 : 0));
    Store8(loop + 94, what);
    Store8(loop + 95, Load8(Load32(kSoundSystem) + 160));
    return 0;
})

// Collects what the display shows for one player: how far away the target is, texts, names and colors, numbers that count up, and how much
// is left of things that they use.
//   In:  r3 display {.., +100 which one, +104 for which unit, .., +10312 what was hurt, +10316 for how long, +10320 since when, +10324
//        distance, +10328 height}; r4 which user; r5 what is known about them {.., +8 unit, +20 weapons (84 bytes each), ..}
//   Out: r3 which layout (0 to 7)
// (name unconfirmed)
H3_REPLACE_INT(82131118, chud_update_values, {
    constexpr uint32_t kDisplaySize = 10368, kCameraSize = 968, kStores = 680;
    constexpr uint32_t kRowSize = 520, kToMeters = 0x82000A4C, kNumberFormat = 0x82000C80, kFont = 6;
    constexpr uint32_t kMinusOne = 0x82032938, kTwo = 0x820242D8, kUpStep = 0x8203AA44, kDownStep = 0x82000A48, kTiny = 0x8202490C;
    constexpr uint32_t kShortPart = 0x82022838, kPerShortPart = 0x82032900;
    const uint32_t display = ctx.r3.u32, user = ctx.r4.u32, state = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 464);
    const uint32_t unit = Load32(state + 8), values = TlsSlot(ctx, tls::kChudUserData) + user * kDisplaySize + 3848, scratch = frame.Address(32);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), minusOne = Real(kMinusOne);

    // Another body than before: everything begins again
    bool isNew = false;
    if (Load32(display + 104) != unit)
    {
        if (const uint32_t settings = Load32(kDisplaySettings); settings != 0 && user <= 3)
        {
            const uint32_t which = Call(ctx, base, output_user_find_state_entry, user), row = Load32(settings + 4) + which * kRowSize;
            Call(ctx, base, object_update_attached_sounds, user, 0u, row + 128, display + 10332, display + 10364);
        }
        Call(ctx, base, player_display_reset, display);
        Call(ctx, base, piece_store_reset, TlsSlot(ctx, kStores + Load32(display + 100) * 4));
        Store32(display + 104, unit);
        isNew = true;
        Store8(state + 1153, 1);
    }

    // For how many seconds has a number stayed the same or gone down?
    {
        const uint32_t numberAt = display + 10312, secondsAt = display + 10316, sinceAt = display + 10320;
        const auto Clock = [&] { return TlsSlot(ctx, kGameTime); };
        const auto SetSince = [&] { Store32(sinceAt, Load32(Clock() + 12)); };
        const auto AddSeconds = [&](uint32_t before) {
            const double ticks = ToReal(Load32(Clock() + 12) - Load32(sinceAt));
            Store32(secondsAt, objects::TruncateToInt32(Single(ticks * Real(Clock() + 8) + ToReal(before))));
        };
        if (Load32(state + 8) == kNone)
        {
            StoreFloat(numberAt, zero);
            Store32(secondsAt, kNone);
            SetSince();
        }
        else if (const double now = Real(state + 1076), before = Real(numberAt); before > now)
        {
            const uint32_t seconds = Load32(secondsAt);
            if (seconds > 1)
                SetSince();
            if (Single(ToReal(Load32(Clock() + 12) - Load32(sinceAt)) * Real(Clock() + 8)) < half)
                Store32(secondsAt, 0);
            else
            {
                StoreFloat(numberAt, now);
                AddSeconds(seconds);
                SetSince();
            }
        }
        else
        {
            StoreFloat(numberAt, now);
            if (before < now)
                Store32(secondsAt, kNone);
            else if (int32_t(Load32(secondsAt)) > 0)
                AddSeconds(Load32(secondsAt));
            SetSince();
        }
    }

    // How far away is the target, and how much higher? In meters
    if (const uint32_t target = Load32(state + 1148); Load32(state + 8) != kNone && Load32(state + 1104) != kNone && target != kNone)
    {
        const uint32_t place = frame.Address(48);
        const Vector eye = ReadVector(TlsSlot(ctx, tls::kObservers) + user * kCameraSize + 272);
        Call(ctx, base, object_get_origin, target, place);
        const Vector there = ReadVector(place);
        const double x = Single(eye.x - there.x), y = Single(eye.y - there.y), z = Single(eye.z - there.z), toMeters = Real(kToMeters);
        StoreFloat(display + 10328, Single(Single(there.z - eye.z) * toMeters));
        StoreFloat(display + 10324, Single(Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z))))) * toMeters));
    }
    if (Load32(state + 8) != kNone)
    {
        // How the picture is bent: that depends on what they do
        const uint32_t which = Call(ctx, base, output_user_find_state_entry, user), row = Load32(Load32(kDisplaySettings) + 4) + which * kRowSize;
        const bool isFree = Load32(state + 272) == kNone && Load32(state + 356) == kNone && Load32(state + 528) == kNone;
        StoreFloat(values + 1032, Real(row + (Load8(state + 1101) != 0 ? 496 : isFree ? 492 : 500)));
        StoreFloat(values + 1036, Load32(state + 1144) != kNone ? Real(row + 504) : zero);
    }

    // Up to ten numbers of a list, and what belongs to them
    for (uint32_t i = 0; i < 12; ++i)
        StoreFloat(values + 1768 + i * 4, i < 10 && int32_t(Load32(state + 1696)) > int32_t(i) ? Real(state + 1716 + i * 4) : minusOne);
    StoreFloat(values + 1816, Load8(state + 1712) != 0 ? Real(state + 1708) : Real(kTwo));
    StoreFloat(values + 1824, Real(state + 1704));
    StoreFloat(values + 1820, Real(state + 1700));
    StoreFloat(values + 1828, minusOne);

    // Texts
    const auto CopyText = [](uint32_t to, uint32_t from, uint32_t most) {
        for (uint32_t i = 0; i < most; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (most - 1) * 2, 0);
    };
    CopyText(values + 1040, state + 1226, 20);
    CopyText(values + 1080, state + 1380, 32);
    CopyText(values + 1144, state + 1306, 32);
    CopyText(values + 1208, state + 1160, 32);
    Store32(values + 1276, Load32(state + 1272));
    Store32(values + 1280, Load32(state + 1284));
    Store32(values + 1284, Load32(state + 1376));

    // Something that appears and vanishes smoothly
    const bool isShown = Load8(state + 1296) != 0;
    if (Load8(values + 1292) != 0)
    {
        const double share = Single((isShown ? Real(kUpStep) : Real(kDownStep)) + Real(values + 1288));
        StoreFloat(values + 1288, share > zero ? (share < one ? share : one) : zero);
    }
    else
    {
        Store8(values + 1292, 1);
        StoreFloat(values + 1288, isShown ? one : zero);
    }

    // How wide is the wider one of two numbers, as a text?
    Store32(values + 1272, 0);
    const auto Measure = [&](uint32_t number) {
        const uint32_t text = frame.Address(64);
        Call(ctx, base, wide_text_print, text, 128u, kNumberFormat, number);
        Call(ctx, base, menu_text_get_height, kFont, text);
        const double width = Single(ctx.f1.f64), before = ToReal(Load32(values + 1272));
        Store32(values + 1272, objects::TruncateToInt32(before > width ? before : width));
    };
    if (Load8(state + 1267) != 0)
        Measure(Load32(state + 1276));
    if (Load8(state + 1280) != 0)
        Measure(Load32(state + 1288));

    // Four names (four letters) with their colors
    const uint32_t names = state + 1596;
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store32(values + 1664, Load32(names));
        for (uint32_t j = 0; j < 4; ++j)
            Store16(values + 1732 + i * 8 + j * 2, Load16(names + 24 + i * 8 + j * 2));
        const uint32_t color = values + 1668 + i * 16;
        StoreFloat(color, one);
        Copy(color + 4, Call(ctx, base, game_globals_get_color, scratch, uint32_t(int32_t(Short(names + 56 + i * 2)))), 12);
    }

    // The original works out a share that goes up and down here, but then it takes that of the camera
    StoreFloat(values + 1296, Real(TlsSlot(ctx, tls::kObservers) + user * kCameraSize + 364));
    const uint32_t switches = TlsSlot(ctx, tls::kChudGlobalData) + 324;
    Store8(values + 1300, 0);
    if (True(Call(ctx, base, chud_part_is_shown, switches, 8u)) && !True(Call(ctx, base, chud_part_is_shown, switches, 7u)))
        Store8(values + 1300, 1);

    // How much is left of a piece of equipment that they use. It appears fast and vanishes fast
    if (unit != kNone)
    {
        const uint32_t equipment = Load32(Data(ctx, unit) + 640);
        StoreFloat(values + 1764, zero);
        if (equipment != kNone && Load32(TagData(Load32(Data(ctx, equipment))) + 536) != 0)
        {
            Call(ctx, base, object_get_timer_fraction_remaining, equipment);
            const double left = ctx.f1.f64, shortPart = Real(kShortPart), used = Single(one - left);
            if (left > Real(kTiny))
            {
                double share = one;
                if (left < shortPart)
                    share = -Single(Single(shortPart - left) * Real(kPerShortPart) - one);
                else if (used < shortPart)
                    share = Single(Single(shortPart - used) * Real(kPerShortPart));
                StoreFloat(values + 1764, share);
            }
        }
    }

    // The first weapon that has found something to aim at, and where that is
    bool hasFound = false;
    for (const uint32_t i : {0u, 1u, 3u, 4u})
    {
        const uint32_t weapon = state + 20 + i * 84;
        if (Load32(weapon) == kNone || (Load8(weapon + 64) == 0 && Load8(weapon + 63) == 0))
            continue;
        Copy(values + 1304, weapon + 72, 12);
        hasFound = true;
        break;
    }
    Store8(values + 1301, hasFound ? 1 : 0);

    // Two weapons at the same time
    const bool hasTwo = Load32(state + 24) != kNone && Load32(state + 192) != kNone;
    if (!isNew)
        isNew = !hasTwo || Load32(state + 1104) != kNone || Load8(display + 109) == 0;
    Store8(state + 1152, isNew ? 1 : 0);
    Store8(display + 109, hasTwo ? 1 : 0);
    if (const int32_t ticks = int32_t(Load32(values + 516)); ticks > 0)
        Store32(values + 516, uint32_t(ticks - 1));
    const uint32_t layout = Call(ctx, base, chud_get_aspect_layout, user);
    Store32(values + 1832, layout);
    return layout;
})
