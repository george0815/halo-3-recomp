// Larger functions from many places: evening out how loud sounds are, faces that speak, poses from blended animations, the light of a round
// lamp, and unpacking data.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820800C8, large_memset);
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(820E20F8, animation_movement_open);
H3_GAME_FUNCTION(820E2220, animation_movement_has_data);
H3_GAME_FUNCTION(820F0868, animation_fixed_to_real);
H3_GAME_FUNCTION(8215B4A0, drawn_thing_needs_sorting);
H3_GAME_FUNCTION(821624A0, sh_eval_directional_light);
H3_GAME_FUNCTION(821B6FA8, bit_count);
H3_GAME_FUNCTION(822F8FD8, scaled_numbers_set);
H3_GAME_FUNCTION(822F9AB8, sample_gains_get);
H3_GAME_FUNCTION(822F9D08, sound_loudness_make_curve);
H3_GAME_FUNCTION(822FBD90, animation_frames_play);
H3_GAME_FUNCTION(822FD070, animation_node_mask_or_planes);
H3_GAME_FUNCTION(822FD580, face_shapes_get);
H3_GAME_FUNCTION(822FDB00, animation_channel_play);
H3_GAME_FUNCTION(822FE548, node_mask_and);
H3_GAME_FUNCTION(82300760, sh_disc_light_make);
H3_GAME_FUNCTION(82300828, sh_basis_for_direction);
H3_GAME_FUNCTION(82307A60, node_mask_is_empty);
H3_GAME_FUNCTION(82307AE8, node_masks_and);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(82314AE8, unpack_get_more_bits);
H3_GAME_FUNCTION(82314BB0, inflate_bits_read);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kTwo = 0x820242D8, kThree = 0x820242D4, kMinusOne = 0x82032938;
    constexpr uint32_t kPerWeight = 0x82000D68;  // 1 / 127: weights are stored as whole numbers from 0 to 127

    // Keeps a number between two others. A number that isn't one (NaN) becomes the lowest, as in the original
    double Clamp(double value, double lowest, double highest)
    {
        if (!(value > lowest))
            return lowest;
        return value < highest ? value : highest;
    }

    // Goes through the nodes (bones) that an animation moves, in order. Only those have numbers stored in it, one after another
    //   has, wanted: a bit for each node; words: how many words of 32 bits to go through
    //   copy(node, which of the stored ones, whether all nodes since the last gap in `has` were wanted, too)
    template <typename Copy>
    void ForEachStoredNode(uint32_t has, uint32_t wanted, uint32_t words, Copy copy)
    {
        uint32_t stored = 0;
        for (uint32_t word = 0; word < words; ++word)
        {
            const uint32_t hasBits = Load32(has + word * 4), wantedBits = Load32(wanted + word * 4);
            bool allSoFar = true;
            for (uint32_t bit = 0; bit < 32; ++bit)
            {
                if ((hasBits >> bit & 1) == 0)
                {
                    allSoFar = true;
                    continue;
                }
                if ((wantedBits >> bit & 1) != 0)
                    copy(word * 32 + bit, stored, allSoFar);
                else
                    allSoFar = false;
                ++stored;
            }
        }
    }
}

// Evens out 256 numbers of a sound (samples): what is too loud gets quieter, but without a jump, because the average of the last 256
// decides.
//   In:  r3 what is kept between calls {+1176 the curve, +1192 and +1240 two filters, +1288 the last 256 loudnesses, +2312 which is the
//        newest, +2316 their sum; +2320, +3344 and +3348 the same for the result}; r4 the samples, which are changed; r6 the settings,
//        packed without gaps {+0 1: don't change them, +1 how much louder in the end, +5 1: first bring all to one loudness, +6 which, +10
//        use the curve, +11, +15, +19 the curve's numbers, +32 and +36 the first filter's height and width, +41 and +45 the second's}; r7
//        1: begin again
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822F9260, sound_even_out_loudness, {
    constexpr uint32_t kSamples = 256, kBytes = kSamples * 4;
    constexpr uint32_t kPi = 0x82058710, kMinusTwo = 0x82000ABC, kMinusHalf = 0x820254E4, kPerSample = 0x82000A7C;  // the last: 1 / 256
    const uint32_t state = ctx.r3.u32, samples = ctx.r4.u32, settings = ctx.r6.u32, restart = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 3232);
    const uint32_t averages = frame.Address(32), gains = frame.Address(1056), evened = frame.Address(2080);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);

    if (True(restart))
    {
        // Forget the old samples, and work out the numbers of the curve and of the two filters
        Call(ctx, base, large_memset, state + 1288, 0u, kBytes);
        StoreFloat(state + 2316, zero);
        ctx.f1.f64 = Real(settings + 11);
        ctx.f2.f64 = Real(settings + 15);
        ctx.f3.f64 = Real(settings + 19);
        Call(ctx, base, sound_loudness_make_curve, state);

        const auto Sine = [&](double angle) {
            ctx.f1.f64 = angle;
            Call(ctx, base, math_sine);
            return Single(ctx.f1.f64);
        };
        const auto Cosine = [&](double angle) {
            ctx.f1.f64 = angle;
            Call(ctx, base, math_cosine);
            return Single(ctx.f1.f64);
        };
        // A filter is made of six numbers: three for its own last results, three for the samples
        const auto SetFilter = [&](uint32_t filter, double a0, double a1, double a2, double b0, double b1, double b2) {
            ctx.f1.f64 = a0;
            ctx.f2.f64 = a1;
            ctx.f3.f64 = a2;
            ctx.f4.f64 = b0;
            ctx.f5.f64 = b1;
            ctx.f6.f64 = b2;
            Call(ctx, base, scaled_numbers_set, filter);
        };
        {
            // Lets only low sounds through
            const double angle = Single(Real(settings + 32) * Real(kPi)), width = Real(settings + 36);
            const double sine = Sine(angle), cosine = Cosine(angle);
            const double rest = Single(one - cosine), alpha = Single(sine / Single(width * Real(kTwo)));
            SetFilter(state + 1192, Single(alpha + one), Single(cosine * Real(kMinusTwo)), Single(one - alpha), Single(rest * half), rest,
                      Single(rest * half));
        }
        {
            // Lets only sounds near one height through
            const double angle = Single(Real(settings + 41) * Real(kPi)), width = Real(settings + 45);
            const double sine = Sine(angle), cosine = Cosine(angle);
            const double alpha = Single(sine / Single(width * Real(kTwo)));
            SetFilter(state + 1240, Single(alpha + one), Single(cosine * Real(kMinusTwo)), Single(one - alpha), Single(sine * half), zero,
                      Single(sine * Real(kMinusHalf)));
        }
    }

    // Adds a loudness to a list of the last 256 {.., +1024 which is the newest}, takes the oldest away, and gives the average
    const auto AddToAverage = [&](uint32_t last, uint32_t sumAt, double sample) {
        const double loudness = std::fabs(sample);
        const uint32_t next = (Load32(last + kBytes) + 1) & (kSamples - 1), oldest = last + next * 4;
        StoreFloat(sumAt, Single(Single(Real(sumAt) + loudness) - Real(oldest)));
        Store32(last + kBytes, next);
        StoreFloat(oldest, loudness);
        return Single(Real(sumAt) * Real(kPerSample));
    };
    uint32_t result = Call(ctx, base, memory_fill, averages, 0u, kBytes);
    for (uint32_t i = 0; i < kBytes; i += 4)
        StoreFloat(averages + i, AddToAverage(state + 1288, state + 2316, Real(samples + i)));

    if (Load8(settings) != 0)
        return result;
    if (Load8(settings + 10) != 0)
    {
        // What the curve looks at: the samples, or what they would be if all had the same loudness
        Call(ctx, base, memory_fill, evened, 0u, kBytes);
        const bool toOneLoudness = Load8(settings + 5) != 0;
        for (uint32_t i = 0; i < kBytes; i += 4)
        {
            double sample = Real(samples + i);
            if (toOneLoudness)
                sample = Single(Single(Real(settings + 6) / Single(Real(averages + i) + Real(kAlmostNothing))) * sample);
            StoreFloat(evened + i, sample);
        }
        Call(ctx, base, memory_fill, gains, 0u, kBytes);
        result = Call(ctx, base, sample_gains_get, state, evened, gains, settings);
        for (uint32_t i = 0; i < kBytes; i += 4)
        {
            const double quieter = Single(Real(gains + i) * Real(samples + i));
            StoreFloat(samples + i, quieter);
            // The curve makes everything quieter. Give back as much as the average has lost
            const double average = AddToAverage(state + 2320, state + 3348, quieter);
            double lost = zero;
            if (average != zero)
                lost = Single(Single(Real(averages + i) - average) / average);
            StoreFloat(samples + i, Single(Single(lost + one) * quieter));
        }
    }
    for (uint32_t i = 0; i < kBytes; i += 4)
        StoreFloat(samples + i, Single(Single(Real(settings + 1) + one) * Real(samples + i)));
    return result;
})

// Works out the shape of a speaking face at a moment of a line of dialogue. The game has a list of times for each line, and for each time
// up to three shapes (of the mouth for example) with their strengths.
//   In:  r3 the animation channel {.., +64 the sound's tag, +68 which line in it, +72 the time}; r4 where to put how strong each of the 34
//        shapes is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FD580, face_shapes_get, {
    constexpr uint32_t kDelay = 0x82022DBC, kPerSecond = 0x820336F0;  // the mouth is 0.1 seconds early; times are in 1/1000 seconds
    constexpr uint32_t kHasShapes = 1, kKeySize = 8, kShapeCount = 34, kPerKey = 3;
    constexpr uint32_t kFoundResult = 0x820242D4;
    const uint32_t channel = ctx.r3.u32, shapes = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto NoFace = [&] { return Call(ctx, base, memory_fill, shapes, 0u, kShapeCount * 4); };

    const uint32_t sound = Load32(channel + 64), line = Load32(channel + 68);
    if (sound == kNone || line == kNone)
        return NoFace();
    Call(ctx, base, large_memset, shapes, 0u, kShapeCount * 4);
    const uint32_t file = Load32(Load32(kSoundTags) + 176) + uint32_t(Short(TagData(sound) + 18)) * 12;
    const uint32_t entry = Load32(Load32(file + 4) + 36) + line * 12;
    if (entry == 0 || Load32(entry) != kHasShapes)
        return NoFace();
    const uint32_t list = Load32(entry + 4);  // {.., +28 how many times, +32 the times}
    if (list == 0)
        return NoFace();
    const int32_t count = int32_t(Load32(list + 28));
    if (count <= 0)
        return NoFace();

    // Between which two times are we? Each one is {time, +2 three shapes, +5 how strong each is}
    const int32_t now = int16_t(ppc::Fctiwz(Single(Single(Real(channel + 72) + Real(kDelay)) * Real(kPerSecond))));
    const uint32_t keys = Load32(list + 32);
    int32_t index = 0;
    while (index < count - 1 && !(Short(keys + uint32_t(index) * kKeySize) <= now && now <= Short(keys + uint32_t(index + 1) * kKeySize)))
        ++index;
    if (index >= count - 1)
        return kFoundResult;  // none of them: all shapes stay at 0
    const uint32_t before = keys + uint32_t(index) * kKeySize, after = before + kKeySize;

    // What changes from the one to the other: shapes that are in both change their strength, the others appear or disappear
    struct Change
    {
        int32_t shape, from, to;
    };
    Change old[kPerKey], coming[kPerKey];
    for (uint32_t i = 0; i < kPerKey; ++i)
    {
        old[i] = {Byte(before + 2 + i), Byte(before + 5 + i), 0};
        coming[i] = {Byte(after + 2 + i), 0, Byte(after + 5 + i)};
    }
    for (Change& change : old)
        for (Change& other : coming)
            if (change.shape == other.shape)
            {
                change.to = other.to;
                other.shape = -1;  // done
            }

    // How far we are between the two, from 0 to 1
    double part = Real(kOne);
    if (const int32_t length = Short(after) - Short(before); length > 1)
        part = ClampToUnit(Single(Single(double(now - Short(before))) / Single(double(length))));
    // A curve that begins and ends softly: from + (3 to - 3 from) part^2 + (2 from - 2 to) part^3
    const auto Apply = [&](const Change& change) {
        if (change.shape < 0 || change.shape >= int32_t(kShapeCount))
            return;
        const double from = Single(double(change.from) * Real(kPerWeight)), to = Single(double(change.to) * Real(kPerWeight));
        const double square = Single(to * Real(kThree) - Single(from * Real(kThree)));
        const double cube = Single(from * Real(kTwo) - Single(to * Real(kTwo)));
        const double risen = Single(Single(cube * part + square) * part);
        StoreFloat(shapes + uint32_t(change.shape) * 4, Single(risen * part + from));
    };
    for (const Change& change : old)
        Apply(change);
    for (const Change& change : coming)
        Apply(change);
    return kFoundResult;
})

// Moves the face of a character while it speaks: the mood it is in, the mouth and the eyes, and how the head moves along.
//   In:  r3 the animation channel {+0 the animations' tag, .., +8 the animation with the shapes of the face, one in each frame, .., +20 and
//        +24 the animations of the mood, .., +30 how strong each of the nine moods is (one byte every 4), .., +64 the sound, .., +76 how
//        strong all is, +80 how much the head moves, .., +88 how far it has faded, .., +91 bits}; r4 the pose; r6 which nodes to change, or
//        0; r7, r8 and
//        r10: about the animation's events, only passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822FDC10, face_apply, {
    constexpr uint32_t kMoodFrames = 0x8202ABB8;  // which frame belongs to each mood
    constexpr uint32_t kParts = 0x8202AB20;       // what each of the next frames shows: {which of the 34 shapes, +4 how much of it}
    constexpr uint32_t kFour = 0x8202A1A4, kLeast = 0x8202AAF0;  // 4; -0.2
    constexpr uint32_t kMoods = 9, kPartCount = 19, kFadedShape = 17, kFirstLimit = 25;
    constexpr uint32_t kNoSound = 1, kFullMood = 2, kSecondMood = 8;  // bits in +91
    const uint32_t channel = ctx.r3.u32, pose = ctx.r4.u32, nodes = ctx.r6.u32, events = ctx.r7.u32, moreEvents = ctx.r8.u32;
    const uint32_t lastEvents = ctx.r10.u32;
    if (!AnimationIsPlaying(channel))
        return channel;
    const uint32_t bits = Load8(channel + 91);
    const bool usesSecond = (bits & kSecondMood) != 0;
    const uint32_t mood = Load32(channel + (usesSecond ? 24 : 20));
    if (int16_t(mood) < 0)
        return channel;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 496);
    const double zero = Real(kZero), one = Real(kOne), perWeight = Real(kPerWeight);
    const uint32_t faceNodes = frame.Address(112), shapes = frame.Address(144);

    // Mixes one frame of an animation into the pose
    const auto Mix = [&](uint32_t animation, uint32_t onlyNodes, double which, double strength) {
        // These have no register
        Store32(frame.Address(12), lastEvents);
        Store8(frame.Address(23), 0);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = which;
        ctx.f2.f64 = strength;
        return Call(ctx, base, animation_frames_play, channel, animation, 0u, pose, 0u, onlyNodes, events, moreEvents);
    };
    const auto Shape = [&](uint32_t which) { return Real(shapes + which * 4); };
    // The same as animation_fixed_to_real (820F0868): how far the face has gone back to normal
    const auto Faded = [&] {
        constexpr uint32_t kFactorIsMade = 0x827C8884, kFactor = 0x827C8880, kOneOf256 = 0x82000A7C;
        if (const uint32_t isMade = Load32(kFactorIsMade); (isMade & 1) == 0)
        {
            Store32(kFactorIsMade, isMade | 1);
            Copy(kFactor, kOneOf256, 4);
        }
        return Single(Single(double(Short(channel + 88))) * Real(kFactor));
    };

    // How far the head turns: up or down, to the side, tilted; and the eyes
    double nod = zero, turn = zero, tilt = zero, eyes = zero, eyesUp = zero;
    if (True(Call(ctx, base, drawn_thing_needs_sorting, channel)))
    {
        const auto HasFaded = [&] {
            return !usesSecond && (bits & (kNoSound | kFullMood)) == 0 && Load32(channel + 64) == kNone && Short(channel + 88) > 0;
        };
        if (HasFaded())
        {
            // It doesn't speak any more, the face only goes back to normal
            Call(ctx, base, animation_fixed_to_real, channel + 88);
            const double strength = ctx.f1.f64;
            Mix(Load32(channel + 8), nodes, Real(kThree), strength);
        }
        else
        {
            Call(ctx, base, face_shapes_get, channel, shapes);
            // How strong each mood is. The line of dialogue can say that some must have at least a certain strength
            double moods[kMoods];
            double total = zero;
            for (uint32_t i = 0; i < kMoods; ++i)
            {
                double strength = Single(double(Byte(channel + 30 + i * 4)) * perWeight);
                if (i != 0)
                    if (const double least = Shape(kFirstLimit + i); !(strength > least))
                        strength = least;
                moods[i] = strength;
                total = Single(strength + total);
            }
            // Together they must make 1. If it is less, the first one, which is neutral, gets the rest
            if (!(total > one))
                moods[0] = Clamp(Single(Single(one - total) + moods[0]), zero, one);
            else
            {
                const double share = Single(one / total);
                for (double& strength : moods)
                    strength = Single(share * strength);
            }
            const double loudness = (bits & kFullMood) != 0 ? one : Real(channel + 76);
            Mix(mood, nodes, zero, loudness);

            // From here on, only the nodes that the mood's animation moves
            for (uint32_t i = 0; i < 32; i += 4)
                Store32(faceNodes + i, 0);
            if (const uint32_t animations = TagData(Load32(channel)); animations != 0)
            {
                const uint32_t movement = frame.Address(40);
                Store32(movement, 0);
                Store32(movement + 4, 0);
                Store8(movement + 8, 0);
                Store8(movement + 9, 0);
                if (True(Call(ctx, base, animation_movement_open, animations, mood, movement))
                    && True(Call(ctx, base, animation_movement_has_data, movement))) Call(ctx, base, animation_node_mask_or_planes,
                    movement, faceNodes);
            }
            if (nodes != 0)
                Call(ctx, base, node_mask_and, faceNodes, nodes);

            // The face at rest in each mood, and then on top of it each shape of the mouth and the eyes. For every mood there is a row of
            // frames
            const auto MixMoods = [&](uint32_t column, double strength) {
                for (uint32_t i = 0; i < kMoods; ++i)
                    if (moods[i] > zero)
                        Mix(Load32(channel + 8), faceNodes, ToReal(Load32(kMoodFrames + i * 4) + column),
                            Single(moods[i] * strength));
            };
            MixMoods(0, loudness);
            for (uint32_t i = 0; i < kPartCount; ++i)
            {
                const uint32_t part = kParts + i * 8, which = Load32(part);
                if (which == kNone)
                    continue;
                double strength = Single(Shape(which) * Real(part + 4));
                if (which == kFadedShape)
                {
                    // This one also stays while the face goes back to normal
                    if (const double faded = Faded(); !(strength > faded))
                        strength = faded;
                }
                else
                    strength = Single(Real(channel + 76) * strength);
                if (strength > Real(kAlmostNothing))
                    MixMoods(i + 1, strength);
            }
            nod = Single(Shape(21) + Shape(18));
            turn = Single(Shape(22) + Shape(19));
            tilt = Single(Shape(23) + Shape(20));
            eyes = Single(Shape(24) - nod);
            eyesUp = Single(Shape(25) - tilt);
        }
    }

    // Head and eyes. Each movement has two frames, one for each direction: -1 is all of the first, 1 all of the second
    const double movement = Real(channel + 80), least = Real(kMinusOne), still = Single(movement * zero);
    const double angles[7] = {Clamp(Single(movement * nod), least, one),    Clamp(Single(movement * turn), least, one),
                              Clamp(Single(movement * tilt), least, one),   Clamp(Single(movement * eyes), least, one),
                              Clamp(Single(movement * eyesUp), least, one), Clamp(still, Real(kLeast), one),
                              Clamp(still, Real(kLeast), one)};
    constexpr uint32_t kFirstFrame = 185;
    for (uint32_t i = 0; i < 7; ++i)
    {
        Store32(frame.Address(12), lastEvents);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = angles[i];
        Call(ctx, base, animation_channel_play, channel, pose, 0u, kFirstFrame + i * 2, kFirstFrame + i * 2 + 1, nodes, events, moreEvents);
    }
    const double first = Single(double(Byte(channel + 30)));
    return Mix(Load32(channel + 8), nodes, Real(kFour), Single(Single(first * Clamp(still, zero, one)) * perWeight));
})

// Works out how much light a round lamp gives, as numbers that say how much of it comes from where: first one number, then three, then five
// ("spherical harmonics"). With them, light from many lamps can simply be added up.
//   In:  r4 the direction of the lamp; r9 where to put the nine numbers for red, r10 those for green (or 0), stack +84 those for blue (or
//        0); f1 how wide the lamp is, as an angle; f2, f3, f4 its red, green and blue
//   Out: r3 = 1 (nobody uses it)
// (name unconfirmed)
H3_REPLACE_INT(823008E8, sh_eval_round_light, {
    constexpr uint32_t kSmallest = 0x8202251C + 9200, kQuarterCircle = 0x82000A90;
    constexpr uint32_t kBands = 3;  // of 1, 3 and 5 numbers
    const uint32_t direction = ctx.r4.u32, red = ctx.r9.u32, green = ctx.r10.u32, blue = Load32(ctx.r1.u32 + 84);
    const double size = ctx.f1.f64, redPart = ctx.f2.f64, greenPart = ctx.f3.f64, bluePart = ctx.f4.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    if (size < Real(kSmallest))
    {
        // So small that all of its light comes from one direction. (The three fractions take the places of r5 to r7)
        ctx.f1.f64 = redPart;
        ctx.f2.f64 = greenPart;
        ctx.f3.f64 = bluePart;
        return Call(ctx, base, sh_eval_directional_light, kBands, direction, 0u, 0u, 0u, red, green, blue);
    }
    // A wide lamp must not be brighter than a narrow one
    const double angle = size > Real(kQuarterCircle) ? Real(kQuarterCircle) : size;
    const auto Sine = [&] {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    };
    const double firstSine = Sine(), zero = Real(kZero), one = Real(kOne);
    const double brightness = Single(one / Single(Sine() * firstSine));

    // Two more directions, so that all three are at right angles to each other. The first of them is at a right angle to the lamp's
    // direction and to the x or the y axis: whichever is further away from the lamp's direction
    const uint32_t axes = frame.Address(80);  // three rows of 16 bytes
    const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
    const double xPart = Single(x * zero), yPart = Single(y * zero), zPart = Single(z * zero);
    Copy(axes + 32, direction, 12);
    const double alongX = std::fabs(Single(Single(y * zero + x) + zPart)), alongY = std::fabs(Single(Single(y + xPart) + zPart));
    double sideX, sideY, sideZ;
    if (alongX < alongY)
    {
        sideX = Single(y * zero - zPart);
        sideY = Single(z - xPart);
        sideZ = Single(xPart - y);
    }
    else
    {
        sideX = Single(yPart - z);
        sideY = Single(z * zero - xPart);
        sideZ = Single(x - yPart);
    }
    // Make its length 1. (The two cases add up in a different order, which can change the last digit)
    double squares;
    if (alongX < alongY)
        squares = Single(sideX * sideX + Single(sideZ * sideZ + Single(sideY * sideY)));
    else
        squares = Single(sideX * sideX + Single(sideY * sideY + Single(sideZ * sideZ)));
    const double scale = Single(one / Single(std::sqrt(squares)));
    sideX = Single(scale * sideX);
    sideY = Single(scale * sideY);
    sideZ = Single(scale * sideZ);
    StoreFloat(axes + 16, sideX);
    StoreFloat(axes + 20, sideY);
    StoreFloat(axes + 24, sideZ);
    StoreFloat(axes + 4, Single(x * sideZ - Single(z * sideX)));
    StoreFloat(axes + 8, Single(y * sideX - Single(x * sideY)));
    StoreFloat(axes, Single(z * sideY - Single(y * sideZ)));

    // The numbers for this direction, and how much each band counts for a lamp of this size
    const uint32_t numbers = frame.Address(16), bands = frame.Address(0);
    Call(ctx, base, sh_basis_for_direction, kBands, axes, numbers);
    ctx.f1.f64 = size;
    Call(ctx, base, sh_disc_light_make, kBands, 0u, bands);
    const auto Fill = [&](uint32_t to, double color) {
        for (uint32_t band = 0; band < kBands; ++band)
        {
            const double bandScale = Single(Single(brightness * color) * Real(bands + band * 4));
            const uint32_t first = band * band, count = band * 2 + 1;
            for (uint32_t i = first; i < first + count; ++i)
                StoreFloat(to + i * 4, Single(Real(numbers + i * 4) * bandScale));
        }
    };
    Fill(red, redPart);
    if (green != 0)
        Fill(green, greenPart);
    if (blue != 0)
        Fill(blue, bluePart);
    return 1;
})

// Reads one frame of an animation that is stored without any packing: for each node that it moves, how it is turned, where it is and how
// large.
//   In:  r3 the animation's data {.., +12 and +16 where the places and sizes begin, +20, +24 and +28 how many bytes each node takes of the
//        turns, places and sizes, +32 the turns}; r4 how many nodes the model has; r5 which frame; r9 1: only the first node may move, all
//        others only turn; r10 for which nodes there are turns, places and sizes (three times 256 bits); stack +84 which nodes are wanted
//        (256 bits), +92 where to note what was read (three times 256 bits), +100 the pose: for each node {turn, +16 place, +28 size}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82311B00, animation_codec_blend_screen_get_pose, {
    constexpr uint32_t kPoseSize = 32, kMaskSize = 32, kMostWords = 8;
    const uint32_t data = ctx.r3.u32, nodeCount = ctx.r4.u32, which = ctx.r5.u32, onlyFirst = ctx.r9.u32, has = ctx.r10.u32;
    const uint32_t wanted = Load32(ctx.r1.u32 + 84), done = Load32(ctx.r1.u32 + 92), pose = Load32(ctx.r1.u32 + 100);
    bool wantsAny = false;
    for (uint32_t i = 0; i < kMaskSize; i += 4)
        wantsAny = wantsAny || Load32(wanted + i) != 0;
    if (!wantsAny)
        return data;
    // What will be read: all that there is and that is wanted
    Call(ctx, base, memory_copy_fast, done, has, kMaskSize * 3);
    Call(ctx, base, node_masks_and, done, wanted);
    const uint32_t words = std::min(uint32_t(int32_t(nodeCount + 31) >> 5), kMostWords);

    if (!True(Call(ctx, base, node_mask_is_empty, done)))
        ForEachStoredNode(has, wanted, words, [&](uint32_t node, uint32_t stored, bool) {
            Copy(pose + node * kPoseSize, data + 32 + which * 16 + Load32(data + 20) * stored, 16);
        });

    const uint32_t donePlaces = done + kMaskSize, doneSizes = donePlaces + kMaskSize;
    if (True(onlyFirst))
    {
        if ((Load32(wanted) & 1) != 0)
        {
            if ((Load32(donePlaces) & 1) != 0)
                Copy(pose + 16, data + Load32(data + 12) + which * 12, 12);
            if ((Load32(doneSizes) & 1) != 0)
                Store32(pose + 28, Load32(data + Load32(data + 16) + which * 4));
        }
        // Take all others out of the notes
        const auto KeepFirst = [&](uint32_t mask) {
            const uint32_t result = Call(ctx, base, large_memset, mask + 4, 0u, kMaskSize - 4);
            Store32(mask, Load32(mask) & 1);
            return result;
        };
        KeepFirst(donePlaces);
        return KeepFirst(doneSizes);
    }

    uint32_t result = Call(ctx, base, node_mask_is_empty, donePlaces);
    if (!True(result))
    {
        ForEachStoredNode(has + kMaskSize, wanted, words, [&](uint32_t node, uint32_t stored, bool) {
            Copy(pose + node * kPoseSize + 16, data + Load32(data + 12) + Load32(data + 24) * stored + which * 12, 12);
        });
        // What the original leaves in r3: how many nodes the last word has, if none of them was wanted
        if (int32_t(words) > 0)
        {
            const uint32_t last = (words - 1) * 4, lastHas = Load32(has + kMaskSize + last);
            result = Load32(wanted + last) == 0 && lastHas != 0 ? Call(ctx, base, bit_count, lastHas) : 0;
        }
    }
    // Sizes are rarely stored: most animations have none
    bool hasSizes = false;
    for (uint32_t i = 0; i < kMaskSize; i += 4)
        hasSizes = hasSizes || Load32(doneSizes + i) != 0;
    if (hasSizes)
        ForEachStoredNode(has + kMaskSize * 2, wanted, words, [&](uint32_t node, uint32_t stored, bool allSoFar) {
            const uint32_t size = Load32(data + Load32(data + 16) + Load32(data + 28) * stored + which * 4);
            Store32(pose + node * kPoseSize + 28, size);
            // The original copies such rows of nodes in another way, which leaves the size in r3
            if (allSoFar)
                result = size;
        });
    return result;
})

// Unpacks a part of a zip stream that isn't packed: {how many bytes, the same number with all bits turned around, the bytes}. When there is
// no more data or no more room, it hands over to whoever provides that ("fiber": a second line of work on the same thread) and goes on
// afterwards.
//   In:  r3 the stream {+0 the bits that were already taken, +8 how many, less 32, .., +6140 where to note how many bytes are left to read,
//        +6144 the same for the room, +6148 the next byte, +6152 how many are left, .., +6160 where the next one goes, +6164 how much room
//        is left, .., +6172 how it goes, .., +6180 the other fiber}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82315170, inflate_stored, {
    constexpr uint32_t kInput = 6140, kOutput = 6144, kNext = 6148, kLeft = 6152, kTo = 6160, kRoom = 6164, kStatus = 6172, kFiber = 6180;
    constexpr uint32_t kIsEnd = 38956;                           // the lowest 7 bits don't count
    constexpr uint32_t kBadData = uint32_t(-4), kNoRoom = uint32_t(-7);
    const uint32_t stream = ctx.r3.u32;
    // Notes how far it is, and lets the other fiber work
    const auto HandOver = [&](uint32_t status) {
        const uint32_t input = Load32(stream + kInput), output = Load32(stream + kOutput);
        Store32(input, Load32(input) - Load32(stream + kLeft));
        Store32(output, Load32(output) - Load32(stream + kRoom));
        Store32(stream + kStatus, status);
        if (const uint32_t fiber = Load32(stream + kFiber); fiber != 0)
            Call(ctx, base, SwitchToFiber, fiber);
    };
    // The same when it can't go on: the other fiber never comes back. If it did, the game would end here
    const auto Fail = [&](uint32_t status) {
        HandOver(status);
        Call(ctx, base, game_abort);
    };

    // It begins at a whole byte: leave out the bits before that
    const uint32_t count = Load32(stream + 8), extraBits = count & 7;
    Store32(stream + 8, count - extraBits);
    Store64(stream, Load64(stream) >> extraBits);
    if (int32_t(count - extraBits) < 0)
        Call(ctx, base, unpack_get_more_bits, stream);
    uint32_t left = Call(ctx, base, inflate_bits_read, stream, 16u);
    uint32_t result = Call(ctx, base, inflate_bits_read, stream, 16u);
    if ((~left & 0xFFFF) != result)
        Fail(kBadData);
    if (left > Load32(stream + kRoom))
        Fail(kNoRoom);

    int32_t bits = int32_t(Load32(stream + 8) + 32);
    while (left != 0)
    {
        if (bits != 0)
        {
            // First the bytes that were already taken
            Store8(Load32(stream + kTo), Load8(stream + 7));
            bits -= 8;
            --left;
            Store32(stream + kRoom, Load32(stream + kRoom) - 1);
            Store64(stream, Load64(stream) >> 8);
            Store32(stream + kTo, Load32(stream + kTo) + 1);
            continue;
        }
        while (Load32(stream + kLeft) == 0)
        {
            if ((Load8(stream + kIsEnd) & 0x80) != 0)
                Fail(kBadData);  // it ends too early
            else
                HandOver(0);     // get more
        }
        // Then as many as there are at once
        const uint32_t bytes = std::min(left, Load32(stream + kLeft));
        result = Call(ctx, base, memory_copy_fast, Load32(stream + kTo), Load32(stream + kNext), bytes);
        left -= bytes;
        Store32(stream + kRoom, Load32(stream + kRoom) - bytes);
        Store32(stream + kNext, Load32(stream + kNext) + bytes);
        Store32(stream + kLeft, Load32(stream + kLeft) - bytes);
        Store32(stream + kTo, Load32(stream + kTo) + bytes);
    }
    // What comes next expects at least 32 bits
    for (; bits < 32; bits += 8)
    {
        result = Call(ctx, base, bitstream_read_byte, stream);
        Store64(stream, Load64(stream) | uint64_t(result << bits));
    }
    Store32(stream + 8, uint32_t(bits - 32));
    return result;
})
