// Values that units give to shaders and effects, whose player a unit belongs to, and pushing a body of the physics.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_matches.h"
#include "types/string_names.h"

#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(820A0A10, multiplayer_engine_get);
H3_GAME_FUNCTION(820A82B8, player_get_emblem_value);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820DA2E8, unit_get_boost);  // weapon_overcharge_part
H3_GAME_FUNCTION(820EA290, object_get_shown_player);
H3_GAME_FUNCTION(821009F0, weapon_get_function_value);
H3_GAME_FUNCTION(82242868, physics_body_push);
H3_GAME_FUNCTION(8232E1E0, unit_get_lean_part);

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
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;
}

// Gives a value of a unit (a character or a vehicle) by its name. Its shaders, lights and effects use them: how low it crouches, whether somebody
// sits in the driver's seat, and so on. Names that it doesn't know can be a player's emblem or belong to the weapon in its hand.
//   In:  r3 the unit; r4 the number of the name; r5 and r8 passed on to the weapon; r6 where to put the value, 0 to 1; r7 where to put (byte) if it
//        is above 0
//   Out: r3 = 1 if the name is known
H3_REPLACE_INT(820E9B88, unit_get_function_value, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t  // the game's names for the values
    {
        kCrouch = names::kCrouch,
        kActiveCamouflage = names::kActiveCamouflage,
        kEmpDisabled = names::kEmpDisabled,
        kIllumination = names::kIllumination,
        kBoost = names::kBoost,
        kDriverSeatPower = names::kDriverSeatPower,
        kGunnerSeatPower = names::kGunnerSeatPower,
        kAimingChange = names::kAimingChange,
        kHorizontalAimingChange = names::kHorizontalAimingChange,
        kMouthAperture = names::kMouthAperture,
        kIntegratedLightPower = names::kIntegratedLightPower,
        kCanBlink = names::kCanBlink,
        kDriverSeatOccupied = names::kDriverSeatOccupied,
        kGunnerSeatOccupied = names::kGunnerSeatOccupied,
        kWeaponIllumination = names::kWeaponIllumination,
        kBarrelSpin = names::kBarrelSpin,
        kBarrelSpinRate = names::kBarrelSpinRate,
        kEmblemActive = names::kEmblemActive,
        kEmblemForegroundIndex = names::kEmblemForegroundIndex,
        kEmblemBackgroundIndex = names::kEmblemBackgroundIndex,
        kEmblemAlternateForegroundEnabled = names::kEmblemAlternateForegroundEnabled,
        kEmblemFlipForegroundImage = names::kEmblemFlipForegroundImage,
        kEmblemFlipBackgroundImage = names::kEmblemFlipBackgroundImage,
        kEmblemPrimaryColorIndex = names::kEmblemPrimaryColorIndex,
        kEmblemSecondaryColorIndex = names::kEmblemSecondaryColorIndex,
        kEmblemBackgroundColorIndex = names::kEmblemBackgroundColorIndex,
        kUnitOpen = names::kUnitOpen,
        kUnitClosed = names::kUnitClosed,
        kVerticalThrust = names::kVerticalThrust
    };
    constexpr uint32_t kMainMenu = 3, kPerByte = 0x82039294;  // a mode of the game; 1/255
    const uint32_t unit = ctx.r3.u32, name = ctx.r4.u32, valueAt = ctx.r6.u32, isOnAt = ctx.r7.u32;
    const uint32_t forWeapon = ctx.r5.u32, alsoForWeapon = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t data = Data(ctx, unit);
    const double zero = Real(kZero), one = Real(kOne);
    const auto Has = [&](uint32_t at, uint32_t bit) { return (Load32(data + at) >> bit & 1) != 0; };
    const auto PartOfByte = [&](uint32_t at) { return Single(double(float(Load8(data + at))) * Real(kPerByte)); };
    const auto OneIf = [&](bool is) { return is ? one : zero; };

    uint32_t isKnown = 1;
    const auto Unknown = [&] {
        isKnown = 0;
        return zero;
    };
    const auto GetValue = [&]() -> double {
        switch (name)
        {
        case kCrouch:
            return Real(data + 880);
        case kActiveCamouflage:
            return Real(data + 856);
        case kEmpDisabled:
            return OneIf(Load16(data + 874) != 0);
        case kBoost:
            Call(ctx, base, unit_get_boost, unit);
            return ctx.f1.f64;
        // The seats' power is only known when a bit for it is set
        case kDriverSeatPower:
            return (Load8(data + 683) & 1) != 0 ? Real(data + 684) : Unknown();
        case kGunnerSeatPower:
            return (Load8(data + 683) & 2) != 0 ? Real(data + 688) : Unknown();
        case kAimingChange:
            return PartOfByte(659);
        case kHorizontalAimingChange:
            return PartOfByte(579);
        case kMouthAperture:
            return Real(data + 592);
        case kIntegratedLightPower:
            return Real(data + 692);
        case kCanBlink:
            // Only while it is alive and its eyes aren't kept open or shut
            return OneIf(!Has(276, 2) && !Has(372, 17));
        case kDriverSeatOccupied:
            return OneIf(Load32(data + 664) != kNone || Has(372, 1));
        case kGunnerSeatOccupied:
            return OneIf(Load32(data + 668) != kNone);
        case kUnitOpen:
            Call(ctx, base, unit_get_lean_part, unit);
            return ctx.f1.f64;
        case kUnitClosed:
            Call(ctx, base, unit_get_lean_part, unit);
            return Single(one - ctx.f1.f64);
        case kVerticalThrust:
            return Real(data + 504);
        default:
            return Unknown();
        }
    };
    const double value = GetValue();
    if (isKnown != 0)
    {
        const double inRange = !(value > zero) ? zero : value < one ? value : one;
        // Always between 0 and 1, and a bit for those who only want to know whether there is something
        StoreFloat(valueAt, inRange);
        Store8(isOnAt, inRange > zero ? 1 : 0);
        return 1;
    }

    // The emblem on the armor: that of its player, or the one that is just chosen in the main menu
    const auto MenuEmblem = [&]() -> double {
        const auto Signed = [&](uint32_t at) { return double(int8_t(Load8(kPlayerColorsForDraw + at))); };
        const uint32_t bits = Load8(kPlayerColorsForDraw + 2);
        switch (name)
        {
        case kEmblemActive:
            return one;
        case kEmblemForegroundIndex:
            return double(Load8(kPlayerColorsForDraw));
        case kEmblemBackgroundIndex:
            return double(Load8(kPlayerColorsForDraw + 1));
        case kEmblemAlternateForegroundEnabled:
            return OneIf((bits & 1) == 0);
        case kEmblemFlipForegroundImage:
            return OneIf((bits & 2) != 0);
        case kEmblemFlipBackgroundImage:
            return OneIf((bits & 4) != 0);
        case kEmblemPrimaryColorIndex:
            return Signed(3);
        case kEmblemSecondaryColorIndex:
            return Signed(4);
        default:
            return Signed(5);
        }
    };
    // A thing that belongs to a player shows theirs; in the main menu there is just one
    if (const uint32_t player = Call(ctx, base, object_get_shown_player, unit); player != kNone)
        isKnown = Call(ctx, base, player_get_emblem_value, player, name, valueAt, isOnAt);
    else if (Load32(TlsSlot(ctx, kGame) + 16) == kMainMenu && name >= kEmblemActive && name <= kEmblemBackgroundColorIndex)
    {
        isKnown = 1;
        StoreFloat(valueAt, MenuEmblem());
        Store8(isOnAt, 1);
    }
    if (True(isKnown))
        return isKnown;

    // Three values come from the weapon in its hand
    const uint32_t asked = name == kWeaponIllumination ? uint32_t(kIllumination) : name;
    // What follows is only for those
    if (name != kWeaponIllumination && name != kBarrelSpin && name != kBarrelSpinRate)
        return isKnown;
    const int32_t hand = int8_t(Load8(data + 602));
    // Nothing in its hand
    if (hand == -1)
        return isKnown;
    const uint32_t weapon = Load32(data + uint32_t(hand + 152) * 4);
    if (weapon == kNone)
        return isKnown;
    // The weapon answers for itself, 0 or 1 included
    return Call(ctx, base, weapon_get_function_value, weapon, asked, forWeapon, valueAt, isOnAt, alsoForWeapon);
})

// Finds the player whose colors and emblem an object has: the one who plays it, or for a dead body the one who did.
//   In:  r3 the object {.., +380 its player, +384 the one before that}
//   Out: r3 = the player, or -1
// (name unconfirmed)
H3_REPLACE_INT(820EA290, object_get_shown_player, {
    constexpr uint32_t kUnitKinds = 0x1003, kBiped = 0x1, kGetPlayer = 140;
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t unit = Call(ctx, base, object_try_and_get_and_verify_type, object, kUnitKinds);
    if (unit != 0 && Load32(unit + 380) != kNone)
        return Load32(unit + 380);
    const uint32_t entry = ObjectEntry(ctx, object);
    // A dead body: the player who had it before, if they are still in the game
    if ((ShiftBit(Load8(entry + 3)) & kBiped) != 0)
    {
        const uint32_t player = Load32(Load32(entry + 12) + 384);
        if (player != kNone && Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), player) != 0)
            return player;
    }

    // Things of the game mode, such as a flag: the mode knows
    if (EngineOfMatch(ctx) == 0)
        return kNone;
    const uint32_t functions = Call(ctx, base, multiplayer_engine_get);
    return CallMethod(ctx, base, functions, kGetPlayer, object);
})

// Pushes one part of a physics body, unless that part is fixed.
//   In:  r3 the body's entry {.., +32 its parts, 72 bytes each: {.., +64 the part in the physics, +68 (byte) bits}}; r4 which part; r5 the push
//        (three numbers)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820EB078, body_part_push, {
    constexpr uint32_t kPartSize = 72, kFixed = 7, kCannotBePushed = 0x2;
    const uint32_t push = ctx.r5.u32, part = ctx.r4.u32 * kPartSize + Load32(ctx.r3.u32 + 32);
    if ((Load8(part + 68) & kCannotBePushed) != 0 || Load8(Load32(part + 64) + 168) == kFixed)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t copy = frame.Address(0);  // the physics wants four numbers
    Copy(copy, push, 12);
    StoreFloat(copy + 12, Real(kZero));
    return Call(ctx, base, physics_body_push, Load32(part + 64), copy);
})
