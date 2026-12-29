// What an actor's character says about it: how far it shoots and sees, and what it can turn into.
// H3Native/README.md explains how to read these functions; names are guesses.

#ifdef H3_HAVE_TAG_LAYOUTS

#include "cseries/ppc_float.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"

#include <cstdint>

H3_GAME_FUNCTION(820AFB40, actor_get_current_weapon_properties);
H3_GAME_FUNCTION(820B4710, actor_get_style);
H3_GAME_FUNCTION(820AFE20, actor_get_perception_properties);
H3_GAME_FUNCTION(8250B5C8, character_get_morph_form);
H3_GAME_FUNCTION(820A0538, unit_does_action);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    namespace ppc = cseries::ppc;

    constexpr uint32_t kSevenTenths = 0x820226CC, kEightTenths = 0x82022510;  // 0.7, 0.8
    constexpr uint32_t kThreeAndHalf = 0x82022BC4;                            // 3.5
}

// Gives how near an actor goes to its enemies with a weapon.
//   In:  r3 actor; r4 how it uses the weapon, or 0 for the one it has now; r5, r6 and r7 where to put the least and the greatest distance to stand
//        at, and how far it shoots, or 0
//   Out: r3 = 1, or 0 when it doesn't use the weapon
// (name unconfirmed)
H3_REPLACE_INT(820C16F8, actor_get_weapon_ranges, {
    const uint32_t actor = ctx.r3.u32, given = ctx.r4.u32, leastTo = ctx.r5.u32, greatestTo = ctx.r6.u32, shootsTo = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t properties = given != 0 ? given : Call(ctx, base, actor_get_current_weapon_properties, actor);
    if (properties == 0)
        return 0;
    // The style of the actor can say: nearer (1) or farther away (2) than usual. The properties have a pair of distances for each
    const uint32_t style = Call(ctx, base, actor_get_style, actor);
    const int32_t way = style != 0 ? Short(style + 34) : 0;
    const uint32_t pair = properties + (way == 1 ? 44 : way == 2 ? 52 : 28);
    // 0 means that the caller doesn't want this number
    if (leastTo != 0)
        StoreFloat(leastTo, Real(pair));
    if (greatestTo != 0)
        StoreFloat(greatestTo, Real(pair + 4));
    if (shootsTo != 0)
        StoreFloat(shootsTo, Real(properties + 20));
    return 1;
})

// Gives how far off the direction it looks in an actor still sees something: at the edge of the eye, and clearly.
//   In:  r3 actor; r4 how alert; f1 and f2 factors; f3 how far away; r7 and r8 where to put both
//   Out: r3 is what the original leaves there
// (name unconfirmed)
H3_REPLACE_INT(8211FB90, actor_get_perception_ranges, {
    const uint32_t clearTo = ctx.r7.u32, edgeTo = ctx.r8.u32;
    const double first = ctx.f1.f64, second = ctx.f2.f64, distance = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    const uint32_t properties = Call(ctx, base, actor_get_perception_properties, ctx.r3.u32);
    const double zero = Real(kZero), one = Real(kOne);
    double edge = zero, clear = zero;
    // {.., +8 how far it sees best, +12 how far it sees well, +16 how far it sees at all, +20 the angle when something is far away}
    if (properties != 0 && !(distance > Real(properties + 16)))
    {
        // Each of the two has a value for what is near, and one for what is far away. Between two distances the value goes evenly from the one to the
        // other
        const double best = Real(properties + 8), well = Real(properties + 12);
        const auto Between = [&](double from, double nearValue, double farValue) {
            const double way = Single(well - from);
            if (!(way > zero))
                return farValue;
            const double part = Single(Single(distance - from) / way);
            return Single(Single(one - part) * nearValue + Single(part * farValue));
        };
        const double edgeNear = Single(first * second), edgeFar = Single(Real(properties + 20) * second);
        edge = distance > well ? edgeFar : distance < best ? edgeNear : Between(best, edgeNear, edgeFar);
        // It sees clearly in 0.7 of that angle, and not in more than 3.5 when it is far away. This one begins to change a bit nearer
        const double clearNear = Single(edgeNear * Real(kSevenTenths)), wide = Single(edgeFar * Real(kSevenTenths));
        const double clearFar = wide > Real(kThreeAndHalf) ? Real(kThreeAndHalf) : wide;
        const double begin = Single(best * Real(kEightTenths));
        clear = distance > well ? clearFar : distance < begin ? clearNear : Between(begin, clearNear, clearFar);
    }
    StoreFloat(edgeTo, edge);
    StoreFloat(clearTo, clear);
    return properties;
})

// Gives what an actor is turning into (the "pure forms" of the Flood change between three kinds).
//   In:  r3 actor; r4 where to put what it is; r5 what it will be; r6 a byte about it; each can be 0
//   Out: r3 = 1 when it is changing now, else 0
// (name unconfirmed)
H3_REPLACE_INT(8250B800, actor_get_morph_forms, {
    constexpr uint32_t kPureForms = 7 << 20;                     // kinds 20 to 22 of actors
    const uint32_t isTo = ctx.r4.u32, becomesTo = ctx.r5.u32, byteTo = ctx.r6.u32, actor = Actor(ctx, ctx.r3.u32);
    GuestFrame frame(ctx, base, 32);
    if (isTo != 0)
    {
        const bool isPure = (ShiftBit(uint32_t(Short(actor + 4))) & kPureForms) != 0;
        Store32(isTo, isPure ? Call(ctx, base, character_get_morph_form, Load32(actor + 92)) : kNone);
    }
    // As long as it doesn't change
    if (becomesTo != 0)
        Store32(becomesTo, kNone);
    if (byteTo != 0)
        Store8(byteTo, 0);
    const uint32_t unit = Load32(actor + 20);
    const auto Does = [&](uint32_t what) { return True(Call(ctx, base, unit_does_action, unit, what)); };
    if (unit == kNone || !(Does(actions::kMorph) || Does(actions::kHostileMorph)))
        return 0;
    // The unit's own part {.., +84 the character that it will be, +88 the byte}
    const uint32_t data = Data(ctx, unit), change = data + uint32_t(Short(data + 362)), character = Load32(change + 84);
    if (character != kNone && becomesTo != 0)
        Store32(becomesTo, Call(ctx, base, character_get_morph_form, character));
    if (byteTo != 0)
        Store8(byteTo, Load8(change + 88));
    return 1;
})

#endif
