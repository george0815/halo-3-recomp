// Questions about units, their animations and the sounds of the game. Nothing in the game changes here.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/variables_matches.h"

#include <cmath>
#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(8209B148, game_acos);  // acos: arc cosine
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);

namespace
{
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    // Reads a float from the game's memory
    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    // Reads a 16-bit number that can be below 0
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    // Reads an 8-bit number that can be below 0
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }

    // Whether the unit does something with one of the four parts of its body that can act by themselves (28 bytes each, at the 2 bytes
    // +354 of its data say where they begin: {.., +4 the action, one of h3::native::actions, .., +26 (byte) 1 while it does it}).
    bool DoesAction(const PPCContext& ctx, uint32_t object, uint32_t action)
    {
        // Each part has a channel for an animation of its own, beside the one of the whole body
        uint32_t data = ObjectData(ctx, object), channel = data + uint32_t(Short(data + 354));
        for (uint32_t i = 0; i < 4; i++, channel += 28)
            if (channel != 0 && Load32(channel) != kNone && Load32(channel + 8) != kNone && Load8(channel + 26) != 0
                && Load32(channel + 4) == action)
                return true;
        return false;
    }

    // Whether a number is an ordinary one. When all 8 bits of its exponent are set, it is infinite or "not a
    // number" (NaN)
    bool Finite(uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; }
    // Whether a number is between two others. As in the original, "not a number" (NaN) counts as yes
    bool Within(double value, double least, double most) { return !(value < least) && !(value > most); }
    bool PlayerOrNone(int32_t index) { return index >= -1 && index < 4; }

    // Whether what the game helps a player to aim at can be right
    bool AimAssistIsValid(uint32_t aim)
    {
        uint32_t flags = Load32(aim + 32);
        double low = Real(aim + 12), high = Real(aim + 16);
        // Both between 0 and 1; with flag 1 they have to be 0
        bool valid = !((flags & 1) != 0 && (low > 0.0 || high > 0.0)) && Within(low, 0.0, 1.0) && Within(high, 0.0, 1.0);
        // Without any help there needn't be an object
        if (low == 0.0 && high == 0.0 && (flags & 2) == 0)
            return valid;
        return valid && Load32(aim + 4) != kNone;
    }
}

// Gives the angle between two directions.
//   In:  r3 and r4 the directions (one long)
//   Out: f1 = the angle in radians, 0 to pi
// (name unconfirmed)
H3_REPLACE_FLOAT(820A00B0, vector3d_angle_between, {
    uint32_t a = ctx.r3.u32, b = ctx.r4.u32;
    // Exactly the same
    if (Load32(a) == Load32(b) && Load32(a + 4) == Load32(b + 4) && Load32(a + 8) == Load32(b + 8))
        return 0.0f;
    ppc::FlushModeOff flushModeOff(ctx);
    // The dot product is the cosine of the angle. Rounding can take it a little past 1, so limit it
    double dot = Single(Real(a) * Real(b) + Single(Real(a + 8) * Real(b + 8) + Single(Real(a + 4) * Real(b + 4))));
    ctx.f1.f64 = !(dot > -1.0) ? -1.0 : dot < 1.0 ? dot : std::isnan(dot) ? dot : 1.0;
    Call(ctx, base, game_acos);
    return float(ctx.f1.f64);
})

// Does a unit do a certain action now, such as reloading or throwing a grenade? See DoesAction above.
//   In:  r3 the unit; r4 the action, one of h3::native::actions
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A0538, unit_does_action, { return DoesAction(ctx, ctx.r3.u32, ctx.r4.u32) ? 1u : 0u; })

// Whether a player can look through the scope (or their binoculars) now. The game asks this before it changes the zoom.
//   In:  r3 the player's unit
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A0328, unit_can_zoom, {
    constexpr uint32_t kBusy[] = { h3::native::actions::kMeleeAi, h3::native::actions::kMeleePlayer, h3::native::actions::kGrenade,
        h3::native::actions::kEquipment, h3::native::actions::kPrimaryWeaponSwitch, h3::native::actions::kSecondaryWeaponSwitch,
        h3::native::actions::kPrimaryWeaponPrimaryReload, h3::native::actions::kPrimaryWeaponSecondaryReload,
        h3::native::actions::kSecondaryWeaponPrimaryReload, h3::native::actions::kSecondaryWeaponSecondaryReload };
    uint32_t unit = ctx.r3.u32, data = ObjectData(ctx, unit);
    // No player controls it
    if (Load32(data + 380) == kNone)
        return 0;
    uint32_t vehicle = Load32(data + 16);
    int32_t seat = Short(data + 582);
    // In a vehicle: the seat's definition has to allow it (228 bytes for each seat)
    if (vehicle != kNone && seat != -1)
    {
        uint32_t seats = Load32(objects::RawTagAddress(Load32(ObjectData(ctx, vehicle))) + 676);
        if ((Load32(seats + uint32_t(seat * 228)) & 8) == 0)
            return 0;
    }
    else
        // On foot: not while they hit somebody, throw a grenade, use equipment, change the weapon or reload
        for (uint32_t action : kBusy)
            if (DoesAction(ctx, unit, action))
                return 0;
    // And not while a weapon in the right or left hand is busy, for example reloading
    for (uint32_t i = 0; i < 2; i++)
    {
        int32_t slot = Byte(data + 602 + i);
        uint32_t weapon = slot == -1 ? kNone : Load32(data + uint32_t(slot + 152) * 4);
        if (weapon != kNone && (Call(ctx, base, weapon_any_trigger_is_held, weapon, kNone, 0u) & 0xFF) != 0)
            return 0;
    }
    return 1;
})

// Gives the present multiplayer engine (slayer, king of the hill...).
//   In:  nothing
//   Out: r3 = the address of its table of functions, or 0 outside multiplayer
// (name unconfirmed)
H3_REPLACE_INT(820A0A10, multiplayer_engine_get, {
    int32_t state = int32_t(Load32(objects::TlsSlot(ctx, tls::kGameEngineGlobals) + 81228));
    return state >= 1 && state <= 10 ? Load32(kGameEngines + uint32_t(state) * 4) : 0u;
})

// Whether what the game helps a player to aim at makes sense. See AimAssistIsValid above.
//   In:  r3 {+4 the object, +12 and +16 how much it helps, 0 to 1, +32 flags}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A3830, aim_assist_is_valid, { return AimAssistIsValid(ctx.r3.u32) ? 1u : 0u; })

// Whether what a player wants to do in one tick makes sense: every field has to be in its range. This is what a controller's input
// is
// turned into, and what goes to the other consoles.
//   In:  r3 action {+0 kind, +4 player, +12, +16 where they look, +20, +24 where they go, +44, +48 the triggers, +56, +57 weapons,
//        +58
//        grenades, +60 zoom, +64 what they use, +68 which object, +76 what they aim at}
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A33D8, player_action_is_valid, {
    uint32_t action = ctx.r3.u32;

    int32_t kind = int32_t(Load32(action));
    uint32_t player = Load8(action + 4), event = Load16(action + 64);
    // Kind 1 is for one of the 16 players, kind 0 for nobody (255)
    if ((kind != 0 && kind != 1) || (kind == 1 ? player >= 16 : player != 255))
        return 0;
    // Six numbers have to be real numbers
    for (uint32_t offset : { 16u, 12u, 44u, 48u, 20u, 24u })
        if (!Finite(action + offset))
            return 0;
    if (!Within(Real(action + 44), 0.0, 1.0) || !Within(Real(action + 20), -1.0, 1.0) || !Within(Real(action + 24), -1.0, 1.0))
        return 0;
    // Which two of the four weapons are in the hands, or -1. That can't be the same one
    int32_t first = Byte(action + 56), second = Byte(action + 57);
    if (!PlayerOrNone(first) || !PlayerOrNone(second) || (first != -1 && first == second))
        return 0;
    if (!PlayerOrNone(Short(action + 58)) || !PlayerOrNone(Short(action + 60)) || (Load16(action + 52) & 0xC000) != 0)
        return 0;
    if (!AimAssistIsValid(action + 76))
        return 0;
    // 11 kinds of things to use, and any but the first (nothing) needs an object
    return event < 11 && (event == 0 || Load32(action + 68) != kNone) ? 1u : 0u;
})
