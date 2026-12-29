// Several functions of the simulation: spreading work over many ticks, how exactly a light is drawn, moving the mouths of
// those who speak, and numbers that an object gives to its effects.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820D1230, point_segment_distance_squared);
H3_GAME_FUNCTION(820D5E80, bit_iterator_next);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);
H3_GAME_FUNCTION(820F8500, sound_class_get);
H3_GAME_FUNCTION(82119DE8, bit_set_lowest);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(8219E8C8, vector3d_normalize_in_place);
H3_GAME_FUNCTION(821F66E0, sound_permutation_envelope_get);
H3_GAME_FUNCTION(821FFD40, sound_speaker_animate);
H3_GAME_FUNCTION(822001F8, biped_face_set_sound);
H3_GAME_FUNCTION(8223DFF8, sound_permutation_get_duration);
H3_GAME_FUNCTION(82330758, update_phase_choose);
H3_GAME_FUNCTION(82372970, scout_get_steering);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;

    constexpr uint32_t kRealTenth = 0x82022DBC, kRealFive = 0x82024264, kRealTen = 0x82022850, kRealThousandth = 0x8203AA78;
    constexpr uint32_t kMinusHalf = 0x820254E4;
    constexpr uint32_t kFadeBegins = 0x82022518, kFourFifths = 0x82022510;    // 0.3 and 0.8
    constexpr uint32_t kMostClosing = 0x820009EC, kMostOpening = 0x82022518;  // how far a mouth moves in one tick: -0.3 and 0.3
    constexpr uint32_t kPicturesPerSecond = 0x8202AF7C;                       // 30.0

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the original did
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Plans work that has to be done only every few ticks. It looks for the ticks in which there is the least to do.
//   In:  r3 for what; r4 every how many ticks, 30 at most; f1 how much work it is
//   Out: r3 = in which tick to do it, or NONE when it has to be done in each
// (name unconfirmed)
H3_REPLACE_INT(820F1968, schedule_work_set, {
    const uint32_t key = ctx.r3.u32, every = ctx.r4.u32;
    // The plan: 32 places of 16 bytes {how much work, +4 for what, +8 when it was planned, +12 in which tick, +14 every how many}, how much there
    // is to do in each of 30 ticks, and one bit for each place that is used
    constexpr int32_t kTicks = 30;
    constexpr uint32_t kPlaceBytes = 16, kLoads = 512, kUsed = 632, kPlaces = 32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double cost = ctx.f1.f64;
    const int32_t period = std::min(int32_t(every), kTicks);
    // What is done in every tick needs no plan
    if (period <= 1)
        return kNone;
    // Is it planned already? Look at each place that is used, until one has this key
    const uint32_t plans = TlsSlot(ctx, tls::kObjectSchedule), usedPlaces = frame.Address(0);
    Store32(usedPlaces, 0);
    Store32(usedPlaces + 4, Load32(plans + kUsed));
    uint32_t place = Call(ctx, base, bit_iterator_next, usedPlaces);
    while (place != kNone && Load32(plans + place * kPlaceBytes + 4) != key)
        place = Call(ctx, base, bit_iterator_next, usedPlaces);
    if (place == kNone)
    {
        // No: take the first free place
        const uint32_t freePlaces = frame.Address(0);
        Store32(freePlaces, ~Load32(plans + kUsed));
        place = Call(ctx, base, bit_set_lowest, freePlaces, kPlaces);
        if (place == kNone)
            return kNone;
        const uint32_t used = plans + kUsed + uint32_t(int32_t(place) >> 5) * 4;
        Store32(used, Load32(used) | 1u << place % 32);
        Store32(plans + place * kPlaceBytes + 4, key);
        Store16(plans + place * kPlaceBytes + 12, kNone);
    }
    const uint32_t plan = plans + place * kPlaceBytes;
    const int32_t before = Short(plan + 12), tick = int32_t(Call(ctx, base, update_phase_choose, uint32_t(before), uint32_t(period)));
    // It moves: take its work out of the old ticks, and put it into the new ones
    const auto AddWork = [&](int32_t first, double work) {
        for (int32_t i = first; i < kTicks; i += period)
            StoreFloat(plans + kLoads + uint32_t(i) * 4, Single(Real(plans + kLoads + uint32_t(i) * 4) + work));
    };
    if (before != -1)
        AddWork(before, -cost);
    AddWork(tick, cost);
    Store16(plan + 12, uint32_t(tick));
    StoreFloat(plan, cost);
    Store16(plan + 14, uint32_t(period));
    Store32(plan + 8, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
    return uint32_t(tick);
})

// Works out how strongly a light is still drawn: when it looks small on the screen, it is faded out.
//   In:  r3 light {+4 its definition, +36 position, +48 radius}; r4 which player's view; r5 camera {+40 position}; f1 how much the camera
//          zooms
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(82334280, light_detail_update, {
    const uint32_t lightId = ctx.r3.u32, view = ctx.r4.u32, camera = ctx.r5.u32;
    // Tables with one number for each kind of light: how strong it is far away and near, and how quickly that changes with its size
    constexpr uint32_t kNear = 0x82029FE4, kFar = 0x8202A014, kCurve = 0x8202A044;
    constexpr uint32_t kLightBytes = 228, kMemoryBytes = 24, kViews = 4;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const double zoom = ctx.f1.f64;
    // The light, and what is remembered for drawing it {.., +4 of which light, +8 how strong, +12 the same for fading, +16 two bytes for each view}
    const uint32_t light = TlsElement(ctx, tls::kLights, lightId, kLightBytes),
                   memory = TlsSlot(ctx, tls::kLightData) + (lightId & 0xFFFF) * kMemoryBytes;
    const uint32_t definition = TagData(Load32(light + 4));
    if (Load32(memory + 4) != lightId)
    {
        // The place belonged to another light: begin anew
        StoreFloat(memory + 8, Real(kOne));
        Store32(memory, Load32(kLightFrame) - 1);
        for (uint32_t i = 0; i < kViews; i++)
        {
            Store8(memory + 16 + i * 2, 255);
            Store8(memory + 17 + i * 2, 0);
        }
        Store32(memory + 4, lightId);
    }
    // How far is it from the camera? By Pythagoras
    const double x = Single(Real(light + 36) - Real(camera + 40)), y = Single(Real(light + 40) - Real(camera + 44)),
                 z = Single(Real(light + 44) - Real(camera + 48));
    const double distance = std::max(Real(kRealTenth), Single(std::sqrt(Sum(y, y, z, z, x, x))));
    // How large does it look? 0 to 1. Bend that with a curve from the definition, and blend between "far" and "near" with it
    ctx.f1.f64 = ClampToUnit(Single(Real(light + 48) / Single(distance * zoom)));
    ctx.f2.f64 = Real(kCurve + Signed8(Load8(definition + 130)) * 4);
    Call(ctx, base, game_pow);
    const double part = Single(ctx.f1.f64), rest = Single(Real(kOne) - part);
    const double strength =
        Single(Real(kFar + Signed8(Load8(definition + 129)) * 4) * rest + Single(Real(kNear + Signed8(Load8(definition + 128)) * 4) * part));
    StoreFloat(memory + 8, strength);
    // It fades between 0.3 and 0.5
    StoreFloat(memory + 12, ClampToUnit(Single(Single(strength - Real(kFadeBegins)) * Real(kRealFive))));
    // It is hidden in this view: weaker
    if (Load8(memory + 17 + view * 2) != 0)
        StoreFloat(memory + 8, Single(Real(memory + 8) * Real(kFourFifths)));
    return ctx.r3.u32;
})

// Whether a point is in a cylinder: near enough to its axis, and not above or below it.
//   In:  r3 point; r4 matrix {+28 the axis' direction, +40 middle}; r7 where to put how far from the axis, or 0; f1 radius; f2 height
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822B1EF8, cylinder_test_point, {
    const uint32_t point = ctx.r3.u32, matrix = ctx.r4.u32, distanceAt = ctx.r7.u32;

    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const double radius = ctx.f1.f64, height = ctx.f2.f64;
    // It has no size
    if (!(radius > Real(kAlmostNothing)) || !(height > Real(kAlmostNothing)))
        return 0;
    // The axis' direction, 1 long
    const uint32_t axis = frame.Address(0), begin = frame.Address(16);
    Copy(begin, matrix + 28, 12);
    Copy(axis, Call(ctx, base, vector3d_normalize_in_place, begin), 12);
    // How far is the point from the middle, along the axis? Not more than half of the height
    const auto Along = [&](uint32_t place) { return Sum(Real(place + 8), Real(axis + 8), Real(place + 4), Real(axis + 4), Real(place), Real(axis)); };
    if (ppc::Abs(Single(Along(point) - Along(matrix + 40))) > height * 0.5)
        return 0;
    // The axis as a line: as long as the height, and it begins half of that below the middle
    Copy(axis, matrix + 28, 12);
    Call(ctx, base, vector3d_normalize_in_place, axis);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(axis + i, Single(Real(axis + i) * height));
    StoreFloat(begin, Real(kZero));
    StoreFloat(begin + 4, Real(kZero));
    StoreFloat(begin + 8, Single(height * Real(kMinusHalf)));
    Call(ctx, base, matrix4x3_transform_point, matrix, begin, begin);
    // How far is the point from it? Compare the squares: that saves a square root
    Call(ctx, base, point_segment_distance_squared, point, begin, axis);
    const double squared = ctx.f1.f64;
    if (squared > Single(radius * radius))
        return 0;
    if (distanceAt != 0)
        StoreFloat(distanceAt, Single(std::sqrt(squared)));
    return 1;
})

// Moves the mouth and face of a character that speaks, so that they fit the sound.
//   In:  r3 character; r4 sound; r5 and r6 which version of it; f1 for how many seconds it has been playing
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821FFD40, sound_speaker_animate, {
    const uint32_t speaker = ctx.r3.u32, sound = ctx.r4.u32, range = ctx.r5.u32, version = ctx.r6.u32;
    constexpr uint32_t kHasNoMouth = 0x100, kIsSpeech = 2, kMouthBytes = 12, kRangeBytes = 12, kVersionBytes = 16, kUnits = 0x1003;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const double seconds = ctx.f1.f64;
    const uint32_t definition = TagData(sound);
    if ((Load16(definition) & kHasNoMouth) != 0)
        return speaker;
    // The kind of sound has to be speech, and somebody has to have worked out how the mouth moves
    const uint32_t soundClass = Call(ctx, base, sound_class_get, Signed8(Load8(definition + 2))), mouth = SignedShort(definition + 18);
    if ((Load16(soundClass + 8) & kIsSpeech) == 0 || mouth == kNone)
        return soundClass;
    const uint32_t sounds = Load32(kSoundTags), mouths = Load32(sounds + 176) + mouth * kMouthBytes;
    if (mouths == 0 || int32_t(Load32(mouths)) <= 0)
        return soundClass;
    const uint32_t pitchRange = Load32(sounds + 64) + (SignedShort(definition + 6) + range) * kRangeBytes;
    if (Load8(TlsSlot(ctx, tls::kLoopingSounds) + 41) != 0 && Call(ctx, base, object_try_and_get_and_verify_type, speaker, kUnits) != 0)
    {
        // How long, in pictures of a mouth? 30 a second, plus a half to round to the nearest. The original leaves it on the stack; so do we
        const uint32_t unit = Data(ctx, speaker), picture = ToWhole(Single(seconds * Real(kPicturesPerSecond) + Real(kHalf)));
        Store32(frame.Address(0), picture);
        // Open or close the mouth, but only a bit at a time
        const double before = Real(unit + 592);
        Call(ctx, base, sound_permutation_envelope_get, sound, Signed16(range), Signed16(version), Signed16(picture));
        const double change = Single(ctx.f1.f64 - before);
        StoreFloat(unit + 592, Single(before + std::max(Real(kMostClosing), std::min(change, Real(kMostOpening)))));
    }
    // Then the same for the face as a whole. The first version's number has 20 bits, with a sign
    const uint32_t first = uint32_t(int32_t(Load32(pitchRange + 8) << 12) >> 12);
    ctx.f1.f64 = seconds;
    return Call(ctx, base, biped_face_set_sound, speaker, sound, Load32(sounds + 76) + (first + version) * kVersionBytes);
})

// Gives a number that a vehicle or the like exports under a name, so that effects and shaders can use it.
//   In:  r3 state {where the engine was at first, +4 its power, +8 a scale, +16 hovering, +20 gear}; r4 object; r5 name; r6 where to put it
//   Out: r3 = 1, or 0 when it doesn't know the name
// (name unconfirmed)
H3_REPLACE_INT(823727B8, plane_get_function_value, {
    const uint32_t state = ctx.r3.u32, object = ctx.r4.u32, name = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, object), definition = TagData(Load32(data)), engine = Load32(definition + 824);
    switch (name)
    {
    case names::kEnginePower:
        StoreFloat(out, Real(state + 4));
        return 1;
    case names::kHover:
        StoreFloat(out, Real(state + 16));
        return 1;
    case names::kGearPosition:
        StoreFloat(out, Real(state + 20));
        return 1;
    case names::kAntiGravityStrength:
        if (Load32(definition + 64) != kNone)
            StoreFloat(out, Real(data + 1108));
        return 1;
    case names::kWingtipContrail:
        // How strongly does it boost? Times the scale that the definition gives
        Call(ctx, base, unit_get_boost, object);
        StoreFloat(out, Single(ctx.f1.f64 * Real(state + 8)));
        return 1;
    case names::kAntiGravityEnginePosition:
        // How far has a part turned that goes round all the time? {+60 and +64 how fast, least and most}
        if (Single(Real(engine + 64) - Real(engine + 60)) > Real(kRealThousandth))
        {
            // The original asks for the steering, too, but doesn't use it. Then it writes the time over it; so do we
            const uint32_t steering = frame.Address(0);
            Call(ctx, base, scout_get_steering, object, steering);
            const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals), ticks = Load32(clock + 12);
            Store64(steering, uint64_t(int64_t(int32_t(ticks))));
            // Time times speed, and where it was at first. After a whole turn it begins again: only keep what is behind the point (the original
            // does that twice)
            double turned = Single(Single(ToReal(ticks) * Real(clock + 8)) * Real(engine + 60) + Real(state));
            for (uint32_t i = 0; i < 2; i++)
            {
                ctx.f1.f64 = turned;
                ctx.f2.f64 = 1.0;
                Call(ctx, base, game_fmod);
                turned = Single(ctx.f1.f64);
            }
            StoreFloat(out, turned);
        }
        return 1;
    default:
        return 0;
    }
})

// Moves the mouths of all who speak now, 32 at most, and lets go of those who are done.
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(821FF568, sound_speakers_update, {
    constexpr uint32_t kSpeakers = 32, kSpeakerBytes = 16, kUnits = 0x1003;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    for (uint32_t i = 0; i < kSpeakers; i++)
    {
        // {sound, +4 since when, +8 who, +12 and +13 which version, +14 this place is used}
        const uint32_t entry = TlsSlot(ctx, tls::kScriptedSounds) + i * kSpeakerBytes;
        if (Load8(entry + 14) == 0)
            continue;
        // Does the speaker still exist?
        bool isOver = true;
        if (Call(ctx, base, object_try_and_get_and_verify_type, Load32(entry + 8), kUnits) != 0)
        {
            // Since when do they speak, and how long is it?
            const uint32_t clock = TlsSlot(ctx, tls::kGameTimeGlobals), ticks = Load32(clock + 12) - Load32(entry + 4);
            const double seconds = Single(ToReal(ticks) * Real(clock + 8));
            Store64(frame.Address(0), uint64_t(int64_t(int32_t(ticks))));  // the original leaves it here; so do we
            Call(ctx, base, sound_permutation_get_duration, Load32(entry), entry + 12);
            const double length = ctx.f1.f64;
            ctx.f1.f64 = seconds;
            Call(ctx, base, sound_speaker_animate, Load32(entry + 8), Load32(entry), Signed8(Load8(entry + 12)), Signed8(Load8(entry + 13)));
            // Ten more ticks, then it is over
            isOver = seconds > Single(Real(clock + 8) * Real(kRealTen) + length);
        }
        if (isOver)
        {
            Store8(entry + 14, 0);
            Store32(entry + 8, kNone);
        }
    }
    return ctx.r3.u32;
})
