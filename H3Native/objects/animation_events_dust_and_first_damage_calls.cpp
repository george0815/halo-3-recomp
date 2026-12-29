// Events of animations, dust below jets, values of projectiles, damage that a new object has from the start, and the shape and place of physics
// bodies.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/string_names.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820CA4E0, team_difficulty_value_get);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820DE6A0, object_get_damage_info);
H3_GAME_FUNCTION(820E2C20, object_wake);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82101E28, character_step_event);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(821F6CA8, direction_randomize);
H3_GAME_FUNCTION(82233E08, effect_start_at_object);
H3_GAME_FUNCTION(82234020, effect_start_at_marker);
H3_GAME_FUNCTION(8233A4E0, object_begin_effect);
H3_GAME_FUNCTION(8233A980, damage_part_answer);
H3_GAME_FUNCTION(82352E30, unit_cry_if_silent);
H3_GAME_FUNCTION(823AAFC0, object_tell_damage_answer);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Hears of everything that an animation of an object lets happen (animation_tell_events_between finds these): plays the sound, starts the effect,
// lets the character say something, or tells the simple events to the character's body.
//   In:  r3 the event {picture, +4 what: 0 simple, 1 sound, 2 effect, 3 words, +8 which sound, effect or words, +12 bits, +16 at which marker}; r4
//        the object
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820EBB20, object_animation_event, {
    enum : uint32_t { kSound = 1, kEffect = 2, kWords = 3 };
    constexpr uint32_t kUnitKinds = 0x1003, kNoMarker = 146, kIdentity = 0x8203AACC, kAlsoForPlayers = 0x1;
    const uint32_t event = ctx.r3.u32, object = ctx.r4.u32, what = Load32(event + 4);
    GuestFrame frame(ctx, base, 208);
    const auto IsUnit = [&](uint32_t kind) { return (1u << (kind & 31) & kUnitKinds) != 0; };

    if (what == kSound && Load32(event + 8) != kNone)
    {
        // Some sounds aren't meant for characters that a player moves
        uint32_t player = kNone;
        if (IsUnit(Load8(Data(ctx, object) + 154)))
            if (const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, object, kUnitKinds); unit != 0)
                player = Load32(unit + 380);
        if (player != kNone && (Load32(event + 12) & kAlsoForPlayers) == 0)
            return ctx.r3.u32;
        const uint32_t place = frame.Address(64), marker = Load32(event + 16);  // {(short) part of the body, .., +8 direction, .., +44 where, ..}
        const auto FindMarker = [&] {
            return marker != kNone && marker != kNoMarker
                && int16_t(Call(ctx, base, object_markers_get, object, marker, place, 1u, 0u)) != 0;
        };
        if (!FindMarker())
        {
            Store16(place, 0);
            Copy(place + 44, kZeroVector, 12);
            Copy(place + 8, kIdentity, 12);
        }
        ctx.f1.f64 = Real(kOne);
        return Call(ctx, base, sound_play_impulse, object, Load32(event + 8), uint32_t(Load16(place)), place + 44, place + 8);
    }
    if (what == kEffect && Load32(event + 8) != kNone)
    {
        constexpr uint32_t kPassedOn = 104;
        const uint32_t effect = Load32(event + 8), marker = Load32(event + 16), doer = frame.Address(40);
        Call(ctx, base, unit_get_damage_owner, object, doer);
        ctx.f1.f64 = ctx.f2.f64 = Real(kZero);
        if (marker == kNone || marker == 0)
        {
            Store32(frame.Address(4), 1);  // it stops with the object
            return Call(ctx, base, effect_start_at_object, effect, doer, kPassedOn, object);
        }
        Store32(frame.Address(28), 1);
        Store32(frame.Address(20), 0);
        Store32(frame.Address(12), 0);
        Store32(frame.Address(4), 0);
        return Call(ctx, base, effect_start_at_marker, effect, doer, kPassedOn, object, kNone, marker);
    }
    const uint32_t kind = Load8(ObjectEntry(ctx, object) + 3);
    if (what == kWords && Short(event + 8) >= 0 && Short(event + 8) < 9 && IsUnit(kind))
    {
        constexpr uint32_t kThings[] = {20, 18, 19, 17, 22, 23, 24, 25, 26};  // what to say
        return Call(ctx, base, unit_cry_if_silent, object, kThings[Short(event + 8)], kNone, 11u, 0u);
    }
    if (kind == 0)
        return Call(ctx, base, character_step_event, object, event);
    return ctx.r3.u32;
})

// Gives the smallest box, along the world's axes, in which the shape of a part of a physics body fits.
//   In:  r3 the body's entry {.., +32 its parts, 72 bytes each: {.., +64 the part in the physics {.., +16 its shape}}}; r4 which part; r5 where to
//        put {least x, greatest x, least y, greatest y, least z, greatest z}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(820EFAC0, body_part_get_box, {
    constexpr uint32_t kPartSize = 72, kGetBox = 24;
    const uint32_t part = Load32(ctx.r4.u32 * kPartSize + Load32(ctx.r3.u32 + 32) + 64), result = ctx.r5.u32, shape = Load32(part + 16);
    GuestFrame frame(ctx, base, 112);
    // Asks the shape as if it were at the world's middle, not turned
    const uint32_t box = frame.Address(0);     // {least, greatest}, four numbers each
    const uint32_t place = frame.Address(32);  // {forward, left, up, where}, four numbers each
    for (uint32_t row = 0; row < 4; ++row)
        for (uint32_t column = 0; column < 4; ++column)
            Store32(place + row * 16 + column * 4, row == column && row < 3 ? Load32(kOne) : 0);
    ctx.f1.f64 = Real(kZero);
    CallMethod(ctx, base, shape, kGetBox, place, 0u, box);
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        Store32(result + axis * 8, Load32(box + axis * 4));
        Store32(result + axis * 8 + 4, Load32(box + 16 + axis * 4));
    }
    return 1;
})

// Gives where a part of a physics body is and how it is turned.
//   In:  r3 the body's entry; r4 which part; r5 where to put {size: 1, +4 forward, +16 left, +28 up, +40 where}
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(820EFBE8, body_part_get_place, {
    constexpr uint32_t kPartSize = 72, kPlace = 176;  // {forward, left, up, where}, four numbers each
    const uint32_t body = ctx.r3.u32, place = Load32(ctx.r4.u32 * kPartSize + Load32(body + 32) + 64) + kPlace, result = ctx.r5.u32;
    StoreFloat(result, Real(kOne));
    for (uint32_t row = 0; row < 4; ++row)
        Copy(result + 4 + row * 12, place + row * 16, 12);
    return body;
})

// Lets the jets of a flying vehicle blow dust or water from the ground below: follows the stream from each of its markers.
//   In:  r3 the vehicle; f1 how strong the jets are that let it hover, f2 how strong those behind (0 to 1); its tag has the effect at +1064
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F3368, vehicle_make_dust_below_jets, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMostMarkers = 16, kMarkerSize = 112, kDown = 0x8203AB18;
    constexpr uint32_t kSourceFile = 0x820437EC, kSourceLine = 594;  // who asks for a random number
    constexpr uint32_t kSpread = 0x82058800, kReach = 0x820397E4, kLeastReach = 0x820242D8;  // 15 degrees, 6, 2
    const uint32_t vehicle = ctx.r3.u32, data = Data(ctx, vehicle), tag = Load32(((Load32(data) << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4);
    const double hovering = ctx.f1.f64, flying = ctx.f2.f64;
    GuestFrame frame(ctx, base, 2464);
    if (Load32(tag + 1064) == kNone)
        return ctx.r3.u32;
    const uint32_t direction = frame.Address(0), way = frame.Address(16), stream = frame.Address(32), record = frame.Address(48);
    const uint32_t hit = frame.Address(160), places = frame.Address(256), markers = frame.Address(464);

    const int32_t hoverCount = int16_t(Call(ctx, base, object_markers_get, vehicle, names::kHoverThrusters, markers, kMostMarkers - 1, 0u));
    const uint32_t left = uint32_t(int32_t(int16_t(int32_t(kMostMarkers) - hoverCount)));
    const int32_t jetCount = int16_t(Call(ctx, base, object_markers_get, vehicle, names::kJetThrusters,
        markers + uint32_t(hoverCount) * kMarkerSize, left, 0u));
    for (int32_t i = 0; i < hoverCount + jetCount; ++i)
    {
        // Each time a slightly different way, so the dust looks alive
        const uint32_t marker = markers + uint32_t(i) * kMarkerSize;  // {.., +60 its direction, .., +96 where}
        Store16(hit + 32, 0xFFFF);
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kSpread);
        Call(ctx, base, direction_randomize, kSeedForEffects, 0u, kSourceFile, kSourceLine, marker + 60, 0u, 0u, direction);
        const double reach = Single((i < hoverCount ? hovering : flying) * Real(kReach) + Real(kLeastReach));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(stream + axis, Single(Real(direction + axis) * reach));
        const h3::native::Whole whatToHit{Load64(kLineTestSolid)};
        if (!True(Call(ctx, base, collision_test_vector, whatToHit, 0u, marker + 96, stream, vehicle, kNone, kNone, hit)))
            continue;

        // The nearer the ground, the stronger the effect
        constexpr uint32_t kByPlaces = 4, kPlaceCount = 7;
        Copy(way, direction, 12);
        Call(ctx, base, vector3d_normalize_with_fallback, way, kDown);
        Call(ctx, base, impact_make_effect_places, hit + 8, way, hit + 36, places);
        const double strength = Single(Real(kOne) - Real(hit + 4));
        const uint32_t effect = Load32(tag + 1064);
        Store32(record, 0);
        Call(ctx, base, effect_new_data_initialize, record);
        Store32(record + 4, effect);
        Store32(record + 44, kPlaceCount);
        Store32(record + 108, 0);
        Store32(record, kByPlaces);
        Store32(record + 40, places);
        Store32(record + 100, Load32(data + 28));
        StoreFloat(record + 76, strength);
        StoreFloat(record + 80, strength);
        Store32(record + 8, kNone);
        Call(ctx, base, effect_make, record);
    }
    return ctx.r3.u32;
})

// Gives a value of a projectile (a rocket, a plasma bolt ..) by its name, for its effects and lights.
//   In:  r3 the projectile {tag, .., +352 bits, .., +412 time that is left, .., +436 how far it has flown}; r4 the number of the name; r6 where to
//        put the value; r7 where to put (byte) if it is above 0
//   Out: r3 = 1 if the name is known
H3_REPLACE_INT(820F3C60, projectile_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    // The game's names for the values
    enum : uint32_t { kTimeRemaining = names::kTimeRemaining, kRangeRemaining = names::kRangeRemaining, kTracer = names::kTracer,
        kAccelerationRange = names::kAccelerationRange, kProjectileAttach = names::kProjectileAttach };
    const uint32_t name = ctx.r4.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32, data = Data(ctx, ctx.r3.u32);
    const uint32_t tag = Load32(((Load32(data) << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4);
    const double zero = Real(kZero), one = Real(kOne);
    const auto Has = [&](uint32_t bit) { return (Load32(data + 352) >> bit & 1) != 0; };
    double value = zero;
    switch (name)
    {
    case kTimeRemaining:
        value = Real(data + 412);
        break;
    case kRangeRemaining:
        // How much of the way it may fly it has gone
        if (const double range = Real(tag + 280); range != zero)
            value = Single(Real(data + 436) / range);
        break;
    case kTracer:
        value = Has(1) ? one : zero;
        break;
    case kAccelerationRange:
        // How far it is between the two distances where it changes its speed; 1 if its speed doesn't change
        value = one;
        if (!Has(8) && Real(tag + 572) != zero && Real(tag + 576) != zero)
        {
            const double part = Single(Single(Real(data + 436) - Real(tag + 600)) * Real(tag + 608));
            value = !(part > zero) ? zero : part < one ? part : one;
        }
        break;
    case kProjectileAttach:
        value = Has(3) ? one : zero;
        break;
    default:
        return 0;
    }
    StoreFloat(valueAt, value);
    // Some only ask whether there is something
    Store8(isOnAt, value > zero ? 1 : 0);
    return 1;
})

// Gives a new object the damage that its parts have from the start: a car that is made as a wreck, or a barrel whose fuse already burns.
//   In:  r3 the object {.., +326 and +328 (shorts) size and place of its parts, 8 bytes each: see object_update_damage (820DD9E0)}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820F5460, object_begin_damage, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPartSize = 8, kPartKindSize = 68, kAnswerSize = 136, kTicks = 0xFFF, kFromTheStart = 0x40000;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 224);
    // The host says what is damaged
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, object), info = Call(ctx, base, object_get_damage_info, object), doer = frame.Address(16),
        result = frame.Address(32);
    for (uint32_t i = 0; i < 60; i += 4)
        Store32(result + i, 0);
    Call(ctx, base, unit_get_damage_owner, object, doer);
    const int32_t partCount = Short(data + 326) >> 3;
    const uint32_t parts = data + uint32_t(Short(data + 328));
    for (uint32_t i = 0; int32_t(i) < partCount; ++i)
    {
        // Each kind of part has a list of answers to damage
        const uint32_t part = parts + i * kPartSize, kind = Load32(info + 200) + i * kPartKindSize;
        for (uint32_t j = 0; int32_t(j) < int32_t(Load32(kind + 12)); ++j)
        {
            const uint32_t given = Load16(part), answer = Load32(kind + 16) + j * kAnswerSize, bit = ShiftBit(j);
            // Already given, or only for damage that comes later
            if ((given & bit) != 0 || (Load32(answer + 8) & kFromTheStart) == 0)
                continue;
            if (!(Real(answer + 96) > Real(kZero)))
            {
                Store16(part, given | bit);
                Call(ctx, base, damage_part_answer, info, object, doer, 0u, i, j, result);
                continue;
            }

            // An answer that comes later. If another one is waiting, that is given now
            if (const uint32_t waits = Load16(part + 4); (waits & kTicks) != 0)
                if (const uint32_t other = waits >> 12; other != j && (1u << other & given) == 0)
                {
                    const uint32_t passedOn = Load8(part + 3);
                    Store16(part, given | bit);
                    Call(ctx, base, damage_part_answer, info, object, doer, passedOn, i, other, result);
                }
            Store8(part + 3, 0);
            const double perSecond = double(float(Short(TlsSlot(ctx, kGameTime) + 4)));
            const uint32_t ticks = uint32_t(objects::TruncateToInt32(Single(perSecond * Real(answer + 96) + Real(kHalf))));
            Store16(part + 4, (ticks & kTicks) | j << 12);
            Call(ctx, base, object_wake, object);
            if (const uint32_t effect = Load32(answer + 112); effect != kNone)
            {
                Call(ctx, base, object_begin_effect, effect, object, doer, Load32(answer + 116), Load32(answer + 8) >> 20 & 1, 0u);
                Call(ctx, base, object_tell_damage_answer, object, i, j, 1u);
            }
        }
    }
    return ctx.r3.u32;
})

// Gives how much shield an object has at most. AI characters have more or less, by the difficulty.
//   In:  r3 the object {.., +244 the shield, .., +376 its team}; r4 (byte) 1: without the difficulty
//   Out: f1 the shield
// (name unconfirmed)
H3_REPLACE_FLOAT(820F56D8, object_get_full_shield, {
    constexpr uint32_t kUnitKinds = 0x1003, kShield = 2;
    const uint32_t data = Data(ctx, ctx.r3.u32);
    const bool isPlain = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const double shield = Real(data + 244);
    // Only characters, vehicles and creatures have a team that matters
    if (isPlain || (ShiftBit(Load8(data + 154)) & kUnitKinds) == 0)
        return shield;
    Call(ctx, base, team_difficulty_value_get, kShield, Load32(data + 376));
    return Single(ctx.f1.f64 * shield);
})
