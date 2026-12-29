// What happens at certain pictures of an animation (sounds, effects, a foot that touches the ground), and which way a body moves as seen from itself.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>


namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
}

// Tells a function about everything in an animation that happens between two of its pictures (frames): simple events, sounds, effects and
// words that a character says. An animation can also be played backwards; some sounds and effects belong to only one of the directions.
//   In:  r3 the object's animations {.., +32 how many sounds, +36 those, +44 how many effects, +48 those, 20 bytes each: {.., +12 tag, +16 (short)
//        bits}}; r4 the animation {.., +44 and +48 simple events, +56 and +60 sounds, +68 and +72 effects, +80 and +84 words that are said: how many,
//        and where}; r5 where bits are that say what isn't wanted; f1 and f2 the two pictures; r8 the function, or 0; r9 passed on to it
//   Out: r3 = the kinds of simple events that have happened, one bit each. The function gets {picture, +4 what: 0 simple event, 1 sound, 2 effect,
//        3 words, +8 what belongs to it} for each of them
// (name unconfirmed)
H3_REPLACE_INT(820E0520, animation_tell_events_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kSimple = 0, kSound = 1, kEffect = 2, kWords = 3 };
    enum : uint32_t  // what isn't wanted, or needs to be allowed
    {
        kNoSimpleEvents = 0x80,
        kNoSounds = 0x100,
        kNoEffects = 0x200,
        kAllowsThirdKind = 0x1000,
        kAllowsSecondKind = 0x2000
    };
    enum : uint32_t { kIsSecondKind = 0x2, kIsThirdKind = 0x4, kOnlyForward = 0x10, kOnlyBackward = 0x20 };  // of a sound or effect
    const uint32_t animations = ctx.r3.u32, animation = ctx.r4.u32, bitsAt = ctx.r5.u32, function = ctx.r8.u32, passedOn = ctx.r9.u32;
    const double from = ctx.f1.f64, to = ctx.f2.f64;
    GuestFrame frame(ctx, base, 176);
    const uint32_t news = frame.Address(16);
    // Backwards, the later picture comes first
    const double first = from > to ? to : from, end = from > to ? from : to;

    // Each entry of a list is {(short) which, (short) picture, ..}; calls Tell for those between the two pictures
    const auto ForEach = [&](uint32_t list, uint32_t size, const auto& Tell) {
        const int32_t count = Load32(animation + list + 4) != 0 ? int32_t(Load32(animation + list)) : 0;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t entry = Load32(animation + list + 4) + uint32_t(i) * size;
            const double picture = double(float(Short(entry + 2)));
            if (!(picture < first) && picture < end)
                Tell(entry, uint32_t(i));
        }
    };
    const auto Report = [&](uint32_t what, uint32_t entry) {
        Store32(news + 4, what);
        Store32(news, uint32_t(Short(entry + 2)));
        CallIndirect(ctx, base, function, news, passedOn);
    };
    // Sounds and effects are numbers in a list that all animations of the object share
    const auto ReportShared = [&](uint32_t what, uint32_t shared) {
        return [&, what, shared](uint32_t entry, uint32_t) {
            const int32_t which = Short(entry);
            // An entry can be empty
            if (which < 0 || which >= int32_t(Load32(animations + shared)))
                return;
            const uint32_t definition = uint32_t(which) * 20 + Load32(animations + shared + 4);
            if (definition == 0 || Load32(definition + 12) == kNone || function == 0)
                return;
            const uint32_t bits = Load16(definition + 16), allowed = Load16(bitsAt);
            if ((bits & kIsSecondKind) != 0 && (allowed & kAllowsSecondKind) == 0)
                return;
            if ((bits & kIsThirdKind) != 0 && (allowed & kAllowsThirdKind) == 0)
                return;
            if (((bits & kOnlyForward) != 0 && from > to) || ((bits & kOnlyBackward) != 0 && from < to))
                return;
            Store32(news + 12, bits);
            Store32(news + 8, Load32(definition + 12));
            Store32(news + 16, Load32(entry + 4));
            Report(what, entry);
        };
    };

    uint32_t happened = 0;
    // Simple events are collected as bits, and told one by one if somebody listens
    if ((Load16(bitsAt) & kNoSimpleEvents) == 0)
        ForEach(44, 4, [&](uint32_t entry, uint32_t i) {
            const uint32_t kind = Load16(entry);
            happened |= uint32_t(uint64_t(1) << (kind & 63));
            if (function == 0)
                return;
            Store16(news + 10, i);
            Store16(news + 8, kind);
            Report(kSimple, entry);
        });
    if ((Load16(bitsAt) & kNoSounds) == 0)
    {
        ForEach(56, 8, ReportShared(kSound, 32));
        if (function != 0)
            ForEach(80, 4, [&](uint32_t entry, uint32_t) {
                Store16(news + 8, Load16(entry));
                Report(kWords, entry);
            });
    }
    if ((Load16(bitsAt) & kNoEffects) == 0)
        ForEach(68, 8, ReportShared(kEffect, 44));
    return happened;
})

// Finds the direction in which a body moves, as seen from itself; the animation for it (a walk to the side, for example) is chosen by that.
//   In:  r3 the movement's memory {.., +2 (byte) its kind, 1 to 6, .., +48 (bool) it can go up and down}; r4 the result {.., +4 the direction, +8
//        (bool) it is carried}; r5 how the body is now {.., +12 bits, .., +196 (bool), .., +232 how fast, +236 its movement: forward, left, up}
//   Out: r3 as it came; the direction at r4 + 4 stays as it was if there is none
// (name unconfirmed)
H3_REPLACE_INT(820E29B8, movement_choose_direction, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kStays = 1, kRight = 2, kLeft = 3, kForward = 4, kBackward = 5, kUp = 10, kDown = 11 };
    enum : uint32_t { kOnFoot = 1, kHovering = 2, kFlying1 = 4, kFlying2 = 5, kClimbing = 6 };  // kinds of movement
    constexpr uint32_t kIsCarried = 0x100, kLeastBelow = 0x8273A1C4, kLeastAbove = 0x8202490C, kLeastSpeed = 0x82022DBC;  // 0.0001 and 0.1
    const uint32_t memory = ctx.r3.u32, result = ctx.r4.u32, body = ctx.r5.u32;
    const auto Choose = [&](uint32_t direction) { Store32(result + 4, direction); };
    const double zero = Real(kZero), forward = Real(body + 236), left = Real(body + 240), up = Real(body + 244);
    if ((Load32(body + 12) & kIsCarried) != 0)
    {
        Store8(result + 8, 1);
        Choose(kStays);
        return memory;
    }
    const bool isSideways = std::abs(forward) < std::abs(left);
    switch (Load8(memory + 2))
    {
    case kOnFoot:
        // It stands: the direction stays as it was
        if (forward == zero && left == zero && up == zero)
            break;
        if (isSideways)
            Choose(left < zero ? kRight : kLeft);
        else
            Choose(forward < zero ? kBackward : kForward);
        break;
    case kHovering:
    {
        // Very slow movements don't count
        const double most = isSideways ? left : forward;
        Choose(kStays);
        if (most < Real(kLeastBelow))
            Choose(isSideways ? kRight : kBackward);
        else if (most > Real(kLeastAbove))
            Choose(isSideways ? kLeft : kForward);
        break;
    }
    case kFlying1:
    case kFlying2:
        // In the air only up and down have animations of their own, and not for everything that flies
        if (Load8(memory + 48) != 0)
            Choose(up < zero ? kDown : up > zero ? kUp : kStays);
        break;
    case kClimbing:
        if (Load8(body + 196) != 0 && !(Real(body + 232) < Real(kLeastSpeed)))
            Choose(kForward);
        break;
    default:
        break;
    }
    return memory;
})
