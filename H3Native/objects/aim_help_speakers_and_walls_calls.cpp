// How weapons help to aim, how a sound reaches each speaker, how far something must be pushed out of a wall that it is in, and what an
// animation starts while it plays.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"
#include "types/variables_program.h"
#include "types/variables_sound.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209A030, weapon_is_melee_only);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A130, weapon_get_magnification_zoom);
H3_GAME_FUNCTION(8209A228, weapon_any_trigger_busy);
H3_GAME_FUNCTION(8209B148, game_acos);  // acos
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209D3C8, creature_get_body_shape);
H3_GAME_FUNCTION(820B0B70, thread_hash_table_add);
H3_GAME_FUNCTION(820B5108, game_exp);  // exp
H3_GAME_FUNCTION(820C0CC8, mixing_board_get_weight);
H3_GAME_FUNCTION(820EDDC0, animation_graph_sound_get);
H3_GAME_FUNCTION(820F9610, game_log);  // log
H3_GAME_FUNCTION(82122D90, structure_summary_get);
H3_GAME_FUNCTION(82139E20, voice_set_outputs);
H3_GAME_FUNCTION(8219E818, plane_get_point_over_map);
H3_GAME_FUNCTION(82226E80, soft_ceilings_collect_near);
H3_GAME_FUNCTION(8227A2E8, segment_closest_point_clamped);
H3_GAME_FUNCTION(82289D20, sound_kind_get_volumes);
H3_GAME_FUNCTION(8228B060, solid_things_collect_from_instance);
H3_GAME_FUNCTION(8228B218, solid_things_collect_from_objects);
H3_GAME_FUNCTION(8228B3E8, solid_things_collect);
H3_GAME_FUNCTION(82299A18, solid_things_make_from_shape);
H3_GAME_FUNCTION(8229A3C0, solid_things_find_first_hit);
H3_GAME_FUNCTION(822B24C8, collision_tree_test);
H3_GAME_FUNCTION(822FA418, light_coefficients_set);
H3_GAME_FUNCTION(822FB1A8, animation_with_blends_update);
H3_GAME_FUNCTION(822FBBA0, effect_color_block_get);
H3_GAME_FUNCTION(822FBD90, animation_frames_play);
H3_GAME_FUNCTION(822FCE78, animation_channel_get_progress);
H3_GAME_FUNCTION(82302918, node_masks_combine);
H3_GAME_FUNCTION(82302A30, aiming_animation_apply);
H3_GAME_FUNCTION(8234ACB0, weapon_has_ammo);
H3_GAME_FUNCTION(8234B6B0, weapon_slot_muzzle_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826C0380, sound_voice_set_volume);
H3_GAME_FUNCTION(826C03F8, sound_voice_set_pitch);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kMinusOne = 0x82032938, kNoDirection = 0x8203AA90;

    using namespace h3::native::cseries::vectors;

    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
    Vector Scaled(const Vector& v, double by) { return {Single(v.x * by), Single(v.y * by), Single(v.z * by)}; }
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }

    // The game's own: gives a vector in memory the length 1, and says how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }
    double LoadDouble(uint32_t address) { return std::bit_cast<double>(Load64(address)); }
    // Sets one bit of a word, or takes it away
    void SetBit(uint32_t at, uint32_t bit, bool isSet) { Store32(at, isSet ? Load32(at) | bit : Load32(at) & ~bit); }

    // How loud a sound is on each speaker {36 numbers, a row for each speaker, +144 how many, +148 how loud altogether, +152 how much of
    // the high tones is missing, +156 how much goes to the room's echo, +160 how much of the bass speaker, +164 one more factor}
    constexpr uint32_t kCount = 144, kLoud = 148, kMuffled = 152, kEcho = 156, kEchoAll = 160, kExtra = 164;
    // Sounds are written down in decibels (20 is ten times as loud)
    double FromDecibels(PPCContext& ctx, uint8_t* base, double decibels)
    {
        constexpr uint32_t kToPower = 0x820009BC;  // 0.115129255: 0.115
        ctx.f1.f64 = Single(decibels * Real(kToPower));
        Call(ctx, base, game_exp);
        return Single(ctx.f1.f64);
    }
}

// Collects what a unit's weapons say about helping to aim: how far away and how wide around the middle something may be.
//   In:  r3 the unit; r4 (byte) bits: 1: it hits instead of shooting; r5 (16 bits) the level of the zoom, or -1; r6 where to put it, 64
//        bytes {the bits, +1 (byte) 1: the weapon can only hit, +4 angle, +8 how far, +12 how far at least, +16, +20, +24 the same for
//        bullets that turn, +28 how much, +32 bits, +36, +40, +44 the other hand's angle and distances, +48 how far, +52 the place}
//   Out: r3 = 1, or 0: it has no weapon that helps
// (name unconfirmed)
H3_REPLACE_INT(82278C28, unit_get_aim_help, {
    constexpr uint32_t kHitAngle = 0x82001470, kHitDistance = 0x820336F0;  // 10 degrees, 1000
    constexpr uint32_t kHits = 1, kIsBound = 1u << 31, kOnlyWithZoom = 1 << 5, kNeverWithoutZoom = 1;
    constexpr uint32_t kPerson = 1, kHasLimit = 64, kLocks = 32, kLocksBusy = 8, kLocksOther = 16;
    // A weapon's definition {.., +428 and +432 bits, .., +840 angle, +844, +848 distances, +852, +856, +860 for bullets, +864 largest
    // angle, .., +1032 (16 bits) how it locks on, .., +1104 how many barrels, +1108 the barrels}
    constexpr uint32_t kAngle = 840, kFar = 844, kNear = 848, kBulletAngle = 852, kBulletFar = 856, kBulletNear = 860, kWidest = 864;
    const uint32_t unit = ctx.r3.u32, bits = ctx.r4.u32, zoom = ctx.r5.u32, out = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, memory_fill, out, 0u, 64u);
    if (unit == kNone)
        return 0;
    const uint32_t data = Data(ctx, unit);
    const auto WeaponIn = [](uint32_t of, uint32_t hand) {
        const uint32_t place = uint32_t(Byte(of + hand));
        return place == kNone ? kNone : Load32(of + (place + 152) * 4);
    };
    const uint32_t weapon = WeaponIn(data, 602);
    // Without a weapon nothing helps
    if (weapon == kNone)
        return 0;
    const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
    Store8(out, bits);
    Store8(out + 1, Call(ctx, base, weapon_is_melee_only, weapon));
    if (Load8(ObjectEntry(ctx, unit) + 3) != kPerson || !True(Call(ctx, base, weapon_slot_muzzle_get, weapon, 0u, out + 52)))
        Call(ctx, base, object_get_origin, unit, out + 52);
    if (Load8(out + 1) != 0 && (!True(Call(ctx, base, weapon_has_ammo, weapon)) || Load32(data + 16) != kNone))
        return 0;
    // Some weapons only help while the player looks through their sight
    if (int16_t(zoom) == -1 && (Load32(definition + 428) & kOnlyWithZoom) != 0 && (bits & kHits) == 0)
        return 0;

    // The zoom makes the angles smaller and the distances larger
    Call(ctx, base, weapon_get_magnification_zoom, weapon, zoom);
    const double larger = ctx.f1.f64, one = Real(kOne), zero = Real(kZero);
    const double smaller = Single(one / larger);
    StoreFloat(out + 4, Single(Real(definition + kAngle) * smaller));
    StoreFloat(out + 8, Single(Real(definition + kFar) * larger));
    StoreFloat(out + 12, Single(Real(definition + kNear) * larger));
    StoreFloat(out + 16, Single(Real(definition + kBulletAngle) * smaller));
    StoreFloat(out + 20, Single(Real(definition + kBulletFar) * larger));
    StoreFloat(out + 24, Single(Real(definition + kBulletNear) * larger));
    const auto NoBulletsWithoutZoom = [&](uint32_t of, double size) {
        if ((Load32(of + 432) & kNeverWithoutZoom) == 0 || size != one)
            return;
        StoreFloat(out + 16, zero);
        StoreFloat(out + 20, zero);
        StoreFloat(out + 24, zero);
    };
    NoBulletsWithoutZoom(definition, larger);
    double widest = Real(definition + kWidest);
    if ((Load32(definition + 428) & kIsBound) == 0)
        if (const double angle = Real(definition + kAngle); !(widest > angle))
            widest = angle;
    StoreFloat(out + 28, Single(widest * smaller));
    SetBit(out + 32, kHasLimit, (Load32(definition + 428) & kIsBound) != 0);
    if ((bits & kHits) != 0)
    {
        // Hitting: a fixed angle
        const double far = Real(out + 8), least = Real(kHitDistance);
        StoreFloat(out + 4, Real(kHitAngle));
        StoreFloat(out + 8, far > least ? far : least);
        StoreFloat(out + 12, zero);
    }

    // Is a barrel ready that locks on to its target?
    const auto HasReadyBarrel = [&] {
        const uint32_t weaponData = Data(ctx, weapon), barrels = TagData(Load32(weaponData));
        bool found = false;
        const int32_t count = int32_t(Load32(barrels + 1104));
        const uint32_t first = Load32(barrels + 1108);
        for (int32_t i = 0; i < count; ++i)
            if (Load8(weaponData + 540 + uint32_t(i) * 12) == 0)
                if (const uint32_t kind = Load16(first + 6 + uint32_t(i) * 144); kind == 5 || kind == 1)
                    found = true;
        return found;
    };
    uint32_t how = 0;
    if (HasReadyBarrel())
        how = Load16(definition + 1032) == 1 ? kLocks : 0;
    else if (True(Call(ctx, base, weapon_any_trigger_busy, weapon)))
    {
        const uint32_t kind = Load16(definition + 1032);
        how = kind == 1 ? kLocksBusy : kind == 2 ? kLocksOther : 0;
    }
    if (how != 0)
    {
        const double far = Real(out + 8);
        Store32(out + 32, Load32(out + 32) | how);
        StoreFloat(out + 48, far);
    }

    // The weapon in the other hand, if there is one: the larger ones of both count
    const uint32_t second = WeaponIn(Data(ctx, unit), 603);
    if (second == kNone)
        return 1;
    const uint32_t other = TagData(Load32(Data(ctx, second)));
    Call(ctx, base, weapon_get_magnification_zoom, second, zoom);
    const double otherLarger = ctx.f1.f64, otherSmaller = Single(one / otherLarger);
    StoreFloat(out + 36, Real(other + kAngle));
    StoreFloat(out + 40, Real(other + kFar));
    StoreFloat(out + 44, Real(other + kNear));
    const auto KeepLarger = [&](uint32_t at, double value) {
        const double now = Real(at);
        StoreFloat(at, now > value ? now : value);
    };
    KeepLarger(out + 16, Single(Real(other + kBulletAngle) * otherSmaller));
    KeepLarger(out + 20, Single(Real(other + kBulletFar) * otherLarger));
    KeepLarger(out + 24, Single(Real(other + kBulletNear) * otherLarger));
    NoBulletsWithoutZoom(other, otherLarger);
    const double otherWidest = Real(other + kWidest);
    if ((Load32(other + 428) & kIsBound) != 0)
        StoreFloat(out + 28, Single(otherWidest * otherSmaller));
    else
    {
        const double angle = Real(other + kAngle);
        KeepLarger(out + 28, Single((otherWidest > angle ? otherWidest : angle) * otherSmaller));
    }
    return 1;
})

// Works out where on an object somebody would aim: at a marked place of its model, or at its middle.
//   In:  r3 what unit_get_aim_help gave; r4 the object; r5 the one who aims; r6 (byte) kept; r7 which marked place, or -1; r8 the
//        place's settings {.., +4 how large, +8 how strong, .., +24 bits, +28 one more number}; r9 its matrix; r10 the matrix of the place
//        that it goes on to, or 0; on the stack: from where, in which direction, and where to put the answer {the object, +4 which place,
//        +8 where, +20 the object's speed, +32 how large, +36 forward, +48 how strong, +52 (byte), +56 the way to it, +68 the same one
//        long, +80 how far, +84 the angle, .., +100 bits, +104 the number}
//   Out: r3 = 1, or 0: it is no target
// (name unconfirmed)
H3_REPLACE_INT(82279C68, aim_target_describe, {
    constexpr uint32_t kIsHeadshot = 1, kIsLocked = 2, kNotForSelf = 32, kOnlyHits = 64, kHasMiddle = 1;
    const uint32_t stack = ctx.r1.u32, bits = ctx.r3.u32, object = ctx.r4.u32, aimer = ctx.r5.u32, kept = ctx.r6.u32;
    const uint32_t place = ctx.r7.u32, settings = ctx.r8.u32, matrix = ctx.r9.u32, next = ctx.r10.u32;
    const uint32_t from = Load32(stack + 84), direction = Load32(stack + 92), out = Load32(stack + 100);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t data = Data(ctx, object), way = frame.Address(8), middle = frame.Address(24), size = frame.Address(0);
    const double zero = Real(kZero);
    // What is known without looking closer
    StoreFloat(out + 104, zero);
    Store32(out, object);
    Store32(out + 4, place);
    Store32(out + 100, 0);
    Call(ctx, base, object_get_velocities, object, out + 20, 0u);
    // The point on the way through the place that is closest to the line of sight
    const auto AlongWay = [&](uint32_t start, double large) {
        ctx.f1.f64 = large;
        Call(ctx, base, segment_closest_point_clamped, start, way, ctx.r5.u32, from, direction, out + 8);
    };
    // The point of a ball that is closest to the line of sight
    const auto InBall = [&](double large) {
        Copy(out + 8, matrix + 40, 12);
        const Vector center = ReadVector(out + 8), d = Difference(center, ReadVector(from)), n = ReadVector(direction);
        const double squared = Single(large * large);
        const double back = Single(-(n.z * d.z + Single(n.x * d.x + Single(n.y * d.y))));
        Vector off = {Single(n.x * back + d.x), Single(n.y * back + d.y), Single(n.z * back + d.z)};
        if (const double distance = Sum(off.y, off.y, off.z, off.z, off.x, off.x); distance > squared)
            off = Scaled(off, Single(large / Single(std::sqrt(distance))));
        WriteVector(out + 8, Difference(center, off));
    };
    if (place == kNone)
    {
        // The middle, for things that have one
        if ((ShiftBit(uint32_t(Byte(data + 154))) & kHasMiddle) == 0)
            return 0;
        Call(ctx, base, creature_get_body_shape, object, middle, way, size);
        if (!(Real(size) > Real(kAlmostNothing)))
            return 0;
        AlongWay(middle, Real(size));
        const uint32_t definition = TagData(Load32(data));
        SetBit(out + 100, kIsHeadshot, (Load32(definition + 864) & 1) != 0);
        SetBit(out + 100, kIsLocked, (Load32(definition + 864) & 6) != 0);
        StoreFloat(out + 104, Real(definition + 868));
        StoreFloat(out + 32, Real(data + 44));
        StoreFloat(out + 48, zero);
    }
    else
    {
        // Some places don't count for oneself, some only for a blow
        if (object == aimer && (Load32(settings + 24) & kNotForSelf) != 0)
            return 0;
        if ((Load32(settings + 24) & kOnlyHits) != 0 && (Load8(bits) & 1) == 0)
            return 0;
        const double large = Real(settings + 4);
        if (next != 0)
        {
            WriteVector(way, Difference(ReadVector(next + 40), ReadVector(matrix + 40)));
            AlongWay(matrix + 40, large);
        }
        else
            InBall(large);
        SetBit(out + 100, kIsHeadshot, (Load32(settings + 24) & 1) != 0);
        SetBit(out + 100, kIsLocked, (Load32(settings + 24) & 18) != 0);
        StoreFloat(out + 104, Real(settings + 28));
        StoreFloat(out + 32, Real(settings + 4));
        StoreFloat(out + 48, Real(settings + 8));
        Copy(out + 36, matrix + 4, 12);
    }

    // How far away it is, and how far from the line of sight
    WriteVector(out + 56, Difference(ReadVector(out + 8), ReadVector(from)));
    Copy(out + 68, out + 56, 12);
    StoreFloat(out + 80, Normalize(ctx, base, out + 68));
    Store8(out + 52, kept);
    const Vector to = ReadVector(out + 68), n = ReadVector(direction);
    double cosine = Sum(to.y, n.y, to.z, n.z, n.x, to.x);
    if (const double least = Real(kMinusOne); !(cosine > least))
        cosine = least;
    else if (const double most = Real(kOne); !(cosine < most))
        cosine = most;
    // From how alike both directions are to the angle between them
    ctx.f1.f64 = cosine;
    Call(ctx, base, game_acos);
    StoreFloat(out + 84, Single(ctx.f1.f64));
    return 1;
})

// Tells the sound chip how loud a voice is on each speaker, how much of it goes to the echo, and how fast and how muffled it plays.
//   In:  r6 which voice
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82288E88, voice_set_volumes, {
    constexpr uint32_t kLights = 0x829E16E0, kLightSettings = kSoundKinds + 17248, kDirectStereo = kSoundKinds + 17276;
    constexpr uint32_t kDirectMono = 0x820332C0, kNormalSpeed = 0x82000D20, kToSteps = 0x82000D50, kMuffledStep = 0x82058888;
    constexpr uint32_t kLowest = 0x82058A80, kHighest = 0x82024264;  // (-12 and 5)
    constexpr uint32_t kSpeakers = 6, kIsPlain = 1u << 9, kFixed = 1u << 5, kNoRoom = 1u << 7, kIsSpread = 1u << 13;
    constexpr uint32_t kHasExtra = 1u << 11, kIsMuted = 1u << 12;
    const uint32_t index = ctx.r6.u32, voice = kSoundPlaces + index * 32, settings = kSoundKinds + index * 88;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1744);
    if ((Load16(voice + 2) & 1) == 0)
        return ctx.r3.u32;
    const uint32_t channels = (Load16(voice) >> 9) & 7;
    const auto Loudness = [&](uint32_t at) { return FromDecibels(ctx, base, Real(settings + at)); };

    // How much slower or faster than normal, as steps
    ctx.f1.f64 = LoadDouble(kNormalSpeed) / double(Load32(settings + 12));
    Call(ctx, base, game_log);
    const double one = Real(kOne), zero = Real(kZero);
    const double steps = ppc::Neg(Single(ctx.f1.f64 * LoadDouble(kToSteps)));
    const uint32_t volumes = frame.Address(64), light = frame.Address(304), direct = frame.Address(480);
    Store32(volumes + kCount, 0);
    StoreFloat(volumes + kExtra, one);
    const double loud = Loudness(44);
    const uint32_t bits = Load16(settings), group = Load32(settings + 68);
    // Which of the two mixes it goes to. 0: both; 1: both, too, but no light; 2: only the bass speaker; 3: not to the echo
    const uint32_t mix = (bits & kHasExtra) != 0 ? (group == kNone ? 3u : 1u) : (group == kNone ? 0u : 2u);
    const auto GetDirect = [&](uint32_t out) { Call(ctx, base, sound_kind_get_volumes, kSoundKinds, index, (Load16(voice) >> 9) & 7,
        out); };
    // How loud something is without a room
    const auto DirectLevel = [&] { return Real(((Load16(voice) >> 9) & 7) == 2 ? kDirectStereo : kDirectMono); };

    // Each channel on the speakers, in rows
    const auto MixFixed = [&] {
        Store32(volumes + kCount, channels * kSpeakers);
        // Left and right in front, left and right behind; nothing in the middle and in the bass
        for (uint32_t i = 0; i < channels; ++i)
        {
            const auto Put = [&](uint32_t row, double value) { StoreFloat(volumes + (row * channels + i) * 4, value); };
            Put(1, Single(Loudness(72) * loud));
            Put(0, Single(Loudness(76) * loud));
            Put(5, Single(Loudness(80) * loud));
            Put(4, Single(Loudness(84) * loud));
            Put(2, zero);
            Put(3, zero);
        }
        StoreFloat(volumes + kEcho, zero);
        StoreFloat(volumes + kEchoAll, zero);
        StoreFloat(volumes + kMuffled, Single(Real(settings + 16) * Real(kMuffledStep)));
        StoreFloat(volumes + kLoud, Single(Loudness(56) * loud));
    };
    // From the place where it is, and from the direction from which the room gives it back
    const auto MixWithRoom = [&] {
        const double level = FromDecibels(ctx, base, Single(DirectLevel() + Real(settings + 48)));
        Store32(direct + kCount, 0);
        Store32(light + kCount, 0);
        GetDirect(direct);
        Call(ctx, base, light_coefficients_set, kLights + index * 68, (Load16(voice) >> 9) & 7, settings, kLightSettings, light);
        const uint32_t count = Load32(light + kCount), rows = ((Load16(voice) >> 9) & 7) * kSpeakers;
        const double both = Single(Real(light + kLoud) * level + loud);
        StoreFloat(volumes + kEcho, Real(light + kEcho));
        StoreFloat(volumes + kEchoAll, Real(light + kEchoAll));
        StoreFloat(volumes + kMuffled, Single(Real(light + kMuffled) * level + Real(direct + kMuffled)));
        StoreFloat(volumes + kLoud, Single(both * Real(direct + kLoud)));
        Store32(volumes + kCount, rows);
        const uint32_t fours = int32_t(count) < 4 ? 0 : count & ~3u;
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
        {
            const double here = Real(direct + i * 4), there = Real(light + i * 4);
            // (the third of every four is added the other way round, which rounds differently)
            StoreFloat(volumes + i * 4, i < fours && i % 4 == 2 ? Single(here * loud + Single(there * level))
                                                                : Single(there * level + Single(here * loud)));
        }
        if ((Load16(settings) & kHasExtra) != 0)
            StoreFloat(volumes + kExtra, Real(light + kExtra));
    };
    // One channel that is also spread over both front speakers
    const auto MixSpread = [&] {
        double level = FromDecibels(ctx, base, DirectLevel());
        Store32(direct + kCount, 0);
        GetDirect(direct);
        if (mix == 1 || mix == 2)
            level = zero;
        Store32(light + kCount, kSpeakers);
        StoreFloat(light + 4, Real(kHalf));
        StoreFloat(light, Real(kHalf));
        for (uint32_t i = 2; i < kSpeakers; ++i)
            StoreFloat(light + i * 4, zero);
        StoreFloat(volumes + kMuffled, Real(direct + kMuffled));
        StoreFloat(volumes + kEcho, zero);
        StoreFloat(volumes + kEchoAll, zero);
        StoreFloat(volumes + kLoud, Single(Single(level + loud) * Real(direct + kLoud)));
        Store32(volumes + kCount, ((Load16(voice) >> 9) & 7) * kSpeakers);
        for (uint32_t i = 0; i < kSpeakers; ++i)
            StoreFloat(volumes + i * 4, Single(Real(light + i * 4) * level + Single(Real(direct + i * 4) * loud)));
    };
    const auto MixDirect = [&] {
        GetDirect(volumes);
        const uint32_t count = Load32(volumes + kCount);
        StoreFloat(volumes + kLoud, Single(Real(volumes + kLoud) * loud));
        for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
            StoreFloat(volumes + i * 4, Single(Real(volumes + i * 4) * loud));
    };
    if ((bits & kIsPlain) != 0)
        GetDirect(volumes);
    else if ((bits & kFixed) != 0)
        MixFixed();
    else if ((Load16(settings + 2) & 1) != 0 && (bits & kNoRoom) == 0)
        MixWithRoom();
    else if ((bits & kIsSpread) != 0 && channels == 1)
        MixSpread();
    else
        MixDirect();
    const double muffled = Single(Real(volumes + kMuffled) + steps);
    StoreFloat(volumes + kMuffled, muffled);

    // What the chip gets: lists of {(byte) which one, .., +4 how loud}. The sound without echo, and the echo
    const uint32_t dry = frame.Address(992), wet = frame.Address(1280);
    const double all = Loudness(52), extra = Single(Loudness(40) * Real(volumes + kExtra));
    const uint32_t count = Load32(volumes + kCount);
    StoreFloat(volumes + kExtra, extra);
    const auto Put = [](uint32_t list, uint32_t place, uint32_t which, double value) {
        Store8(list + place * 8, which);
        StoreFloat(list + place * 8 + 4, value);
    };
    const double echo = Real(volumes + kEcho);
    for (uint32_t i = 0; int32_t(i) < int32_t(count); ++i)
    {
        const double volume = Real(volumes + i * 4);
        if (mix == 3)
            Put(dry, i, i, extra);
        else
            Put(dry, i, i, mix == 2 ? zero : Single(Single(Single(one - echo) * volume) * all));
        Put(wet, i, i, mix == 3 || mix == 2 ? zero : Single(Single(volume * all) * echo));
    }
    // How each list is told {(byte) how many, .., +4 the list}
    const auto Tell = [](uint32_t at, uint32_t many, uint32_t list) {
        Store8(at, many);
        Store32(at + 4, list);
    };
    // The seven parts of the message {(byte) which kind, .., +4 its list}
    const uint32_t parts = frame.Address(240), dryAt = frame.Address(24), wetAt = frame.Address(16);
    Tell(dryAt, count, dry);
    Tell(wetAt, count, wet);
    Tell(parts, 0, dryAt);
    Tell(parts + 32, 4, wetAt);
    const double level = Real(volumes + kLoud), echoAll = Real(volumes + kEchoAll);
    const uint32_t dryAll = frame.Address(656), wetAll = frame.Address(704);
    for (uint32_t i = 0; i < kSpeakers; ++i)
    {
        const bool isSilent = mix == 2 || mix == 3;
        Put(dryAll, i, i, isSilent ? zero : Single(Single(one - echoAll) * level));
        Put(wetAll, i, i, isSilent ? zero : Single(level * echoAll));
    }
    const uint32_t dryAllAt = frame.Address(8), wetAllAt = frame.Address(48), nowChannels = (Load16(voice) >> 9) & 7;
    Tell(dryAllAt, nowChannels, dryAll);
    Tell(wetAllAt, nowChannels, wetAll);
    Tell(parts + 8, 1, dryAllAt);
    Tell(parts + 16, 2, dryAllAt);
    Tell(parts + 40, 5, wetAllAt);
    // Which of four more outputs each channel goes to: one bit for each
    const uint32_t outputs = frame.Address(800), outputsAt = frame.Address(56);
    for (uint32_t i = 0; i < channels; ++i)
        for (uint32_t output = 0; output < 4; ++output)
            Put(outputs, output * channels + i, output * channels + i,
                mix != 2 && (Load32(settings + 4) & (1u << output)) != 0 ? one : zero);
    Tell(outputsAt, channels * 4, outputs);
    Tell(parts + 24, 3, outputsAt);
    const uint32_t extras = frame.Address(752), extrasAt = frame.Address(40), message = frame.Address(32);
    for (uint32_t i = 0; i < channels; ++i)
        Put(extras, i, i, Load32(settings + 68) == 0 ? extra : zero);
    Tell(extrasAt, channels, extras);
    Tell(parts + 48, 6, extrasAt);
    Tell(message, 7, parts);
    if (Load8(Load32(kSoundSystem) + 159) != 0 && (Load16(settings) & kIsMuted) != 0)
        for (uint32_t i = 0; i < Load8(message); ++i)
        {
            const uint32_t part = Load32(Load32(message + 4) + i * 8 + 4);
            for (uint32_t k = 0; k < Load8(part); ++k)
                StoreFloat(Load32(part + 4) + k * 8 + 4, zero);
        }

    const double volume = Loudness(40);
    const uint32_t chipVoice = Load32(voice + 12);
    ctx.f1.f64 = volume;
    Call(ctx, base, sound_voice_set_volume, chipVoice);
    Call(ctx, base, voice_set_outputs, Load32(voice + 12), message);
    double speed = Real(kLowest);
    if (muffled > speed)
        speed = muffled < Real(kHighest) ? muffled : Real(kHighest);
    ctx.f1.f64 = speed;
    return Call(ctx, base, sound_voice_set_pitch, Load32(voice + 12));
})

// Collects everything solid around a place: the level, things that are built into it, and objects. Each one is flat pieces, bars and balls.
//   In:  r3 64 bits: what counts; f1 how far around; r4 the place; f2 and f3 one more size, up and around; r8 a thing that doesn't count;
//        r10 where to put it {(16 bits) how many of the first kind, +2 of the second, +4 of the third, ..}
//   Out: r3 = 1 if there is anything
// (name unconfirmed)
H3_REPLACE_INT(8228B3E8, solid_things_collect, {
    constexpr uint32_t kALittle = 0x82001094;  // (0.0625)
    constexpr uint32_t kObjectMarksSize = 16392;
    constexpr uint32_t kRoomMarksSize = 50196, kPieceMarks = 16392;
    constexpr uint32_t kRooms = 6160, kRoomCount = 6156;
    // The bits: of the upper word, and of the lower
    constexpr uint32_t kGround = 1, kEdges = 4, kPieces = 8, kObjects = 1;
    const uint32_t stack = ctx.r1.u32, place = ctx.r4.u32, ignored = ctx.r8.u32, out = ctx.r10.u32;
    const uint32_t flags = stack + 16;  // the original keeps them where its caller left room for r3
    const double up = ctx.f2.f64, around = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    Store64(flags, ctx.r3.u64);
    Store32(stack + 60, ignored);
    const double reach = Single(ctx.f1.f64 + Real(kALittle));
    GuestFrame frame(ctx, base, 7456);
    uint32_t what = Load32(flags);
    Store32(out, 0);
    Store16(out + 4, 0);
    if ((what & kEdges) != 0)
    {
        ctx.f1.f64 = reach;
        Call(ctx, base, soft_ceilings_collect_near, out);
    }
    const uint32_t view = frame.Address(64), rooms = frame.Address(96), room = frame.Address(16);
    // Is it marked with this search's number? If not, it is now
    const auto IsMarked = [](uint32_t marks, uint32_t place) {
        const uint32_t number = Load32(marks + 4), at = marks + (place + 2) * 4, before = Load32(at);
        Store32(at, number);
        return before == number;
    };
    const auto SetSizes = [&](double first, double second, double third) {
        ctx.f1.f64 = first;
        ctx.f2.f64 = second;
        ctx.f3.f64 = third;
    };
    const auto SearchPart = [&](uint32_t part) {
        const auto PartData = [&] { return TagData(Load32(Load32(Load32(kScenario) + 24) + part * 108 + 12)); };
        const bool wantsGround = (what & kGround) != 0;
        if (!wantsGround && (what & kPieces) == 0 && (Load32(flags + 4) & kObjects) == 0)
            return;
        Call(ctx, base, structure_summary_get, part, view);
        // Which of its rooms are near, and the ground there
        const uint32_t more = TlsSlot(ctx, tls::kBreakableSurfaces);
        uint32_t extra = 0;
        if ((Load32(more + 8) & ShiftBit(part)) != 0 && int32_t(Load32(PartData() + 228)) > 0)
            if (const int32_t which = Short(more + (part + 0x10000 - 6404) * 2); which != -1)
                extra = more + uint32_t(which) * 56 + 3576;
        const uint32_t ground = Load32(view + 12);
        ctx.f1.f64 = reach;
        const bool found = True(Call(ctx, base, collision_tree_test, ground, 6u, Load32(PartData() + 228), extra, place, ctx.r8.u32,
            rooms));
        if (found && wantsGround)
        {
            Store32(frame.Address(12), out);  // the last two arguments
            Store32(frame.Address(4), part);
            ctx.f1.f64 = up;
            ctx.f2.f64 = around;
            Call(ctx, base, solid_things_make_from_shape, ground, rooms, 0u, ctx.r6.u32, ctx.r7.u32, kNone, kNone, kNone);
        }
        const auto RoomCount = [&] { return int32_t(Load32(rooms + kRoomCount)); };
        const bool wantsObjects = (Load32(flags + 4) & kObjects) != 0;
        if (!(RoomCount() > 0 && (what & kPieces) != 0) && !wantsObjects)
            return;

        // A new number for this search
        const uint32_t level = TlsSlot(ctx, tls::kThreadIndex), marks = kSearchNotes + (level - 1) * kRoomMarksSize;
        const auto BeginMarks = [](uint32_t at, uint32_t isUsedAt) {
            const uint32_t number = Load32(at + 4) + 1;
            Store8(isUsedAt, 1);
            Store32(at + 4, number);
        };
        BeginMarks(marks, marks + 1);
        if ((what & kPieces) != 0)
        {
            const uint32_t pieces = marks + kPieceMarks;
            BeginMarks(pieces, pieces);
            Call(ctx, base, memory_fill, pieces + 8, kNone, 1024u);
            Store16(pieces + 8 + 33792, 0);
        }
        const uint32_t objectMarks = kObjectSearches + (level - 1) * kObjectMarksSize;
        if (wantsObjects)
        {
            const uint32_t kinds = Load32(kLineTestObjects + 4);
            const bool hasKinds = (Load32(flags + 4) & kinds) != 0;
            BeginMarks(objectMarks, objectMarks);
            if (!hasKinds)
            {
                // No kinds were given: all of them
                const uint32_t low = Load32(flags + 4) | kinds;
                Store32(flags, what | Load32(kLineTestObjects));
                Store32(flags + 4, low);
                what = Load32(flags);
            }
        }
        const auto SearchRoom = [&](uint32_t which) {
            int32_t ofPart = -1;
            uint32_t number = 0xFF;
            if (which != kNone)
            {
                ofPart = int8_t(part);
                number = Load8(Load32(PartData() + 52) + which);
            }
            else
                Store16(room, 0xFFFF);
            const uint32_t roomPlace = uint32_t(ofPart) * 256 + number;
            if (IsMarked(marks, roomPlace))
                return;
            if ((what & kPieces) != 0)
            {
                // Things that are built into the level there, in groups
                const uint32_t partData = Load32(view + 4);
                const uint32_t groups = Load32(partData + 744) + uint32_t(Short(Load32(partData + 184) + number * 220 + 156)) * 76;
                for (uint32_t i = 0; int32_t(i) < int32_t(Load32(groups + 52)); ++i)
                {
                    const uint32_t group = Load32(groups + 56) + i * 16;
                    for (uint32_t k = 0; int32_t(k) < int32_t(Load32(group + 4)); ++k)
                    {
                        const uint32_t piece = Load16(Load32(group + 8) + k * 2);
                        if (!True(Call(ctx, base, thread_hash_table_add, part, piece)))
                            continue;
                        SetSizes(reach, up, around);
                        Call(ctx, base, solid_things_collect_from_instance, view, piece, what, place, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32,
                            out);
                    }
                }
            }
            if ((Load32(flags + 4) & kObjects) == 0)
                return;
            // The objects that are there: each names the next one
            const uint32_t listAt = Load32(ctx.r13.u32) + tls::kClusterCollideables;
            uint32_t entry = Load32(Load32(listAt + 8) + roomPlace * 4);
            const auto Next = [&] {
                if (entry == kNone)
                    return kNone;
                const uint32_t list = Load32(listAt), at = Load32(list + 68) + (entry & 0xFFFF) * Load32(list + 36);
                const uint32_t object = Load32(at + 4);
                entry = Load32(at + 8);
                return object;
            };
            for (uint32_t object = Next(); object != kNone; object = Next())
            {
                if (IsMarked(objectMarks, object & 0xFFFF))
                    continue;
                Store32(frame.Address(4), out);  // the last argument
                SetSizes(reach, up, around);
                Call(ctx, base, solid_things_collect_from_objects, object, Whole{Load64(flags)}, place, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32,
                    ignored, kNone);
            }
        };
        for (uint32_t i = 0; int32_t(i) < RoomCount(); ++i)
            SearchRoom(Load32(rooms + kRooms + i * 4));
        if ((Load32(flags + 4) & kObjects) != 0)
            Store8(objectMarks, 0);
        if ((what & kPieces) != 0)
            Store8(marks + kPieceMarks, 0);
        Store8(marks + 1, 0);
    };
    const uint32_t loaded = Load32(kActiveParts);
    for (uint32_t part = 0; part < 32; ++part)
        if ((loaded & (1u << part)) != 0)
            SearchPart(part);
    return Load16(out) != 0 || Load16(out + 2) != 0 || Load16(out + 4) != 0 ? 1 : 0;
})

// Finds the free room around a place: where is the middle between the walls that are nearer than a distance?
//   In:  r3 64 bits: what counts, see solid_things_collect; r4 the place; f1 the distance; r6 a thing that doesn't count; r8 where to put
//        the middle; r9 where to put how much room there is
//   Out: r3 = 1, or 0: there is no wall near, and the place itself is the middle
// (name unconfirmed)
H3_REPLACE_INT(8228C640, place_find_middle_between_walls, {
    constexpr uint32_t kSolids = 240, kLargest = 0x82021694, kTouching = 0x820334A8;  // (0.01)
    constexpr uint32_t kFlat = 21852, kFlatSize = 112, kMostCorners = 8;
    const uint32_t place = ctx.r4.u32, ignored = ctx.r6.u32, middleAt = ctx.r8.u32, roomAt = ctx.r9.u32;
    const uint64_t flags = ctx.r3.u64;
    const double distance = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 50720);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf);
    const uint32_t solids = frame.Address(kSolids), hit = frame.Address(192);
    const auto Search = [&] {
        ctx.f1.f64 = distance;
        ctx.f2.f64 = zero;
        ctx.f3.f64 = zero;
        Call(ctx, base, solid_things_collect, Whole{flags}, place, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ignored, kNone, solids);
        return Short(solids + 4) > 0;
    };
    // The middles of all walls: of those that it touches, and of the others
    struct Middles
    {
        Vector sum;
        double room;
        uint32_t count;
    };
    const Vector nothing = ReadVector(kNoDirection);
    Middles touched{nothing, distance, 0}, others{nothing, distance, 0};
    // How far does it go in a direction, before something is in the way?
    const auto Reach = [&](uint32_t wayAt, const Vector& way) {
        WriteVector(wayAt, way);
        if (True(Call(ctx, base, solid_things_find_first_hit, solids, place, wayAt, hit)))
            return ReadVector(hit + 20);
        const Vector p = ReadVector(place);
        return Vector{Single(p.x + way.x), Single(p.y + way.y), Single(way.z + p.z)};
    };
    const auto LookAtWall = [&](uint32_t wall) {
        // {direction, +12 how far from 0, .., +20 (16 bits) and +22 (byte) how its corners are flattened, +24 how many, +28 corners}
        const Vector p = ReadVector(place), n = ReadVector(wall);
        const uint32_t corners = Load32(wall + 24);
        const double side = Single(Sum(p.z, n.z, p.x, n.x, p.y, n.y) - Real(wall + 12)), back = ppc::Neg(side);
        // The point of the wall that is nearest: straight below, or else on an edge
        const Vector below = {Single(n.x * back + p.x), Single(n.y * back + p.y), Single(n.z * back + p.z)};
        Vector nearest = {};
        double nearestSquared = Real(kLargest);
        bool isInside = true;
        const uint32_t firstCorner = frame.Address(128), secondCorner = frame.Address(0);
        const auto Corner = [&](uint32_t which, uint32_t to) {
            Call(ctx, base, plane_get_point_over_map, wall + 28 + which * 8, wall, Load16(wall + 20), Load8(wall + 22), to);
        };
        const int32_t checked = int32_t(corners) > int32_t(kMostCorners) ? int32_t(kMostCorners) : int32_t(corners);
        for (int32_t i = 0; i < checked; ++i)
        {
            Corner(uint32_t(i), firstCorner);
            Corner(uint32_t((i + 1) % int32_t(corners)), secondCorner);
            const Vector a = ReadVector(firstCorner), b = ReadVector(secondCorner), d = Difference(below, a), edge = Difference(b, a);
            const Vector across = Cross(edge, d);
            if (Sum(n.y, across.y, n.z, across.z, across.x, n.x) < zero)
            {
                isInside = false;
                continue;
            }
            const Vector out = Cross(edge, n);
            const double by = Single(-(out.x * d.x + Single(out.z * d.z + Single(out.y * d.y))));
            const Vector on = {Single(out.x * by + below.x), Single(out.y * by + below.y), Single(out.z * by + below.z)};
            const Vector along = Difference(on, a);
            const double way = Sum(along.y, edge.y, along.z, edge.z, along.x, edge.x);
            Vector best = a;
            if (way > zero)
                best = way < Sum(edge.y, edge.y, edge.z, edge.z, edge.x, edge.x) ? on : b;
            const Vector to = Difference(best, below);
            if (const double squared = Sum(to.y, to.y, to.z, to.z, to.x, to.x); squared < nearestSquared)
            {
                nearestSquared = squared;
                nearest = best;
            }
        }
        if (isInside)
        {
            nearestSquared = zero;
            nearest = below;
        }
        // This wall is too far away
        if (!(nearestSquared < Single(distance * distance)))
            return;

        // From there straight through the place to the other side
        bool isTouching = true;
        Vector away = {};
        if (!(std::fabs(side) < Real(kTouching)) || !isInside)
        {
            away = Difference(nearest, p);
            const double length = Single(std::sqrt(Sum(away.y, away.y, away.z, away.z, away.x, away.x)));
            if (!(std::fabs(length) < Real(kAlmostNothing)))
            {
                away = Scaled(away, Single(one / length));
                isTouching = !(length > Real(kTouching));
            }
        }
        const uint32_t firstWay = frame.Address(144), secondWay = frame.Address(112);
        Vector here, there;
        if (isTouching)
        {
            here = Reach(firstWay, Scaled(ReadVector(wall), distance));
            there = ReadVector(place);
        }
        else
        {
            here = Reach(secondWay, Scaled(away, distance));
            there = Reach(secondWay, Scaled(away, ppc::Neg(distance)));
        }
        // Halfway between both ends, and how much room there is on each side
        const Vector middle = {Single(Single(there.x + here.x) * half), Single(Single(there.y + here.y) * half),
                               Single(Single(there.z + here.z) * half)};
        const Vector d = Difference(middle, here);
        const double room = Single(std::sqrt(Sum(d.z, d.z, d.x, d.x, d.y, d.y)));
        Middles& of = isTouching ? touched : others;
        of.sum = {Single(of.sum.x + middle.x), Single(of.sum.y + middle.y), Single(of.sum.z + middle.z)};
        if (of.room > room)
            of.room = room;
        ++of.count;
    };
    if (distance > zero && Search())
    {
        for (uint32_t i = 0; int32_t(i) < Short(solids + 4); ++i)
            LookAtWall(frame.Address(kFlat - 80 + i * kFlatSize));
        // Walls that it touches are more important than all others
        if (const Middles& best = touched.count > 0 ? touched : others; best.count > 0)
        {
            StoreFloat(roomAt, best.room);
            WriteVector(middleAt, Scaled(best.sum, Single(one / Single(double(best.count)))));
            return 1;
        }
    }
    // No wall is near
    StoreFloat(roomAt, distance);
    Copy(middleAt, place, 12);
    return 0;
})

// Plays what belongs to the animations of an object for the next moment: the animations themselves, their events, and their sounds.
//   In:  r3 {.., +116 which of three kinds, .., +176 its data}; f1 how long; r4, r6, r7, r8 and r10 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8228F240, animations_play, {
    // For each kind {.., +28 where the first list begins, +32 how many there, +36 and +40, +44 and +48 the same for two more lists}
    constexpr uint32_t kKindSize = 300;
    // Speeds are kept as whole numbers. This number makes real ones of them; it is set when it is needed for the first time
    constexpr uint32_t kStep = 0x82000A04;  // 1/8192
    const uint32_t animations = ctx.r3.u32, context = ctx.r4.u32, first = ctx.r6.u32, events = ctx.r7.u32, out = ctx.r8.u32;
    const uint32_t fourth = ctx.r10.u32;
    const double time = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t kindNumber = Load32(animations + 116);
    if (kindNumber > 2)
        return ctx.r3.u32;
    const uint32_t kind = kMixingBoards + kindNumber * kKindSize;
    // One that plays {which file, .., +8 which animation, .., +10 (16 bits) below 32768: it is there, .., +15, +16 (bytes) its speed,
    // +17 (byte) 1: used, .., +20 and +24 two times}
    const auto Plays = [](uint32_t one) { return Load8(one + 17) != 0 && Load32(one) != kNone && Load16(one + 10) < 32768; };
    const auto SpeedOf = [&](uint32_t one) {
        const uint32_t which = uint32_t(Byte(one + 15));
        if (which == kNone || Load8(one + 16) == 0)
            return time;
        const uint32_t speedAt = frame.Address(32);
        Call(ctx, base, mixing_board_get_weight, speedAt, animations, which, Load8(one + 16));
        if (const uint32_t isSet = Load32(kShortScaleGuard); (isSet & 1) == 0)
        {
            StoreFloat(kShortScale, Real(kStep));
            Store32(kShortScaleGuard, isSet | 1);
        }
        return Single(Single(Single(double(Short(speedAt))) * Real(kShortScale)) * time);
    };
    const auto ForEach = [&](uint32_t listAt, uint32_t size, const auto& play) {
        const uint32_t count = Load32(kind + listAt + 4);
        if (int32_t(count) <= 0)
            return;
        const uint32_t list = Load32(kind + listAt) + animations + 176;
        for (uint32_t i = 0; list != 0 && int32_t(i) < int32_t(count); ++i)
            if (const uint32_t one = list + i * size; Plays(one))
                play(one);
    };
    ForEach(28, 52, [&](uint32_t one) {
        ctx.f1.f64 = SpeedOf(one);
        Call(ctx, base, animation_with_blends_update, one, context, ctx.r5.u32, first, events, out, 0u, fourth);
    });
    ForEach(36, 24, [&](uint32_t one) {
        const double speed = SpeedOf(one);
        if (!Plays(one))
            return;
        if ((Load16(one + 12) & 0x8000) != 0)
        {
            // It mixes two: only if they aren't mixed half and half
            Call(ctx, base, animation_channel_get_progress, one);
            if (std::fabs(Single(ctx.f1.f64 - Real(kHalf))) < Real(kAlmostNothing))
                return;
        }
        Store32(frame.Address(12), fourth);  // the last three arguments
        Store8(frame.Address(23), 0);
        Store32(frame.Address(4), 0);
        ctx.f1.f64 = Real(one + 20);
        ctx.f2.f64 = speed;
        Call(ctx, base, animation_frames_play, one, Load32(one + 8), ctx.r5.u32, context, ctx.r7.u32, first, events, out);
    });
    ForEach(44, 52, [&](uint32_t one) {
        const double speed = SpeedOf(one);
        if (!Plays(one))
            return;
        const uint32_t sound = Call(ctx, base, animation_graph_sound_get, TagData(Load32(one)), Load32(one + 8));
        if (sound == 0)
            return;
        const uint32_t where = frame.Address(48);
        const uint32_t effect = Call(ctx, base, effect_color_block_get, one);
        const bool hasPlace = True(Call(ctx, base, node_masks_combine, effect, first, where));
        Store32(frame.Address(4), out);  // the last argument
        ctx.f1.f64 = Real(one + 20);
        ctx.f2.f64 = Real(one + 24);
        ctx.f3.f64 = speed;
        Call(ctx, base, aiming_animation_apply, Load32(one), Load32(one + 8), events, ctx.r6.u32, ctx.r7.u32, sound, ctx.r9.u32,
             hasPlace ? where : 0u);
    });
    return ctx.r3.u32;
})
