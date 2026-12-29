// Values that every object can give to its shaders, lights and effects: health, time of day, a compass, and others.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/menu_names.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/string_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

namespace matches = h3::native::matches;  // the game's own names of texts for multiplayer matches

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(8209B150, transition_function_evaluate);
H3_GAME_FUNCTION(821B9BE8, clock_get_date_and_time);
H3_GAME_FUNCTION(821D74D8, player_traits_get_shield_multiplier);
H3_GAME_FUNCTION(82265E08, player_traits_get_shield_regeneration);
H3_GAME_FUNCTION(8229C820, teleporter_get_open_share);
H3_GAME_FUNCTION(8229D280, teleporter_is_sender);
H3_GAME_FUNCTION(8229DF60, teleporter_get_wait_time);
H3_GAME_FUNCTION(8229DFF8, teleporter_find_by_object);
H3_GAME_FUNCTION(8231D7F8, special_day_get_value);
H3_GAME_FUNCTION(823463C0, biped_get_gravity_scale);

namespace
{
    using h3::native::objects::ShiftBit;
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Gives one of the values that any object knows by its name. Artists use these names in shaders, lights and effects: the lights of a car that go out
// when it is destroyed, or the hands of a clock. (Units and weapons know more names; they ask here for the rest.)
//   In:  r3 the object; r4 the number of the name; r6 where to put the value (0 to 1); r7 where to put (byte) if it is above 0; r8 where to put
//        (byte) 0 for a value that jumps, so nobody makes a smooth movement of it
//   Out: r3 = 1 if the name is known
H3_REPLACE_INT(820E4460, object_base_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMultiplayer = 2, kPlayerSize = 880, kTraits = 720;
    constexpr uint32_t kUnitKinds = 0x1003, kBiped = 0x1, kTeleporterKinds = 0x440;  // kinds of objects, one bit each
    const uint32_t object = ctx.r3.u32, name = ctx.r4.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32, isSmoothAt = ctx.r8.u32;
    GuestFrame frame(ctx, base, 128);
    const uint32_t data = Data(ctx, object);
    const double zero = Real(kZero), one = Real(kOne);
    const auto Is = [&](uint32_t kinds) { return (ShiftBit(Load8(data + 154)) & kinds) != 0; };
    const auto Fraction = [](int32_t number) { return double(float(number)); };
    const auto Jumps = [&] { Store8(isSmoothAt, 0); };
    const auto TicksSince = [&](uint32_t tick) { return int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - tick); };

    // How far this console's clock is: {year, +4 month, +8 day, +12 hour, +16 minute, +20 second}
    const auto Clock = [&](uint32_t part) {
        const uint32_t time = frame.Address(16);
        Call(ctx, base, clock_get_date_and_time, time);
        return int32_t(Load32(time + part));
    };
    const auto PartOfMinute = [&](uint32_t part) {
        constexpr uint32_t kOneSixtieth = 0x820586BC;  // 0.016666668
        const int32_t number = std::clamp(Clock(part), 0, 59);
        Jumps();
        return Single(Fraction(number) * Real(kOneSixtieth));
    };
    const auto Compass = [&]() -> double {
        // Which way it is turned, from the scenario's north on. 0 if it points nearly straight up or down
        constexpr uint32_t kNearlyOne = 0x82000BCC, kHalfTurn = 0x827614E0, kTurn = 0x827614DC, kFullTurn = 0x820249C8, kPerTurn = 0x82000B20;
        const uint32_t direction = data + uint32_t(Short(data + 316)) + 4;
        if (!(std::abs(Real(direction + 8)) < Real(kNearlyOne)))
            return zero;
        ctx.f1.f64 = Real(direction);
        ctx.f2.f64 = Real(direction + 4);
        Call(ctx, base, game_atan2);
        double angle = Single(double(float(ctx.f1.f64)) - Real(Load32(kScenario) + 12));
        if (!(angle < Real(kHalfTurn)))
            angle = Single(angle - Real(kTurn));
        if (!(angle > -Real(kHalfTurn)))
            angle = Single(Real(kTurn) + angle);
        if (angle < zero)
            angle = Single(angle + Real(kFullTurn));
        const double part = Single(angle * Real(kPerTurn));
        return part > zero ? part : one;
    };
    const auto Variant = [&]() -> double {
        // Which of its model's versions it shows, as part of how many there are
        const auto Definition = [&](uint32_t tag) { return Load32(((tag << 3) & 0x7FFF8) + Load32(kTagAddresses) + 4); };
        const uint32_t model = Load32(Definition(Load32(data)) + 64);
        if (model == kNone)
            return zero;
        const int32_t count = int32_t(Load32(Definition(model) + 100));
        if (count <= 0)
            return zero;
        const int32_t number = std::clamp(int8_t(Load8(data + 186)) + 1, 0, count);
        return Single(Fraction(number) / Fraction(count));
    };
    const auto ShieldIsDepleted = [&] {
        // Only for those that have a shield at all, and one that heals. In multiplayer the traits of the player say so
        double shield = Real(data + 244);
        bool heals = true;
        if (Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer && Is(kUnitKinds) && Load32(data + 380) != kNone)
        {
            const uint32_t traits = TlsElement(ctx, kPlayers, Load32(data + 380), kPlayerSize) + kTraits;
            Call(ctx, base, player_traits_get_shield_multiplier, traits);
            shield = ctx.f1.f64;
            Call(ctx, base, player_traits_get_shield_regeneration, traits);
            heals = ctx.f1.f64 > zero;
        }
        return shield > zero && heals && Real(data + 252) == zero;
    };
    const auto AllQuiet = [&]() -> double {
        // 1 until the first fight, and then 0 for good. It was surely meant to begin to rise after 15 seconds without fighting and to be 1
        // after 20, but the game asks "longer than one second?" where it should ask "shorter?", and so never gets to that
        constexpr uint32_t kFifteen = 0x82022BBC, kTwenty = 0x82032900, kFifth = 0x8203385C;
        const uint32_t last = Load32(TlsSlot(ctx, tls::kObjectGlobals) + 20);
        if (last == 0 || int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) <= int32_t(last))
            return one;
        const double seconds = Single(Fraction(TicksSince(last)) * Real(TlsSlot(ctx, kGameTime) + 8));
        if (seconds > one)
            return zero;
        return seconds > Real(kTwenty) ? one : Single(Single(seconds - Real(kFifteen)) * Real(kFifth));
    };
    const auto FlashlightsAllowed = [&] {
        // Changes smoothly, within a second
        constexpr uint32_t kCurve = 5;
        const uint32_t lights = TlsSlot(ctx, tls::kLightGlobals);  // {(bool) allowed, .., +4 since when}
        const double seconds = Single(Fraction(TicksSince(Load32(lights + 4))) * Real(TlsSlot(ctx, kGameTime) + 8));
        ctx.f1.f64 = seconds < one ? seconds : one;
        Call(ctx, base, transition_function_evaluate, kCurve);
        return Load8(lights) != 0 ? ctx.f1.f64 : Single(one - ctx.f1.f64);
    };
    const auto AskGameMode = [&]() -> double {
        // Each kind of multiplayer game has an object with functions; this one tells how an object of the mode must look
        constexpr uint32_t kGetValue = 144;
        const uint32_t functions = EngineOfMatch(ctx);
        if (functions == 0)
            return zero;
        ctx.f1.f64 = zero;
        CallMethod(ctx, base, functions, kGetValue, object);
        return ctx.f1.f64;
    };
    const auto TeleporterProgress = [&]() -> double {
        const uint32_t teleporter = Call(ctx, base, teleporter_find_by_object, object);
        if (teleporter == 0)
            return zero;
        const int32_t done = int32_t(Load32(teleporter + 100));
        if (done <= 0)
            return zero;
        const int32_t whole = int32_t(Call(ctx, base, teleporter_get_wait_time));
        return whole > 0 ? Single(Fraction(done) / Fraction(whole)) : zero;
    };

    uint32_t isKnown = 1;
    const auto GetValue = [&]() -> double {
        constexpr uint32_t kPerByte = 0x82039294, kPerShort = 0x82000B34, kTwelfth = 0x820009E8;  // 1/255, 1/65535, 1/12
        switch (name)
        {
        case names::kCurrentBodyDamage:
            return Real(data + 260);
        case names::kCurrentShieldDamage:
            return Real(data + 256);
        case names::kBodyVitality:
            return Real(data + 248);
        case names::kShieldVitality:
            return Real(data + 252);
        case names::kObjectOvershieldAmount:
            return Single(Real(data + 252) - one);
        case names::kAlive:
            return (Load32(data + 276) >> 2 & 1) != 0 ? zero : one;
        case names::kCompass:
            return Compass();
        case names::kVariant:
            return Variant();
        case names::kOne:
        case names::kElectricalPower:
        case names::kMorseCode:
            return one;
        case names::kZero:
        case matches::kTeleporterBlocked:
            return zero;
        case names::kRandomConstant:
            // Different for each object, but always the same for one
            return Single(Fraction(int32_t((object * 0x19660D + 0x3C6EF35F) >> 16)) * Real(kPerShort));
        case names::kShieldDepleted:
            return ShieldIsDepleted() ? one : zero;
        case names::kPhantomSpeed:
            return Single(Fraction(Load8(data + 179)) * Real(kPerByte));
        case names::kPhantomPower:
            return Single(Fraction(Load8(data + 178)) * Real(kPerByte));
        case names::kPhantomOn:
            return (Load32(data + 172) >> 17 & 1) != 0 ? one : zero;
        case names::kJetpackExhaust:
            // On for somebody who is lighter than usual
            if (!Is(kBiped))
                return zero;
            Call(ctx, base, biped_get_gravity_scale, object);
            return ctx.f1.f64 < one ? one : zero;
        case names::kAllQuiet:
            return AllQuiet();
        case names::kTimeHours:
        {
            const int32_t hour = std::clamp(Clock(12), 1, 24);
            Jumps();
            return Single(Fraction(hour % 12) * Real(kTwelfth));
        }
        case names::kTimeMinutes:
            return PartOfMinute(16);
        case names::kTimeSeconds:
            return PartOfMinute(20);
        case names::kHoliday:
            Call(ctx, base, special_day_get_value);
            Jumps();
            return ctx.f1.f64;
        case names::kFlashlightsAllowed:
            return FlashlightsAllowed();
        case names::kOddballEffect:
        case names::kMpGoalActive:
            return AskGameMode();
        case matches::kTeleporterActive:
            if (!Is(kTeleporterKinds))
                return zero;
            Call(ctx, base, teleporter_get_open_share, object);
            return ctx.f1.f64;
        case matches::kTeleporterCannotSend:
        {
            if (!Is(kTeleporterKinds))
                return zero;
            const uint32_t teleporter = Call(ctx, base, teleporter_find_by_object, object);
            return teleporter != 0 && True(Call(ctx, base, teleporter_is_sender, teleporter)) ? one : zero;
        }
        case matches::kTeleporterSent:
            return Is(kTeleporterKinds) ? TeleporterProgress() : zero;
        default:
            break;
        }
        // Four values that the mission's scripts can set
        if (name >= names::kScriptedObjectFunctionA && name <= names::kScriptedObjectFunctionD)
            return Real(TlsSlot(ctx, tls::kObjectGlobals) + 568 + (name - names::kScriptedObjectFunctionA) * 4);
        isKnown = 0;
        return zero;
    };
    const double value = GetValue();
    const double inRange = !(value > zero) ? zero : value < one ? value : one;
    StoreFloat(valueAt, inRange);
    Store8(isOnAt, inRange > zero ? 1 : 0);
    return isKnown;
})
