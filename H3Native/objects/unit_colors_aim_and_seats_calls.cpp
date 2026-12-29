// Larger functions for objects and units (characters and vehicles): their colors, where they look and aim, whether somebody may get into a
// vehicle, and picking up equipment.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820B3838, actor_get_posture);
H3_GAME_FUNCTION(820BB2A8, vector3d_angle_between_any);
H3_GAME_FUNCTION(820C17E8, object_limit_direction);
H3_GAME_FUNCTION(820D7948, recorded_animation_apply);
H3_GAME_FUNCTION(820D80B8, vehicle_is_doing_trick);
H3_GAME_FUNCTION(820D8608, vector3d_signed_angle);
H3_GAME_FUNCTION(820D8688, direction_turn_toward);
H3_GAME_FUNCTION(820D93F8, vector3d_normalize_with_fallback);
H3_GAME_FUNCTION(820E3070, object_family_wake);
H3_GAME_FUNCTION(820ED230, object_is_in_boarding_mode);
H3_GAME_FUNCTION(820ED2D8, direction_turn_smoothly);
H3_GAME_FUNCTION(82110A98, objects_detach);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(82298858, color_interpolate);
H3_GAME_FUNCTION(8231AC78, object_remove_bodies_from_world);
H3_GAME_FUNCTION(82325178, vehicle_has_gunner);
H3_GAME_FUNCTION(8232CCC8, object_get_wandering_direction);
H3_GAME_FUNCTION(8232D940, unit_update_controller);
H3_GAME_FUNCTION(82353AC8, vehicle_get_turret_physics_state);
H3_GAME_FUNCTION(8235A378, player_begin_aim_effect);
H3_GAME_FUNCTION(8235C440, item_set_owner);
H3_GAME_FUNCTION(8235CDA0, item_put_away);
H3_GAME_FUNCTION(82361B20, object_get_keyframe_state);
H3_GAME_FUNCTION(82362A88, object_animation_mode_allows);

namespace
{
    using namespace h3::native::objects::call_helpers;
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
    using h3::native::cseries::whole_numbers::Remainder;

    // Bits of object types: 0 a character on foot, 1 a vehicle, 12 a creature. Those three can be controlled ("units")
    constexpr uint32_t kUnitTypes = 0x1003;
    // A part of an object's data that says where a list begins: a short number of bytes from the start of the data
    uint32_t ListIn(uint32_t data, uint32_t offsetAt) { return data + uint32_t(Short(data + offsetAt)); }
    bool Bit(uint32_t word, uint32_t which) { return (word >> which & 1) != 0; }
    // How much time one tick is, in seconds
    double TickSeconds(const PPCContext& ctx) { return Real(TlsSlot(ctx, kGameTime) + 8); }

    // The seat of a vehicle: 228 bytes in its tag {bits, ..}
    uint32_t Seat(uint32_t vehicleData, uint32_t seat) { return Load32(TagData(Load32(vehicleData)) + 676) + seat * 228; }
}

// Chooses an object's colors, such as the paint of a car. Its tag has several for each part, and how likely each is. The choice depends on
// where the object stands, so a place always gets the same colors.
//   In:  r3 the object {+84 its place, .., +186 which variant, .., +330 how many bytes the colors take, +332 where they are: first the
//        colors now, then as many that they change to}; r4 for which parts the colors are given (one bit each); r5 those colors, 12 bytes
//        each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8231EC30, object_choose_colors, {
    constexpr uint32_t kColorSize = 12, kDefaultColor = 0x8203AC94;
    constexpr uint32_t kTintSize = 24, kChoiceSize = 32, kVariantSize = 56;
    // Numbers without a meaning, which only mix the place well
    constexpr uint32_t kMixX = 0x82058860, kMixY = 0x82058864, kMixZ = 0x8205885C, kMixPart = 0x82058868, kMixPart2 = 0x82058858;
    const uint32_t object = ctx.r3.u32, given = ctx.r4.u32, givenColors = ctx.r5.u32;
    const uint32_t data = Data(ctx, object), tag = TagData(Load32(data)), colors = ListIn(data, 332);
    const int32_t count = int32_t(uint32_t(Short(data + 330)) / kColorSize) / 2;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero), one = Real(kOne);
    uint32_t result = object;

    // The part of a number behind the point
    const auto Fraction = [&](double value) {
        ctx.f1.f64 = std::fabs(value);
        ctx.f2.f64 = 1.0;
        result = Call(ctx, base, game_fmod);
        return Single(ctx.f1.f64);
    };
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t color = colors + uint32_t(i) * kColorSize, target = color + uint32_t(count) * kColorSize;
        const uint32_t tint = Load32(tag + 216) + uint32_t(i) * kTintSize;  // {how many choices, +4 where they are}
        if ((ShiftBit(uint32_t(i)) & given) != 0)
            Copy(color, givenColors + uint32_t(i) * kColorSize, kColorSize);
        else
        {
            Copy(color, kDefaultColor, kColorSize);
            if (int32_t(Load32(tint)) > 0)
            {
                // Two numbers from 0 to 1 that look random: which choice, and where between its two colors
                const double y = Real(data + 88), part = Single(double(i));
                double mixed = Single(Real(data + 84) * Real(kMixX));
                mixed = Single(Real(data + 92) * Real(kMixZ) + mixed);
                mixed = Single(y * Real(kMixY) + mixed);
                mixed = Single(part * Real(kMixPart) + mixed);
                const double which = Fraction(mixed), between = Fraction(Single(part * Real(kMixPart2) + y));

                // The name of the object's variant: some choices are only for one of them
                uint32_t variant = 0;
                if (const int32_t index = Byte(data + 186), model = int32_t(Load32(tag + 64)); index != -1 && model != -1)
                    variant = Load32(Load32(TagData(uint32_t(model)) + 104) + uint32_t(index) * kVariantSize);

                // The choices that are possible {how likely, +4 one color, +16 another, +28 for which variant, or 0}
                const int32_t choices = int32_t(Load32(tint));
                const auto Choice = [&](int32_t k) { return Load32(tint + 4) + uint32_t(k) * kChoiceSize; };
                uint32_t possible = 0;
                int32_t last = -1;
                double total = zero;
                for (int32_t k = 0; k < choices; ++k)
                    if (const uint32_t name = Load32(Choice(k) + 28); name == 0 || name == variant)
                    {
                        total = Single(Real(Choice(k)) + total);
                        possible |= ShiftBit(uint32_t(k));
                        last = k;
                    }
                if (possible != 0 && total > zero)
                {
                    const double wanted = Single(which * total);
                    double sum = zero;
                    for (int32_t k = 0; k < choices; ++k)
                    {
                        if ((ShiftBit(uint32_t(k)) & possible) == 0)
                            continue;
                        sum = Single(sum + Real(Choice(k)));
                        if (k != last && sum < wanted)
                            continue;
                        ctx.f1.f64 = between;
                        result = Call(ctx, base, color_interpolate, color, 1u, Choice(k) + 4, Choice(k) + 16);
                        break;
                    }
                }
            }
        }
        // Red, green and blue go from 0 to 1. "Not a number" becomes 0
        for (uint32_t k = 0; k < kColorSize; k += 4)
        {
            const double value = Real(color + k);
            StoreFloat(color + k, !(value > zero) ? zero : value < one ? value : one);
        }
        Copy(target, color, kColorSize);
    }
    return result;
})

// Moves a unit's controls on by one tick: which way it is turned and looks, what somebody does who carries it or sits in it, and how strong
// its trick boost is.
//   In:  r3 the unit's handle. In its data: +372 bits, +392 what it does (bits), +400 and +412 and +448 the directions in which it turns,
//        looks and aims, +496 where it wants to go, +568 and +572 what it does for some more ticks, +664 and +668 a unit that it is bound
//        to
//   Out: r3 = 1 if anything happened that needs an update, else 0
// (name unconfirmed)
H3_REPLACE_INT(82321898, unit_update_control, {
    constexpr uint32_t kFollowsScript = 20, kKeepsStill = 21, kIsHeld = 1;  // bits in +372
    constexpr uint32_t kIsBound = 2;                       // bit in +276: it already moves along with the other
    constexpr uint32_t kOwnActions = 0x0003FFFF, kPulses = 0x00040000, kCrouches = 0x20, kBoosts = 11;  // in +392
    constexpr uint32_t kForward = 0x8203AACC, kQuarter = 0x82033BC0, kHasChanged = 0x10000;
    constexpr uint32_t kNoControl = 11, kHasBoost = 28;    // bits in the tag's +248
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const double zero = Real(kZero);
    // needsUpdate is the answer. followersOne and followersTwo: units that are bound to this one (+664 or +668) need an update, too
    bool needsUpdate = false, followersOne = false, followersTwo = false;

    Call(ctx, base, unit_update_controller, unit);
    const uint32_t bits = Load32(data + 372);
    if (Bit(bits, kFollowsScript))
    {
        // A script moves it
        Call(ctx, base, object_get_wandering_direction, unit, data + 400);
        Copy(data + 412, data + 400, 12);
        Copy(data + 448, data + 400, 12);
        Call(ctx, base, object_changed, unit, kHasChanged);
        needsUpdate = followersOne = true;
        Copy(data + 496, kForward, 12);
        Store32(data + 392, 0);
    }
    else if (Bit(bits, kIsHeld))
        needsUpdate = followersOne = followersTwo = true;
    else
    {
        // Nobody controls it: it looks straight ahead and does nothing
        const uint32_t forward = frame.Address(0);
        Call(ctx, base, object_get_orientation, unit, forward, 0u);
        Copy(data + 448, forward, 12);
        Copy(data + 412, forward, 12);
        Copy(data + 400, forward, 12);
        Call(ctx, base, object_changed, unit, kHasChanged);
        Copy(data + 496, kZeroVector, 12);
        Store32(data + 392, 0);
    }

    const auto UpdateActions = [&] {
        // What it keeps doing for some more ticks
        const uint32_t now = Load32(data + 372);
        if (const int32_t left = int32_t(Load32(data + 568)); left > 0)
        {
            const uint32_t kept = Load32(data + 572), actions = kept | Load32(data + 392);
            Store32(data + 392, actions);
            if ((kept & kPulses) != 0)
            {
                // Not all the time, but once every quarter of a second
                const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
                const int32_t every = int32_t(ToWhole(Single(ticks * Real(kQuarter) + Real(kHalf))));
                const bool isTime = Remainder(uint32_t(left), uint32_t(every)) == 0;
                Store32(data + 392, isTime ? actions | kPulses : actions & ~kPulses);
                StoreFloat(data + 524, Real(kOne));
            }
            else
                StoreFloat(data + 524, zero);
            Store32(data + 568, uint32_t(left - 1));
            if (left == 1)
                Store32(data + 572, 0);
            needsUpdate = followersTwo = true;
        }
        if (Bit(now, kKeepsStill))
            return;

        // A vehicle can follow a movement that was recorded before
        uint32_t isRecorded = 0;
        if (Load8(data + 154) == 1)
            if (const uint32_t movement = Call(ctx, base, vehicle_get_turret_physics_state, Data(ctx, unit) + 1112, unit);
                movement != 0) isRecorded = Call(ctx, base, recorded_animation_apply, movement, unit);
        const auto MayFollow = [&](uint32_t other) { return other != kNone && !Bit(Load32(data + 276), kIsBound) && !True(isRecorded); };
        // What the other one is doing (the name of its animation), or -1
        const auto AnimationOf = [&](uint32_t otherData) {
            const uint32_t animation = ListIn(otherData, 336);
            return Bit(Load16(animation + 128), 6) ? Load32(animation + 144) : kNone;
        };
        // Is it one of the three animations in which one unit gets hold of another?
        const auto IsTakeover = [](uint32_t animation) { return animation == 85 || animation == 185 || animation == 1190; };
        // Does a player control it, and may they?
        const auto HasPlayer = [&](uint32_t otherData) { return Load32(otherData + 380) != kNone
            && Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 4) == 0; };
        // How far its animation is: 0 before the moment that counts, 1, 2 after it
        const auto Moment = [&](uint32_t other) { return Call(ctx, base, object_get_keyframe_state, other, 1u); };

        if (const uint32_t other = Load32(data + 664); MayFollow(other))
        {
            // Somebody has taken it over, or is about to: it does what they do, except in some moments of their animation
            const uint32_t otherData = Data(ctx, other), animation = AnimationOf(otherData);
            bool follows = true;
            if (True(Call(ctx, base, object_is_in_boarding_mode, other)))
            {
                const uint32_t moment = Moment(other);
                follows = HasPlayer(otherData) ? moment != 2 : moment == 1;
            }
            else if (IsTakeover(animation))
                follows = Moment(other) == 2;
            if (follows)
            {
                Store32(data + 392, (Load32(otherData + 392) & kOwnActions) | Load32(data + 392));
                Copy(data + 400, otherData + 400, 12);
                Copy(data + 496, otherData + 496, 12);
                followersOne = true;
            }
        }
        if (const uint32_t other = Load32(data + 668); MayFollow(other) && True(Call(ctx, base, object_animation_mode_allows, unit)))
        {
            // The same for somebody who uses its weapon: it looks where they look, and fires when they do
            const uint32_t otherData = Data(ctx, other), animation = AnimationOf(otherData);
            bool isAway = false, isBusy = false;
            if (True(Call(ctx, base, object_is_in_boarding_mode, other)))
            {
                const uint32_t moment = Moment(other);
                isAway = moment == 2 || moment == 0;
            }
            else if (IsTakeover(animation))
            {
                const uint32_t moment = Moment(other);
                isBusy = moment == 1 || moment == 0;
            }
            followersTwo = isAway;
            const bool looks = HasPlayer(otherData) ? !isBusy : !isBusy && !isAway, fires = !isBusy && !isAway;
            if (looks)
            {
                Copy(data + 412, otherData + 412, 12);
                Copy(data + 448, data + 412, 12);
                Call(ctx, base, object_changed, unit, kHasChanged);
            }
            if (fires)
            {
                Store32(data + 392, (Load32(otherData + 392) & ~kOwnActions) | Load32(data + 392));
                Store32(data + 392, (Load32(otherData + 392) & kCrouches) | Load32(data + 392));
                StoreFloat(data + 524, Real(otherData + 524));
                followersTwo = true;
            }
        }
        if ((Load32(data + 392) & ~kOwnActions) != 0)
        {
            // Note when it last used a weapon
            needsUpdate = true;
            Store32(data + 660, Load32(TlsSlot(ctx, kGameTime) + 12));
        }
        // Tell the units in it that are bound to it
        if (followersOne || followersTwo)
            for (uint32_t child = Load32(data + 12); child != kNone; child = Load32(Data(ctx, child) + 8))
            {
                const uint32_t entry = ObjectEntry(ctx, child), childData = Load32(entry + 12);
                if ((ShiftBit(uint32_t(Byte(childData + 154))) & kUnitTypes) == 0)
                    continue;
                if ((followersOne && Load32(childData + 664) == unit) || (followersTwo && Load32(childData + 668) == unit))
                    Store8(entry + 2, Load8(entry + 2) | 2);
            }
    };
    if (!Bit(Load32(tag + 248), kNoControl))
        UpdateActions();

    // The boost of some vehicles {tag: +724 how long until it is full, +728 how long it lasts then, +732 and +736 how long until it is used
    // up and can begin again}. data +992 counts the time, +996 is 0 while it boosts, and else what it counts down from
    const bool wantsBoost = (Load8(data + 154) == 1 && True(Call(ctx, base, vehicle_is_doing_trick, unit)))
        || Bit(Load32(data + 392), kBoosts);
    if (!Bit(Load32(tag + 248), kHasBoost) || (!wantsBoost && !(Real(data + 992) > zero)))
        return needsUpdate ? 1 : 0;
    if (Real(data + 996) != zero)
    {
        // It rests
        StoreFloat(data + 992, Single(Real(data + 992) - TickSeconds(ctx)));
        if (!(Real(data + 992) > zero))
        {
            StoreFloat(data + 992, zero);
            StoreFloat(data + 996, zero);
        }
        return 1;
    }
    const double grows = Real(tag + 724), lasts = Real(tag + 728), longest = Single(lasts + grows);
    if (wantsBoost)
    {
        const double time = Single(TickSeconds(ctx) + Real(data + 992));
        StoreFloat(data + 992, time);
        if (time < longest)
            return 1;  // it goes on
    }
    // It is over, or the driver has let go: how long it has to rest depends on how long it was used
    const double used = Real(data + 992);
    double rest, pause;
    if (used < longest)
    {
        const double full = Real(tag + 732);
        rest = used < grows ? Single(Single(full / grows) * used) : full;
        pause = Single(Single(Single(used + rest) * Real(tag + 736)) / Single(full + longest));
    }
    else
    {
        rest = Real(tag + 732);
        pause = Real(tag + 736);
    }
    // Something in the hands of whoever controls it: no pause at all
    const uint32_t driver = Load32(data + 664);
    if (Load32((driver == kNone ? Data(ctx, unit) : Data(ctx, driver)) + 364) != kNone)
        pause = Real(kAlmostNothing);
    StoreFloat(data + 996, pause);
    StoreFloat(data + 992, Single(pause + rest));
    return 1;
})

// Turns a unit's aim (+424) and its look (+460) by one tick towards where it wants to aim and look (+412 and +448). Each has a speed and an
// acceleration in its tag, and often a limit: a gun on a car can't point everywhere.
//   In:  r3 the unit's handle
//   Out: r3 = 1 if one of them has changed, else 0
// (name unconfirmed)
H3_REPLACE_INT(823231B0, unit_update_aim, {
    constexpr uint32_t kIsFixed = 10;                       // bit in the tag's +248
    constexpr uint32_t kIsBound = 2;                        // bit in +276
    constexpr uint32_t kUp = 0x8203AAE4, kMostInByte = 0x82000A2C, kSmallest = 0x8202251C + 9200;
    constexpr uint32_t kPostureKinds = 0x820239E8;          // 20 bytes for each posture; 2: behind a corner, with the back to the wall
    constexpr uint32_t kSeatMayAim = 6, kAimsLevel = 0x10000;  // a bit of a seat; one in +392
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    if (Bit(Load32(tag + 248), kIsFixed) || Bit(Load32(data + 276), kIsBound))
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t aim = data + 424, wantedAim = data + 412, aimSpeed = data + 436;
    const uint32_t look = data + 460, wantedLook = data + 448, lookSpeed = data + 472;
    const uint32_t oldAim = frame.Address(56), oldLook = frame.Address(72);
    // A matrix: {scale, +4 forward, +16 left, +28 up, +40 place}
    const uint32_t matrix = frame.Address(96), forward = matrix + 4, left = matrix + 16, up = matrix + 28, place = matrix + 40;
    const uint32_t first = frame.Address(24), second = frame.Address(40), noTurn = frame.Address(16);
    Copy(oldAim, aim, 12);
    Copy(oldLook, look, 12);
    const double zero = Real(kZero), one = Real(kOne);
    const double faster = Load8(data + 521) == 1 ? Real(tag + 448) : one;
    const double aimMost = Single(Real(tag + 440) * faster), aimGrows = Single(Real(tag + 444) * faster);
    const uint32_t limits = ListIn(data, 1018);  // {bits, .., +8 for the aim, .., +24 for the look}
    StoreFloat(noTurn, zero);

    const auto CopyDirection = [&](uint32_t to, uint32_t from) { Copy(to, from, 12); };
    // to = a x b: the direction that is at a right angle to both
    const auto Cross = [&](uint32_t to, uint32_t a, uint32_t b) {
        const double ax = Real(a), ay = Real(a + 4), az = Real(a + 8), bx = Real(b), by = Real(b + 4), bz = Real(b + 8);
        StoreFloat(to, Single(ay * bz - Single(az * by)));
        StoreFloat(to + 4, Single(az * bx - Single(bz * ax)));
        StoreFloat(to + 8, Single(by * ax - Single(ay * bx)));
    };
    // Turns a direction towards another, not beyond the limits, which are seen from the matrix
    //   angle: how far the limits are turned; angleAt: its address, or 0
    const auto TurnInLimits = [&](uint32_t what, uint32_t wanted, uint32_t speedAt, uint32_t limit, uint32_t angleAt, double angle,
                                  double most, double grows, uint32_t spare) {
        Store32(frame.Address(12), angleAt);  // has no register
        ctx.f1.f64 = angle;
        ctx.f2.f64 = TickSeconds(ctx);
        ctx.f3.f64 = most;
        ctx.f4.f64 = grows;
        Call(ctx, base, direction_turn_toward, matrix, 0u, what, wanted, 0u, speedAt, limit);
    };
    // The same without limits
    const auto Turn = [&](uint32_t what, uint32_t wanted, uint32_t speedAt, double most, double grows) {
        ctx.f1.f64 = TickSeconds(ctx);
        ctx.f2.f64 = most;
        ctx.f3.f64 = grows;
        Call(ctx, base, direction_turn_smoothly, what, wanted, 0u, speedAt);
    };

    if (aimMost == zero && aimGrows == zero)
    {
        // It has no speed: aim at once. A player in a seat of something else can aim everywhere, if the seat allows it
        CopyDirection(aim, wantedAim);
        const auto IsLimited = [&] {
            if (Load32(data + 380) == kNone)
                return true;
            const uint32_t parent = Load32(data + 16);
            if (parent == kNone)
                return false;
            if (unit == kNone)
                return true;
            const uint32_t parentData = Data(ctx, parent);
            const int32_t seat = Short(data + 582);
            if ((ShiftBit(uint32_t(Byte(parentData + 154))) & kUnitTypes) == 0 || seat == -1)
                return true;
            return !Bit(Load32(Seat(parentData, uint32_t(seat))), kSeatMayAim);
        };
        if (IsLimited())
            Call(ctx, base, object_limit_direction, unit, aim, 0u);
        CopyDirection(aimSpeed, kZeroVector);
    }
    else if (const uint32_t bits = Load16(limits); !Bit(bits, 6))
        Turn(aim, wantedAim, aimSpeed, aimMost, aimGrows);
    else if (!Bit(bits, 5))
    {
        // It can only aim straight ahead
        Call(ctx, base, object_get_orientation, unit, aim, 0u);
        CopyDirection(aimSpeed, kZeroVector);
    }
    else
    {
        Call(ctx, base, object_get_orientation, unit, forward, up);
        if (const uint32_t actor = Load32(data + 364); actor != kNone)
            if (const uint32_t posture = Call(ctx, base, actor_get_posture, actor); posture != 0)
                if (Load32(kPostureKinds + posture * 20) == 2)
                    for (uint32_t i = 0; i < 12; i += 4)
                        StoreFloat(forward + i, -Real(forward + i));
        StoreFloat(matrix, one);
        CopyDirection(place, kZeroVector);
        Cross(left, up, forward);
        // From where the limits are counted: from where it wants to aim, without up or down, or from where it is turned
        if ((Load32(data + 392) & kAimsLevel) != 0)
        {
            Copy(second, wantedAim, 8);
            StoreFloat(second + 8, zero);
            Call(ctx, base, vector3d_normalize, second);
            if (ctx.f1.f64 == zero)
                CopyDirection(second, forward);  // straight up or down
        }
        else
            CopyDirection(second, data + 400);
        Call(ctx, base, vector3d_signed_angle, forward, second, up);
        const double angle = ctx.f1.f64;
        TurnInLimits(aim, wantedAim, aimSpeed, limits + 8, noTurn, angle, aimMost, aimGrows, noTurn);
    }

    // How fast it has turned, compared to the most that is possible: in all directions, and only to the side. Other parts of the game (such
    // as sounds) use that as numbers from 0 to 255
    double turned = zero, turnedSide = zero;
    if (Real(tag + 440) != zero)
    {
        const auto PartOfMost = [&](uint32_t before, uint32_t now) {
            const double seconds = TickSeconds(ctx);
            Call(ctx, base, vector3d_angle_between_any, now, before);
            return ClampToUnit(Single(ctx.f1.f64 / Single(Real(tag + 440) * seconds)));
        };
        turned = PartOfMost(oldAim, aim);
        // Without up and down
        Copy(first, oldAim, 8);
        StoreFloat(first + 8, zero);
        Copy(second, aim, 8);
        StoreFloat(second + 8, zero);
        Call(ctx, base, vector3d_normalize_with_fallback, first, kUp);
        Call(ctx, base, vector3d_normalize_with_fallback, second, kUp);
        turnedSide = PartOfMost(second, first);
    }
    Store8(data + 659, uint32_t(int32_t(Single(turned * Real(kMostInByte)))));
    Store8(data + 579, uint32_t(int32_t(Single(turnedSide * Real(kMostInByte)))));

    // The same for the look, whose limits are counted from the aim
    const double lookMost = Single(Real(tag + 452) * faster), lookGrows = Single(Real(tag + 456) * faster);
    if (lookMost == zero && lookGrows == zero)
    {
        CopyDirection(look, wantedLook);
        Call(ctx, base, object_limit_direction, unit, look, 1u);
        CopyDirection(lookSpeed, kZeroVector);
    }
    else if (const uint32_t bits = Load16(limits); !Bit(bits, 8))
        Turn(look, wantedLook, lookSpeed, lookMost, lookGrows);
    else if (!Bit(bits, 7))
    {
        CopyDirection(look, aim);
        CopyDirection(lookSpeed, kZeroVector);
    }
    else
    {
        StoreFloat(matrix, one);
        Call(ctx, base, object_get_orientation, unit, forward, up);
        CopyDirection(forward, aim);
        CopyDirection(place, kZeroVector);
        Cross(left, up, forward);
        Cross(up, forward, left);  // now all three are at right angles to each other
        TurnInLimits(look, wantedLook, lookSpeed, limits + 24, 0, Real(noTurn), lookMost, lookGrows, kZeroVector);
    }

    // Has anything changed? If so, wake everything that hangs together with it
    const auto IsSame = [&](uint32_t before, uint32_t now) {
        for (uint32_t i = 0; i < 12; i += 4)
            if (!(std::fabs(Single(Real(before + i) - Real(now + i))) < Real(kSmallest)))
                return false;
        return true;
    };
    if (IsSame(oldAim, aim) && IsSame(oldLook, look))
        return 0;
    Call(ctx, base, object_family_wake, unit);
    return 1;
})

// May somebody get into a seat of a vehicle?
//   In:  r3 who; r4 the vehicle; r5 which seat; r6 where to put who sits there already (or 0); r7 where to put 1 if it is a seat from which
//        one throws somebody out of another seat (or 0); r8 where to put 1 if only the rules of the game forbid it (or 0)
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82325260, unit_may_enter_seat, {
    constexpr uint32_t kWhatBlocks = 0x82F03B8C;                   // what the search for something in between looks for
    constexpr uint32_t kIsBoarding = 11, kAlwaysAllowed = 14, kNotForPlayers = 16, kNotForAi = 17;  // bits of a seat
    constexpr uint32_t kIsDriver = 2, kIsGunner = 3;
    constexpr uint32_t kIsInside = 26, kIsClosed = 12;            // bits in the vehicle's +4 and +372
    constexpr uint32_t kIsUpsideDown = 49, kIsLeaving = 13;       // names of animations
    constexpr uint32_t kMultiplayer = 2;                           // the kind of game
    const uint32_t unit = ctx.r3.u32, vehicle = ctx.r4.u32, outSitter = ctx.r6.u32, outBoarding = ctx.r7.u32, outByRules = ctx.r8.u32;
    const int32_t seatIndex = int16_t(ctx.r5.u32);
    const uint32_t unitData = Data(ctx, unit), vehicleData = Data(ctx, vehicle), seat = Seat(vehicleData, uint32_t(seatIndex));
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 336);
    const uint32_t walk = frame.Address(16);

    // If the vehicle is a part of another (a gun on a tank), the outer one counts
    uint32_t outer = vehicle;
    while (outer != kNone && Bit(Load32(Data(ctx, outer) + 4), kIsInside))
    {
        outer = Load32(Data(ctx, outer) + 16);
        if (outer == kNone)
            break;
    }
    uint32_t outerData = vehicleData;
    if (const uint32_t entry = ObjectEntry(ctx, outer); (ShiftBit(Load8(entry + 3)) & kUnitTypes) != 0)
        outerData = Load32(entry + 12);

    const uint32_t bits = Load32(seat), player = Load32(unitData + 380);
    const bool isBoarding = Bit(bits, kIsBoarding);
    const int32_t boardedSeat = isBoarding ? Short(seat + 66) : -1;  // out of which seat it throws somebody

    // Things that never work
    const auto IsPossible = [&] {
        if (unit == vehicle || Load32(unitData + 16) != kNone)
            return false;  // it sits somewhere already
        if (player != kNone ? Bit(Load32(outerData + 372), kIsClosed) || Bit(bits, kNotForPlayers) : Bit(bits, kNotForAi))
            return false;
        if (isBoarding && Real(vehicleData + 252) > Real(kZero))
            return false;
        return !True(Call(ctx, base, unit_does_action, vehicle, kIsUpsideDown));
    };
    bool isAllowed = IsPossible();

    // Who sits in the vehicle now?
    bool isTaken = false, hasEnemy = false, victimIsEnemy = false, victimIsSafe = false;
    uint32_t victimIsLeaving = 0, sitter = kNone;
    Call(ctx, base, vehicle_passenger_iterator_new, walk, vehicle);
    while (True(Call(ctx, base, object_passenger_iterator_next, walk)))
    {
        const uint32_t other = Load32(walk + 16), in = Load32(walk + 12), otherData = Data(ctx, other);
        if (Short(walk + 20) == seatIndex && in == vehicle)
        {
            isTaken = true;
            sitter = other;
        }
        else if (isBoarding && Short(otherData + 582) == boardedSeat && in == vehicle)
        {
            victimIsEnemy = True(Call(ctx, base, teams_are_enemies, Load32(unitData + 376), Load32(otherData + 376)));
            if (victimIsEnemy)
            {
                // With empty hands, not every seat can be reached
                victimIsSafe = Load32(unitData + 364) == kNone && True(Call(ctx, base, vehicle_has_gunner, vehicle, uint32_t(boardedSeat)));
                victimIsLeaving = Call(ctx, base, unit_does_action, other, kIsLeaving);
            }
        }
        else if (Load16(otherData + 582) != 0xFFFF && Load32(unitData + 376) != kNone)
            if (True(Call(ctx, base, teams_are_enemies, Load32(unitData + 376), Load32(otherData + 376))))
                hasEnemy = true;
    }
    const auto GameKind = [&] { return Load32(TlsSlot(ctx, kGame) + 16); };
    if (isAllowed)
    {
        if (isTaken)
            isAllowed = false;
        else if (!isBoarding)
            isAllowed = !hasEnemy || GameKind() == kMultiplayer;
        else if (boardedSeat == -1)
            isAllowed = !Bit(Load32(seat), kAlwaysAllowed) || hasEnemy;
        else  // there must be an enemy to throw out
            isAllowed = victimIsEnemy && !True(victimIsLeaving) && !victimIsSafe;
    }
    if (outSitter != 0)
        Store32(outSitter, sitter);
    if (outBoarding != 0)
        Store8(outBoarding, isBoarding ? 1 : 0);

    // For players: is a wall between them and the vehicle?
    if (isAllowed && Load32(unitData + 380) != kNone)
    {
        uint32_t outermost = kNone;
        for (uint32_t i = vehicle; i != kNone; i = Load32(Data(ctx, i) + 16))
            outermost = i;
        const uint32_t from = frame.Address(40), to = frame.Address(16), way = frame.Address(56), hit = frame.Address(80);
        Store16(hit + 32, kNone);
        Call(ctx, base, object_get_center_of_mass, unit, from);
        Call(ctx, base, object_get_center_of_mass, outermost, to);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(to + i) - Real(from + i)));
        if (True(Call(ctx, base, collision_test_vector, Whole{Load64(kWhatBlocks)}, 0u, from, way, unit, vehicle, kNone, hit)))
            isAllowed = false;
    }
    if (!isAllowed || Load32(unitData + 380) == kNone || GameKind() != kMultiplayer)
        return isAllowed ? 1 : 0;

    // In multiplayer the rules can forbid a player all vehicles (1), or let them only ride along (2)
    const uint32_t rule = Load8(TlsElement(ctx, kPlayers, Load32(unitData + 380), 880) + 738);
    if (rule == 1)
        isAllowed = false;
    else if (rule == 2)
        isAllowed = !Bit(Load32(seat), kIsDriver) && !Bit(Load32(seat), kIsGunner);
    if (!isAllowed && outByRules != 0)
        Store8(outByRules, 1);
    return isAllowed ? 1 : 0;
})

// Gives a piece of equipment (a bubble shield, a grenade pack...) to a unit, from the ground or from somebody else.
//   In:  r3 the unit's handle; r4 the equipment's
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82328108, unit_take_equipment, {
    constexpr uint32_t kHasChanged = 0x10000000, kIsShown = 7, kHudSize = 532;
    const uint32_t unit = ctx.r3.u32, equipment = ctx.r4.u32, unitData = Data(ctx, unit), data = Data(ctx, equipment);
    // If a player at this console controls the unit, their display shows it for a second
    if (const uint32_t player = Load32(unitData + 380); player != kNone)
        if (const uint32_t user = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + ((player & 0xFFFF) + 29) * 4); user != kNone)
            Store8(TlsSlot(ctx, tls::kPlayerTraining) + user * kHudSize + 485, Load16(TlsSlot(ctx, kGameTime) + 4));
    if (Bit(Load32(data + 172), kIsShown))
        Call(ctx, base, object_remove_bodies_from_world, equipment);
    // It leaves whatever carried it, and goes out of sight
    if (Load32(data + 16) != kNone)
        Call(ctx, base, objects_detach, equipment);
    Call(ctx, base, item_set_owner, equipment, unit);
    Call(ctx, base, item_put_away, equipment);
    Store32(unitData + 640, equipment);
    Store32(unitData + 644, Load32(TlsSlot(ctx, kGameTime) + 12));
    Call(ctx, base, object_changed, unit, kHasChanged);
    const uint32_t player = Load32(unitData + 380);
    if (player == kNone)
        return kNone;
    return Call(ctx, base, player_begin_aim_effect, player, Load32(Data(ctx, equipment)));
})
