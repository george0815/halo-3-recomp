// The wind that moves cloth, leaves and grass, and two records that say what has just happened: one for the players, one for the AI. A
// hook of ours is around each of these functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "cseries/random_seeds.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/simulation_kinds.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820EA558, tag_function_evaluate);
H3_GAME_FUNCTION(820EAA18, function_interpolate_linear);
H3_GAME_FUNCTION(822232F0, teams_are_allied_now);
H3_GAME_FUNCTION(8229FDF8, note_show_to_players);
H3_GAME_FUNCTION(823697D8, vector_turn_away);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::With;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kDirections = 0x820361A8;  // 1026 directions, evenly spread, 12 bytes each
    constexpr uint32_t kNoDirection = 0x8203AA90;  // 0, 0, 0
    constexpr uint32_t kUp = 0x8203AAE4;  // the direction up
    constexpr uint32_t kPictureNumber = 0x8273A188;  // goes up by one with each picture that is drawn
    constexpr uint32_t kLeastWind = 0x827C882C;  // 0.0075: there is always a little
    constexpr uint32_t kGrassWind = 0x8281DC34;  // the state of the wind for grass, see GrassWind
    constexpr uint32_t kWindTime = 0x8319A470;  // the time for it
    constexpr uint32_t kHasDirection = 0x8319A474;  // (byte) 1: a direction was chosen
    constexpr uint32_t kWindStrength = 0x8319A478;  // how strong it is, -0.1 to 0.1
    constexpr uint32_t kLastPicture = 0x8319A47C;  // the picture in which it turned last
    constexpr uint32_t kWindDirection = 0x831DB05C;  // where the wind for cloth and leaves blows to now
    constexpr uint32_t kIsPrepared = 0x831DB068;  // bit 1: that has got its first value

    using h3::native::cseries::random_seeds::LocalRandomSeed;

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }

    // The state of the wind for grass, 48 bytes
    enum GrassWind : uint32_t
    {
        kSeconds = kGrassWind,                     // the time, whole seconds
        kRest = kGrassWind + 4,                    // and the rest, in parts of 65536
        kMovedAcross = kGrassWind + 8, kMovedAlong = kGrassWind + 12,  // how far the gusts have moved, in parts of 1048576
        // The rest is for the small programs (shaders) that draw the grass
        kShownAcross = kGrassWind + 16, kShownAlong = kGrassWind + 20, kGustsInUnit = kGrassWind + 24, kUnused = kGrassWind + 28,
        kBendAcross = kGrassWind + 32, kBendAlong = kGrassWind + 36, kSwing = kGrassWind + 40, kShownTime = kGrassWind + 44
    };
}

// How the wind blows now, for cloth and leaves. It begins in a direction by chance, turns a little by chance with each picture, and gets
// stronger and weaker in slow waves. Our hook (cloth_wind.cpp) makes it turn once for each step of the game in film tests, because the
// number of pictures isn't the same each time.
//   In:  r3 leftover: not used, but it stays there in some cases
//        r4 out: gets the wind: a direction with its strength as the length
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(82369938, wind_sample_for_cloth_and_leaves, {
    const uint32_t leftover = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    constexpr uint32_t kDirectionCount = 1026;
    if ((Load32(kIsPrepared) & 1) == 0)
    {
        Store32(kIsPrepared, Load32(kIsPrepared) | 1);
        Copy(kWindDirection, kNoDirection, 12);
    }
    // The original really multiplies the tick by the ticks in a second here. A division would give seconds; the waves below are slow
    // enough to look right with 30 ticks. With 60 ticks the wind changes four times as fast
    const uint32_t clock = TlsSlot(ctx, kGameTime);
    const double time = Single(ToReal(Load32(clock + 12)) * Single(double(Short(clock + 4))));
    StoreFloat(kWindTime, time);

    const uint32_t seed = LocalRandomSeed();
    uint32_t result = leftover;
    if (Load8(kHasDirection) == 0)
    {
        // Any direction, as long as it is one
        Copy(kWindDirection, kDirections + NextRandomBelow(seed, kDirectionCount) * 12, 12);
        result = kWindDirection;
        Call(ctx, base, vector3d_normalize, kWindDirection);
        if (!(std::fabs(ctx.f1.f64) < Real(kAlmostNothing)))
            Store8(kHasDirection, 1);
    }
    if (int32_t(Load32(kPictureNumber)) > int32_t(Load32(kLastPicture)))
    {
        // Turn it a little around any axis, but never so that it blows upward
        constexpr uint32_t kSpeedOfTurning = 0x820226B4, kMostTurn = 0x8202B10C, kLeastFromUp = 0x82058608;  // 0.005, 0.15, 20 degrees
        const double byChance = NextRandomUnit(seed), slowly = Single(time * Real(kSpeedOfTurning));
        const double wave = Cosine(ctx, base, slowly), sameWave = Cosine(ctx, base, slowly);  // (the original works it out twice)
        const uint32_t axis = frame.Address(8);
        Copy(axis, kDirections + NextRandomBelow(seed, kDirectionCount) * 12, 12);
        const double angle = Single(Single(Single(sameWave * wave) * byChance) * Real(kMostTurn));
        const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
        Call(ctx, base, vector3d_rotate_about_axis, kWindDirection, axis);
        ctx.f1.f64 = Real(kLeastFromUp);
        result = Call(ctx, base, vector_turn_away, kUp, 0u, kWindDirection);
        Store32(kLastPicture, Load32(kPictureNumber));
    }

    // Several waves on top of each other, so that nobody sees them come again
    constexpr uint32_t kFastWave = 0x820589F8, kMiddleWave = 0x82000DC0, kSlowWave = 0x820589F0;  // 0.005, 0.001, 0.0006
    constexpr uint32_t kFirstPart = 0x820334A8, kSecondPart = 0x82022DB8;                        // 0.01, 0.4
    constexpr uint32_t kWeakest = 0x8273A1C0, kStrongest = 0x82022DBC, kWindScale = 0x820589EC;  // -0.1, 0.1, 0.08
    const double fast = Sine(ctx, base, Single(time * std::bit_cast<double>(Load64(kFastWave))));
    const double hardly = Single(time * Real(kAlmostNothing));
    const double slowest = Cosine(ctx, base, hardly), slow = Cosine(ctx, base, Single(time * Real(kSlowWave)));
    const double middle = Cosine(ctx, base, Single(time * std::bit_cast<double>(Load64(kMiddleWave))));
    const double sameSlowest = Cosine(ctx, base, hardly);  // (twice, as above)
    const double waves = Single(Single(sameSlowest * middle) * slow + Single(slowest * fast));
    const double changed = Single(Real(kWindStrength) + Single(Single(waves * Real(kFirstPart)) * Real(kSecondPart)));
    const double above = changed > Real(kWeakest) ? changed : Real(kWeakest),
        strength = above < Real(kStrongest) ? above : Real(kStrongest);
    StoreFloat(kWindStrength, strength);
    const double length = Single(Single(std::fabs(strength) + Real(kLeastWind)) * Real(kWindScale));
    for (uint32_t at = 0; at < 12; at += 4)
        StoreFloat(out + at, Single(Real(kWindDirection + at) * length));
    return result;
})

// Moves the wind for grass and small plants on by the time of one picture, and works out what the small programs (shaders) that draw
// them need. How the wind changes with the time comes from a wind tag. Our hook (decorator_wind.cpp) lets it begin anew with each level
// in film tests.
//   In:  r3 wind: the tag's content {direction, +20 speed, +40 how far things bend, +60 how much they swing, +80 how fast the gusts go:
//          20 bytes for each of these curves, +100 how large a gust is}
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(8257ED30, grass_wind_update, {
    const uint32_t wind = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr int32_t kWhole = 65536;
    constexpr uint32_t kPartOfWhole = 0x8200FE88, kGustWhole = 0x82058968, kPartOfGustWhole = 0x82000968, kGustMask = 0xFFFFF;
    constexpr uint32_t kDegree = 0x82024FD4, kFromMilesPerHour = 0x8205896C, kPartOfFastest = 0x820226B4;  // 0.0174533, 0.1466667, 0.005
    const auto Number = [](uint32_t address) { return ToReal(Load32(address)); };

    // The time, counted in whole seconds and a rest, so that it stays exact for hours
    const double passed = Real(TlsSlot(ctx, tls::kRenderTiming) + 12);
    Store32(kRest, ToWhole(Single(passed * kWhole + Number(kRest))));
    if (const int32_t rest = int32_t(Load32(kRest)); rest > kWhole)
    {
        Store32(kSeconds, Load32(kSeconds) + uint32_t(rest / kWhole));
        Store32(kRest, uint32_t(rest % kWhole));
    }
    const double time = Single(Number(kRest) * Real(kPartOfWhole) + Number(kSeconds));

    // The value of one of the tag's curves, 0 if it is empty
    uint32_t result = wind;
    const auto Curve = [&](uint32_t which, double at) {
        const uint32_t curve = wind + which;
        if (Load32(curve + 12) == 0 || int32_t(Load32(curve)) <= 0)
            return 0.0;
        ctx.f1.f64 = at;
        ctx.f2.f64 = 0.5;
        Call(ctx, base, tag_function_evaluate, curve);
        Call(ctx, base, function_interpolate_linear, curve);
        result = curve;
        return ctx.f1.f64;
    };
    const double degrees = Curve(0, time), speed = Curve(20, time), angle = Single(degrees * Real(kDegree));
    const double across = Sine(ctx, base, angle), along = Cosine(ctx, base, angle);
    // The speed is in miles per hour. The other curves go from no wind to the fastest one
    const double share = Single(Single(speed * Real(kFromMilesPerHour)) * Real(kPartOfFastest));
    const double bend = Curve(40, share), swing = Curve(60, share), gusts = Curve(80, share);

    // The gusts are a picture that moves over the ground, again and again
    const auto MoveGusts = [&](uint32_t place, double direction) {
        const double way = Single(Single(gusts * direction) * passed);
        Store32(place, ToWhole(Single(way * Real(kGustWhole) + Number(place))));
    };
    MoveGusts(kMovedAcross, across);
    MoveGusts(kMovedAlong, along);
    Store32(kMovedAcross, Load32(kMovedAcross) & kGustMask);
    Store32(kMovedAlong, Load32(kMovedAlong) & kGustMask);

    StoreFloat(kShownAcross, Single(Number(kMovedAcross) * Real(kPartOfGustWhole)));
    StoreFloat(kShownAlong, Single(Number(kMovedAlong) * Real(kPartOfGustWhole)));
    StoreFloat(kGustsInUnit, Single(1 / Real(wind + 100)));
    StoreFloat(kUnused, 0);
    StoreFloat(kBendAcross, Single(bend * across));
    StoreFloat(kBendAlong, Single(bend * along));
    StoreFloat(kSwing, swing);
    StoreFloat(kShownTime, time);
    return result;
})

// Something has happened in a multiplayer game (somebody was killed, a flag was taken): shows it to the players at once, or keeps it for
// a moment, so that several can be told in the right order (see game_events_tell_due). Our hook (event_payload_init.cpp) sets the last
// two bytes of the event to 0 before that, because nobody writes them.
//   In:  r3 event: {.., +4 what has happened, +8 its number, 0 to 63, +12 player, or -1 for all, ..}: 40 bytes
//        r4 waits: (byte) 1: keep it for a moment
//   Out: r3 = the event, or a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(8229FEC0, game_event_take, {
    const uint32_t event = ctx.r3.u32, waits = ctx.r4.u32;
    if (!True(waits))
        return Call(ctx, base, note_show_to_players, event);
    // A place that waits: {since when, +4 bits: 1 in use, 2 told, 4 waits longer, .., +8 the event}
    constexpr uint32_t kNextNumber = 0x14BE4, kWaiting = 0x14BE8, kPlaceSize = 48, kEventSize = 40, kIsUsed = 1, kWaitsLonger = 4;
    constexpr uint32_t kLongOne = 12, kLongTwo = 25;  // two kinds of events that wait longer: 2 seconds
    const uint32_t number = Load32(event + 8), now = Load32(TlsSlot(ctx, kGameTime) + 12),
        place = TlsSlot(ctx, tls::kGameEngineGlobals) + kWaiting + number * kPlaceSize;
    if ((Load8(place + 4) & kIsUsed) != 0)
        return event;
    // The host has given it the number. This console goes on with that one if it becomes the host itself
    if (Load8(TlsSlot(ctx, kGame) + 20) == h3::native::simulation::kClient)
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kNextNumber, number);
    const uint32_t kind = Load32(event + 4);
    Store8(place + 4, kind == kLongOne || kind == kLongTwo ? kIsUsed | kWaitsLonger : kIsUsed);
    Store32(place, now);
    Copy(place + 8, event, kEventSize);
    return event;
})

// Fills in the record that says what has happened, for the AI to say something about it: who speaks, about whom, and how these two get
// along. Our hook (event_payload_init.cpp) sets the bytes to 0 that this function doesn't write.
//   In:  r3 record: 80 bytes {what (2 bytes), +4 third, +8 (2 bytes) detail, +12 0, +16 more, +40 speaker, +44 its data, +48 its AI
//          character's data, +52 (2 bytes) its team, +54 (2 bytes) what kind of character, +56 whom, +60 whom's data, +64 its AI
//          character's data, +68 whom again if that is a body with a will, +72 (2 bytes) its team, +74 (2 bytes) what kind of character,
//          +76 (2 bytes) how they get along}
//        r4 what: what has happened (2 bytes)
//        r5 speaker: who speaks, or kNone
//        r6 whom: about whom or to whom, or kNone
//        r7 third: somebody else who has to do with it, or kNone
//        r8 detail: such as what kind of damage (2 bytes), or kNone
//        r9 more: 24 bytes with more about it, or 0
//   Out: r3 = the record
H3_REPLACE_BEHIND_HOOK_INT(8251E3B0, speech_event_begin, {
    const uint32_t record = ctx.r3.u32, what = ctx.r4.u32, speaker = ctx.r5.u32, whom = ctx.r6.u32, third = ctx.r7.u32, detail = ctx.r8.u32;
    const uint32_t more = ctx.r9.u32;
    GuestFrame frame(ctx, base, 32);
    constexpr uint32_t kObject = 40, kObjectData = 44, kActorData = 48, kTeam = 52, kActorKind = 54, kWhom = 56, kWhomData = 60;
    constexpr uint32_t kWhomActor = 64, kWhomBody = 68, kWhomTeam = 72, kWhomKind = 74, kRelation = 76;
    Store16(record, what);
    Store32(record + kObject, speaker);
    Store32(record + kWhom, whom);
    Store32(record + 4, third);
    Store16(record + 8, detail);
    Store32(record + 12, 0);
    if (more != 0)
        Copy(record + 16, more, 24);
    else
        Store32(record + 16, 0);

    // Who speaks. Not every body has an AI character
    constexpr uint32_t kBodyTeam = 376, kBodyActor = 364;
    Store32(record + kObjectData, 0);
    Store32(record + kActorData, 0);
    Store16(record + kTeam, kNone);
    Store16(record + kActorKind, kNone);
    if (speaker != kNone)
    {
        const uint32_t data = Data(ctx, speaker);
        Store32(record + kObjectData, data);
        Store16(record + kTeam, Load32(data + kBodyTeam));
        if (const uint32_t handle = Load32(data + kBodyActor); handle != kNone)
        {
            const uint32_t actor = Actor(ctx, handle);
            Store32(record + kActorData, actor);
            Store16(record + kActorKind, Load16(actor + 4));
        }
    }

    // About whom
    Store32(record + kWhomData, 0);
    Store32(record + kWhomBody, kNone);
    Store16(record + kWhomTeam, kNone);
    Store32(record + kWhomActor, 0);
    Store16(record + kWhomKind, kNone);
    const auto NoteWhomActor = [&](uint32_t handle) {
        if (handle == kNone)
            return;
        const uint32_t actor = Actor(ctx, handle);
        Store32(record + kWhomActor, actor);
        Store16(record + kWhomKind, Load16(actor + 4));
    };
    if (whom != kNone)
    {
        constexpr uint32_t kBodies = 1u << 0 | 1u << 1 | 1u << 12, kCreatures = 1u << 11;  // bipeds, vehicles and giants
        const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, whom, kNone),
            kind = data != 0 ? ShiftBit(Signed8(Load8(data + 154))) : 0;
        if (data == 0)
            Store32(record + kWhom, kNone);  // it doesn't exist any more
        else if ((kind & kBodies) != 0)
        {
            Store32(record + kWhomBody, whom);
            Store32(record + kWhomData, data);
            Store16(record + kWhomTeam, Load32(data + kBodyTeam));
            NoteWhomActor(Load32(data + kBodyActor));
        }
        else if ((kind & kCreatures) != 0)
        {
            // Small creatures belong to a swarm, which has a character for all of them
            const uint32_t creature = Data(ctx, whom);
            if (Load32(creature + 368) == 0)
                NoteWhomActor(Load32(creature + SignedShort(creature + 374) + 4));
        }
    }

    // How do they get along?
    constexpr uint32_t kUnknown = 0, kFriends = 3, kEnemies = 4, kAllies = 5;
    const uint32_t team = SignedShort(record + kTeam), whomTeam = SignedShort(record + kWhomTeam);
    if (whomTeam == kNone && team == kNone)
    {
        Store16(record + kRelation, kUnknown);
        return record;
    }
    // The same team: friends. Else it depends on what the game says about the two teams
    uint32_t relation = kFriends;
    if (whomTeam != team)
    {
        if (True(Call(ctx, base, teams_are_allied_now, team, whomTeam)))
            relation = kAllies;
        else if (True(Call(ctx, base, teams_are_enemies, team, whomTeam)))
        {
            // The original asks a second time and would leave this empty if the answer were no
            if (!True(Call(ctx, base, teams_are_enemies, team, whomTeam)))
                return record;
            relation = kEnemies;
        }
    }
    Store16(record + kRelation, relation);
    return record;
})
